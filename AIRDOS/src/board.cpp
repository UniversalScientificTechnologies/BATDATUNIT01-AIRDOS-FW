#include "board.h"

#include <avr/wdt.h>

#include <drivers/bq25628.h>
#include <drivers/bq34z100.h>
#include <drivers/pca9541.h>
#include <drivers/pcf85263a.h>
#include <drivers/xdos_i2c.h>

using namespace xdos;

// ---- Hardware capabilities ----

static uint16_t hw_caps = 0;

bool hw(uint16_t cap)
{
  return (hw_caps & cap) != 0;
}

uint16_t hwCaps()
{
  return hw_caps;
}

void hwDetect(const BoardRecord &analog)
{
  uint16_t caps = 0;

  // The only place that knows what each device has.
  if (recordUsable(analog.status))
  {
    caps |= HW_CAPS_FROM_EEPROM;
    const DosimeterEeprom &r = analog.record;
    if (r.device_type == DEVICE_TYPE_AIRDOS && r.hardware_version.device_version == 5)
      caps |= HW_RP2040;
  }
  else
  {
    caps |= HW_CAPS_DEFAULT & HW_RP2040;
  }

  if (batteryIsPresent()) caps |= HW_BATTERY;
  if (i2cProbe(SHT31_ADDR_PRIMARY)) caps |= HW_SHT31_A;
  if (i2cProbe(SHT31_ADDR_SECONDARY)) caps |= HW_SHT31_B;
  if (i2cProbe(MS5611_ADDR)) caps |= HW_MS5611;

  hw_caps = caps;

  if (hw(HW_RP2040))
  {
    // As the FW AIRDOS05: the analog part off for 1 s (the RP2040 starts
    // from reset at the first block), 5 V back on, 3.3 V stays off.
    Serial1.println("#Analog part off");
    analogPowerRelease();
    digitalWrite(POWER5V, LOW);
    delay(1000);
    digitalWrite(POWER5V, HIGH);
    Serial1.println("#Analog part on");
  }
}

void printHwCaps(Print &o)
{
  o.print(F("#HW_CAPS,0x"));
  o.print(hw_caps, HEX);
  o.print(hw(HW_CAPS_FROM_EEPROM) ? F(",eeprom") : F(",default"));
  if (hw(HW_RP2040)) o.print(F(",RP2040"));
  if (hw(HW_BATTERY)) o.print(F(",BATTERY"));
  if (hw(HW_SHT31_A)) o.print(F(",SHT31_A"));
  if (hw(HW_SHT31_B)) o.print(F(",SHT31_B"));
  if (hw(HW_MS5611)) o.print(F(",MS5611"));
  o.println();
}

// ---- Analog power POWER3V3 ----

static uint8_t analogPowerUsers = 0;

void analogPowerAcquire()
{
  if (analogPowerUsers++ == 0) digitalWrite(POWER3V3, HIGH);
}

void analogPowerRelease()
{
  if (analogPowerUsers == 0) return;
  if (--analogPowerUsers == 0) digitalWrite(POWER3V3, LOW);
}

// ---- Battery ----

static bool batteryPresent = true;
static uint16_t detectedBatteryMv = 0;
static bool chargerVbus = true;  // VBUS at the last charger set-up
static bool lowBattery = false;    // batteryCheckLow()
static bool watchBattery = false;  // near the limit: checked in every block
// The last batteryCheckLow(), for printBatteryWatch() (diagnostics).
static uint16_t watchMv = 0;
static bool watchVbus = true;
static I2cResult watchVbusResult = I2cResult::Ok;

void batteryDetect()
{
  bq25628::setup(false, CHARGER_ADDR);
  delay(100);
  // Not readable: as with USB - the measurement decides.
  chargerVbus = true;
  bq25628::readVbusPresent(chargerVbus, CHARGER_ADDR);
  I2cResult r = bq25628::measureVbatMv(detectedBatteryMv, CHARGER_ADDR);
  if (!chargerVbus && detectedBatteryMv == 0)
  {
    // The charger ADC does not run without USB and below 2.8 V: the
    // voltage from the gauge. It is without supply in ship mode and starts
    // with the unit; in its first second (no measurement yet) it reads
    // 3600 mV (24. 11. 2026: $BATP,1,3600 with the cell at 2.5 V, read
    // ~0.5 s after the start) - wait for its first measurement.
    while (millis() < GAUGE_READY_MS) {}
    int16_t mv = 0;
    if (bq34z100::readWord(bq34z100::kCmdVoltage, mv, BQ34Z100) == I2cResult::Ok && mv > 0)
      detectedBatteryMv = (uint16_t)mv;
  }
  // Without USB the unit runs from the cell, so the cell is there - the
  // measurement cannot tell: the charger ADC does not run without USB and
  // with the cell below 2.8 V (24. 11. 2026: started from a cell at 2.4 V,
  // charging stayed off after USB was plugged in). With USB a cell below
  // the threshold is taken as missing (a unit without a battery).
  batteryPresent = !chargerVbus || detectedBatteryMv >= VBAT_PRESENT_THRESHOLD_MV;
  bq25628::setup(batteryPresent, CHARGER_ADDR);

  // #BATTERY,<mV>,<present>,<measure I2cResult>,chg_stat=<CHG_STAT>,
  //   vbus_stat=<VBUS_STAT>,fault=0x<FAULT_STATUS_0> (status 20 ms after
  //   the set-up; 0xFF = not readable)
  delay(20);
  uint8_t st1 = 0xFF, fault = 0xFF;
  bq25628::readReg(bq25628::kRegChargerStatus1, st1, CHARGER_ADDR);
  bq25628::readReg(bq25628::kRegFaultStatus0, fault, CHARGER_ADDR);
  Serial1.print(F("#BATTERY,"));
  Serial1.print(detectedBatteryMv);
  Serial1.print(',');
  Serial1.print(batteryPresent ? 1 : 0);
  Serial1.print(',');
  Serial1.print((uint8_t)r);
  Serial1.print(F(",chg_stat="));
  Serial1.print(bq25628::chargeStatus(st1));
  Serial1.print(F(",vbus_stat="));
  Serial1.print(st1 & 0x07);
  Serial1.print(F(",fault=0x"));
  Serial1.println(fault, HEX);
}

// Charger state as last read by chargerTrackVbus() / chargerReadStatus(),
// for $CHG (stage 20): VBUS, CHG_STAT, FAULT_STATUS_0; 0xFF not read yet.
static uint8_t chgStatus1 = 0xFF;
static uint8_t chgFault = 0xFF;

// Reads CHARGER_STATUS_1 and FAULT_STATUS_0: CHG_CHANGED when any of VBUS,
// CHG_STAT or the faults differ from the last read, CHG_USB when VBUS did.
static uint8_t chargerReadStatus()
{
  uint8_t st1, fault;
  if (bq25628::readReg(bq25628::kRegChargerStatus1, st1, CHARGER_ADDR) != I2cResult::Ok) return 0;
  if (bq25628::readReg(bq25628::kRegFaultStatus0, fault, CHARGER_ADDR) != I2cResult::Ok) return 0;
  st1 &= 0x1F;  // CHG_STAT 4:3, VBUS_STAT 2:0
  uint8_t changed = 0;
  if (st1 != chgStatus1 || fault != chgFault) changed |= CHG_CHANGED;
  if ((st1 & 0x07) != (chgStatus1 & 0x07) || chgStatus1 == 0xFF) changed |= CHG_USB;
  chgStatus1 = st1;
  chgFault = fault;
  return changed;
}

uint8_t chargerStart()
{
  chgStatus1 = 0xFF;
  chgFault = 0xFF;
  return chargerReadStatus();
}

void printChargerStatus(Print &o)
{
  o.print((chgStatus1 & 0x07) ? 1 : 0);    // VBUS present
  o.print(',');
  o.print(bq25628::chargeStatus(chgStatus1));
  o.print(F(",0x"));
  if (chgFault < 0x10) o.print('0');
  o.print(chgFault, HEX);
}

uint8_t chargerTrackVbus()
{
  uint8_t changed = chargerReadStatus();
  if (chgStatus1 == 0xFF) return 0;  // charger not readable
  bool vbus = (chgStatus1 & 0x07) != 0;
  // USB plugged in: the charger resets itself to its defaults when VBUS
  // comes with the cell below ~2.4 V (no TS_IGNORE - no charging), so it is
  // set up again.
  if (vbus && !chargerVbus) bq25628::setup(batteryPresent, CHARGER_ADDR);
  chargerVbus = vbus;
  if (vbus)  // charging now, no power-off
  {
    if (watchBattery) Serial1.println(F("#BATWATCH,off,usb"));  // diagnostics (57.TXT)
    lowBattery = false;
    watchBattery = false;
  }
  return changed;
}

bool batteryCheckLow(uint16_t mv)
{
  bool vbus = true;  // not readable: as with USB, no power-off
  I2cResult r = bq25628::readVbusPresent(vbus, CHARGER_ADDR);
  bool wasLow = lowBattery;
  lowBattery = !vbus && mv < VBAT_LOW_MV;
  watchBattery = !vbus && mv < VBAT_WATCH_MV;
  watchMv = mv;
  watchVbus = vbus;
  watchVbusResult = r;
  return lowBattery && !wasLow;
}

void printBatteryWatch(Print &o)
{
  o.print(F("#BATWATCH,"));
  o.print(watchMv);
  o.print(',');
  o.print(watchVbus ? 1 : 0);
  o.print(',');
  o.print((uint8_t)watchVbusResult);
  o.print(',');
  o.print(watchBattery ? 1 : 0);
  o.print(',');
  o.println(lowBattery ? 1 : 0);
}

bool batteryWatchNeeded()
{
  return watchBattery;
}

bool batteryIsPresent()
{
  return batteryPresent;
}

uint16_t batteryDetectedMv()
{
  return detectedBatteryMv;
}

// ---- Inputs for the modes ----

Inputs boardReadPins()
{
  Inputs in = {};
  in.analogConnected = digitalRead(ACONNECT) == LOW;
  in.usbHost = digitalRead(ENUM_FT260_USB) == LOW;
  in.buttonDown = buttonPressed();
  in.button = Button::None;
  in.busMine = true;
  in.externalPower = Tristate::Unknown;
  in.batteryLow = lowBattery;
  return in;
}

void boardReadBus(Inputs &in, bool readVbus)
{
  in.busMine = pca9541::isBusMine(PCA9541_ADDR);
  in.externalPower = Tristate::Unknown;
  if (readVbus && in.busMine)
  {
    // VBUS_STAT, not the VBUS ADC: without USB and with the cell below
    // 2.8 V the ADC stops and keeps the last (present) value - the unit
    // then never powered off (24. 11. 2026, cell at 2.36 V).
    bool present = true;
    if (bq25628::readVbusPresent(present, CHARGER_ADDR) == I2cResult::Ok)
      in.externalPower = present ? Tristate::Yes : Tristate::No;
  }
}

// Presses evaluated in a row with the button still down at the end (refused
// long press, stuck button). In the measurement the button is read only at
// the end of a block, so a release between two of them is not seen: one
// such press must not block the next one (released and pressed again) -
// the button is ignored only while BUTTON_HELD_IGNORE of them are counted;
// every release seen takes one off.
static const uint8_t BUTTON_HELD_IGNORE = 3;
static uint8_t buttonHeld = 0;
static bool buttonSeenDown = false;  // for seeing a release (down -> up)

static void buttonSeen(bool down)
{
  if (!down && buttonSeenDown && buttonHeld > 0) buttonHeld--;  // a release
  buttonSeenDown = down;
}

bool buttonPressed()
{
  bool down = digitalRead(BTN_USER_A) == LOW;
  buttonSeen(down);
  return down && buttonHeld < BUTTON_HELD_IGNORE;
}

Button waitButtonRelease(bool refuseLong, bool tick)
{
  uint8_t led1 = digitalRead(LED1);
  uint8_t led2 = digitalRead(LED2);
  uint8_t led3 = digitalRead(LED3);

  digitalWrite(LED1, HIGH);
  digitalWrite(LED2, HIGH);
  digitalWrite(LED3, HIGH);
  // The press is registered: release now for a short press. Only where it
  // was caught late (the measurement reads the button at the end of a
  // block); the USB service mode reads it all the time.
  if (tick) playTickTone();

  uint32_t startMs = millis();
  uint32_t heldMs = 0;
  while (digitalRead(BTN_USER_A) == LOW)
  {
    uint32_t nowMs = millis();
    if (nowMs % 500 == 0) wdt_reset();
    heldMs = nowMs - startMs;
    if (heldMs > 1000) digitalWrite(LED1, LOW);
    if (heldMs > 2000) digitalWrite(LED2, LOW);
    if (heldMs > kButtonLongMs) digitalWrite(LED3, LOW);
    // A long press that will be refused (external power): no need to wait
    // for the release - the measurement goes on at once.
    if (refuseLong && heldMs > kButtonLongMs) break;
    if (heldMs > kButtonStuckMs) break;  // stuck or blocked: no power-off
  }

  Button b = classifyPress(heldMs);
  if (digitalRead(BTN_USER_A) == LOW)
  {
    if (buttonHeld < BUTTON_HELD_IGNORE) buttonHeld++;  // still down
    buttonSeenDown = true;
  }
  else
  {
    buttonSeen(false);  // released during the countdown: one off
  }
  if (b == Button::Stuck) Serial1.println("#PowerOff aborted: button held too long");

  digitalWrite(LED1, led1);
  digitalWrite(LED2, led2);
  digitalWrite(LED3, led3);
  return b;
}

void reportPowerOffPress(bool refused)
{
  if (!refused)
  {
    Serial1.println(F("#PowerOff by button"));
    return;
  }
  // External power: the unit cannot switch off (ship mode would only
  // disconnect the battery) - two short beeps, nothing else.
  Serial1.println(F("#PowerOff refused (external power present)"));
  playClickChangeTone();
  delay(100);
  playClickChangeTone();
}

// ---- Tones and LEDs ----

// `cycles` periods of a square wave with the half period `halfUs`.
static void beep(uint16_t halfUs, uint16_t cycles)
{
  for (uint16_t n = 0; n < cycles; n++)
  {
    delayMicroseconds(halfUs);
    digitalWrite(BUZZER, HIGH);
    delayMicroseconds(halfUs);
    digitalWrite(BUZZER, LOW);
  }
}

// USB reader mode activated or normal mode resumed: 2 kHz, then ~2.8 kHz.
void playUSBModeChangeTone()
{
  beep(250, 200);
  beep(180, 200);
}

void playPowerOffTone()
{
  beep(250, 200);  // 2 kHz
}

void playPowerOnTone()
{
  beep(180, 200);  // ~2.8 kHz
}

void playErrorTone()
{
  pinMode(BUZZER, OUTPUT);
  for (uint8_t i = 0; i < 3; i++)  // three deep tones
  {
    wdt_reset();
    beep(1000, 150);  // 500 Hz, 0.3 s
    delay(150);
  }
}

void playTickTone()
{
  pinMode(BUZZER, OUTPUT);
  beep(150, 30);  // ~3.3 kHz, ~9 ms
}

void playClickChangeTone()
{
  pinMode(BUZZER, OUTPUT);
  beep(150, 200);  // ~3.3 kHz
}

void blinkLeds(bool useLed1, bool useLed2, bool useLed3, uint16_t delayMs, uint8_t count)
{
  uint8_t led1 = digitalRead(LED1);
  uint8_t led2 = digitalRead(LED2);
  uint8_t led3 = digitalRead(LED3);

  for (uint8_t n = 0; n < count; n++)
  {
    delay(delayMs);
    if (useLed1) digitalWrite(LED1, HIGH);
    if (useLed2) digitalWrite(LED2, HIGH);
    if (useLed3) digitalWrite(LED3, HIGH);
    delay(delayMs);
    if (useLed1) digitalWrite(LED1, LOW);
    if (useLed2) digitalWrite(LED2, LOW);
    if (useLed3) digitalWrite(LED3, LOW);
  }

  digitalWrite(LED1, led1);
  digitalWrite(LED2, led2);
  digitalWrite(LED3, led3);
}

// ---- Power-off ----

// Ship mode and the wait for the power to go.
static void shipMode()
{
  // Removes power when running from battery.
  bq25628::enterShipMode(CHARGER_ADDR);

  // Give the power path time to actually cut power. Keep the watchdog fed
  // so we do not reset mid-shutdown. Still running after this: the
  // shutdown was ignored (external power present).
  for (uint8_t i = 0; i < 5; i++)
  {
    wdt_reset();
    delay(1000);
  }

  Serial1.println("#PowerOff ignored (external power present), resuming");
  wdt_reset();
}

void powerOff()
{
  pca9541::forceTakeBus(PCA9541_ADDR);

  wdt_reset();
  playPowerOffTone();
  shipMode();
}

// The analog board put back in, steadily (the contacts may bounce). Only
// with the INTA clock off: C21 couples it to the detection line.
static bool analogBoardBack()
{
  for (uint8_t i = 0; i < 4; i++)
  {
    wdt_reset();
    delay(10);
    if (nextMode(Mode::DischargeOff, boardReadPins()) == Mode::DischargeOff) return false;
  }
  return true;
}

bool powerOffWithDischarge()
{
  pca9541::forceTakeBus(PCA9541_ADDR);

  bool back = false;
  for (uint8_t i = 0; i < 6 && !back; i++)
  {
    pcf85263a::clockOutOnInta(true, RTC_ADDR);  // 1024 Hz discharges C21
    wdt_reset();
    delay(500);
    pcf85263a::clockOutOnInta(false, RTC_ADDR);
    back = analogBoardBack();
  }
  if (!back)
  {
    wdt_reset();
    playPowerOffTone();
    back = analogBoardBack();
  }
  if (back)
  {
    Serial1.println(F("#PowerOff cancelled, analog part in: restart to the measurement"));
    Serial1.flush();
    return false;
  }
  shipMode();
  return true;
}

// ---- SD card supply ----

void sdPowerCycle()
{
  // The CS line (PB4) goes straight to the MAX14502: held high it
  // back-powers the "off" card to ~1.8 V (SDSTRESS, 20. 11. 2026). Off: CS
  // low after the supply; on: CS high before it. The other lines go through
  // the multiplexer, on the ADC side here.
  digitalWrite(SS, HIGH);
  digitalWrite(SPI_MUX_SEL, HIGH);
  digitalWrite(SDpower, LOW);
  digitalWrite(SS, LOW);
  delay(300);
  digitalWrite(SS, HIGH);
  digitalWrite(SDpower, HIGH);
  delay(100);
}

// ---- RTC time (stop-watch mode) ----

static uint8_t rtc_current_time_s100; //.00 part of RTC time
static uint32_t rtc_current_time_s;  // Current RTC time in seconds
// rtc_history[0] of the digital record (xDOS-versions README, "RTC history
// semantics"): reference_timestamp is already the Unix time of counter 0,
// rtc_value_at_reference_timestamp the counter at the synchronization.
static uint32_t rtc_reference_time;   // Unix time at stop-watch 0, 0 = none
static uint32_t rtc_sync_seconds;     // stop-watch seconds at the synchronization

void readRTC()
{
  pcf85263a::readStopwatch(rtc_current_time_s, rtc_current_time_s100, RTC_ADDR);
}

uint32_t rtcSeconds()
{
  return rtc_current_time_s;
}

uint8_t rtcHundredths()
{
  return rtc_current_time_s100;
}

void rtcSetSync(uint32_t referenceTime, uint32_t rtcSecondsAtSync)
{
  rtc_reference_time = referenceTime;
  rtc_sync_seconds = rtcSecondsAtSync;
}

uint32_t rtcSyncSeconds()
{
  return rtc_sync_seconds;
}

static bool rtcOk = true;
static uint8_t rtcReg07 = 0xFF;
static uint8_t rtcReg28 = 0xFF;

void rtcCheckMode()
{
  pcf85263a::readModeRegisters(rtcReg07, rtcReg28, RTC_ADDR);
  rtcOk = pcf85263a::modeOk(rtcReg07, rtcReg28);
  if (!rtcOk) pcf85263a::resetStopwatch(RTC_ADDR);
}

bool rtcModeWasOk()
{
  return rtcOk;
}

void rtcModeRegisters(uint8_t &reg07, uint8_t &reg28)
{
  reg07 = rtcReg07;
  reg28 = rtcReg28;
}

bool rtcSyncValid()
{
  return rtc_reference_time > 0 && rtcOk && rtc_current_time_s >= rtc_sync_seconds;
}

uint32_t rtcEpoch()
{
  return rtcSyncValid() ? rtc_reference_time : 0;
}

uint32_t getCurrentUnixTime()
{
  return rtcEpoch() + rtc_current_time_s;
}
