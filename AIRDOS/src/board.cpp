#include "board.h"

#include <avr/wdt.h>

#include <drivers/bq25628.h>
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

void batteryDetect()
{
  bq25628::setup(false, CHARGER_ADDR);
  delay(100);
  bq25628::measureVbatMv(detectedBatteryMv, CHARGER_ADDR);
  batteryPresent = detectedBatteryMv >= VBAT_PRESENT_THRESHOLD_MV;
  bq25628::setup(batteryPresent, CHARGER_ADDR);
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
  in.buttonDown = digitalRead(BTN_USER_A) == LOW;
  in.button = Button::None;
  in.busMine = true;
  in.externalPower = Tristate::Unknown;
  return in;
}

void boardReadBus(Inputs &in, bool readVbus)
{
  in.busMine = pca9541::isBusMine(PCA9541_ADDR);
  in.externalPower = Tristate::Unknown;
  if (readVbus && in.busMine)
  {
    uint8_t vbus = bq25628::vbusAdcHigh(CHARGER_ADDR);
    Serial1.println(vbus);
    in.externalPower = vbus < 17 ? Tristate::No : Tristate::Yes;  // 17: ~4.3 V
  }
}

Button waitButtonRelease()
{
  uint8_t led1 = digitalRead(LED1);
  uint8_t led2 = digitalRead(LED2);
  uint8_t led3 = digitalRead(LED3);

  digitalWrite(LED1, HIGH);
  digitalWrite(LED2, HIGH);
  digitalWrite(LED3, HIGH);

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
    if (heldMs > kButtonStuckMs) break;  // stuck or blocked: no power-off
  }

  Button b = classifyPress(heldMs);
  if (b == Button::Stuck) Serial1.println("#PowerOff aborted: button held too long");
  if (b == Button::Long) Serial1.println("#PowerOff by button");

  digitalWrite(LED1, led1);
  digitalWrite(LED2, led2);
  digitalWrite(LED3, led3);
  return b;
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

void powerOff()
{
  pca9541::forceTakeBus(PCA9541_ADDR);

  wdt_reset();
  playPowerOffTone();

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

void powerOffWithDischarge()
{
  pca9541::forceTakeBus(PCA9541_ADDR);

  pcf85263a::clockOutOnInta(true, RTC_ADDR);  // 1024 Hz discharges C21
  for (uint8_t i = 0; i < 3; i++)
  {
    wdt_reset();
    delay(1000);
  }
  wdt_reset();
  pcf85263a::clockOutOnInta(false, RTC_ADDR);

  powerOff();
}

// ---- RTC time (stop-watch mode) ----

static uint8_t rtc_current_time_s100; //.00 part of RTC time
static uint32_t rtc_current_time_s;  // Current RTC time in seconds
static uint32_t eeprom_sync_time;  // Last sync time from EEPROM
static uint32_t eeprom_sync_rtc_seconds; //how many second was on rtc timer when eeprom sync was done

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

void rtcSetSync(uint32_t unixTime, uint32_t rtcSecondsAtSync)
{
  eeprom_sync_time = unixTime;
  eeprom_sync_rtc_seconds = rtcSecondsAtSync;
}

uint32_t rtcSyncSeconds()
{
  return eeprom_sync_rtc_seconds;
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
  return eeprom_sync_time > 0 && rtcOk && rtc_current_time_s >= eeprom_sync_rtc_seconds;
}

uint32_t rtcEpoch()
{
  return rtcSyncValid() ? eeprom_sync_time - eeprom_sync_rtc_seconds : 0;
}

uint32_t getCurrentUnixTime()
{
  return rtcEpoch() + rtc_current_time_s;
}
