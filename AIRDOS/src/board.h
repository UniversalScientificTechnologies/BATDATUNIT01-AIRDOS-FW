// Behaviour of the BATDATUNIT01 board: battery and charger, inputs for the
// modes, the button, tones and LEDs, power-off, the RTC time.
#pragma once

#include "config.h"
#include "modes.h"

#include <xdos_eeprom.h>

// ---- Hardware capabilities (HW_VARIANTY.md) ----

enum HwCap : uint16_t
{
  // from the device type in the analog record, or HW_CAPS_DEFAULT
  HW_RP2040 = 1 << 0,             // RP2040 on the analog board (AIRDOS05)
  // detected at start-up
  HW_BATTERY = 1 << 1,            // main battery present (batteryDetect())
  HW_SHT31_A = 1 << 2,            // SHT31 answers on 0x44
  HW_SHT31_B = 1 << 3,            // SHT31 answers on 0x45
  HW_MS5611 = 1 << 4,             // MS5611 answers on 0x77
  // source flag
  HW_CAPS_FROM_EEPROM = 1u << 15,  // HW_RP2040 from a valid record, not the build default
};

// What a unit has without a valid analog record - by the build env
// (config.h: AIRDOS05 HW_RP2040, otherwise 0).
#ifndef HW_CAPS_DEFAULT
#define HW_CAPS_DEFAULT 0
#endif

// Once at the start of the measurement, after batteryDetect() and with the
// external I2C and the analog power on: fills the capabilities. With an
// RP2040 the analog power goes off (as the FW AIRDOS05: the RP2040 runs
// only while a block is handed over).
void hwDetect(const xdos::BoardRecord &analog);
bool hw(uint16_t cap);
uint16_t hwCaps();
// "#HW_CAPS,0x<mask>,<eeprom|default>,<bits>" - on Serial1 at start-up
// and in the header of every log file.
void printHwCaps(Print &o);

// ---- Analog power POWER3V3 ----

// The analog board power (on AIRDOS05 it powers the RP2040 too) with a use
// count: on with the first user, off after the last one.
void analogPowerAcquire();
void analogPowerRelease();

// ---- Battery ----

// At start-up: charging off, battery presence, then the charger set up for
// it (charging only with a battery). Without USB the battery is present
// (the unit runs from it); with USB from its voltage, measured with a short
// forced discharge. Without USB and no charger measurement the voltage is
// the gauge's, read GAUGE_READY_MS after the start at the earliest.
void batteryDetect();
// Charger state changes, for $CHG.
enum : uint8_t
{
  CHG_CHANGED = 1,  // VBUS, CHG_STAT or a fault differs from the last read
  CHG_USB = 2,      // VBUS did (USB plugged in or out)
};
// At the end of every block: USB plugged in since the last check - the
// charger set up again (it may have reset itself to its defaults); reads
// VBUS, CHG_STAT and the faults and returns what changed (CHG_*).
uint8_t chargerTrackVbus();
// At the start of the measurement: the charger state read afresh (always
// CHG_CHANGED when readable).
uint8_t chargerStart();
// "<vbus 0|1>,<chg_stat>,0x<fault>" of the last read.
void printChargerStatus(Print &o);
bool batteryIsPresent();
// Gauge voltage `mv` of the cell: when the unit runs from it (no USB) and
// mv < VBAT_LOW_MV, the battery is low - the measurement powers off at the
// end of the next block (Inputs::batteryLow). True only when it became low
// now (to write it once). USB present clears it.
bool batteryCheckLow(uint16_t mv);
// Diagnostics (57.TXT: no $BATT in every block below 2.8 V): the last
// check as "#BATWATCH,<mV>,<vbus>,<vbus read result>,<watch>,<low>".
void printBatteryWatch(Print &o);
// No USB and the last voltage below VBAT_WATCH_MV: $BATT (and the check)
// in every block.
bool batteryWatchNeeded();
uint16_t batteryDetectedMv();  // voltage measured by batteryDetect()

// ---- Inputs for the modes ----

// GPIO: analog board, USB host, button down (a few us). The I2C inputs and
// the button event are left empty.
Inputs boardReadPins();

// I2C: owner of the bus and VBUS (Unknown when the bus is not ours). VBUS
// is read only with readVbus (no USB host connected, as before); its raw
// value is printed on Serial1 then.
void boardReadBus(Inputs &in, bool readVbus);

// The button is down and not ignored: presses that ended with the button
// still down are counted, every release seen takes one off; at 3 (stuck)
// the button is ignored.
bool buttonPressed();
// The button is down: with tick a tick (registered), LEDs as a countdown (all on, off
// after 1, 2 and 3 s), wait for the release, restore the LEDs and return
// the event. Held over 15 s gives Stuck while the button is still down;
// with refuseLong (external power) a press over 3 s returns Long at once.
// Presses returned while still down are counted (buttonPressed()).
Button waitButtonRelease(bool refuseLong, bool tick);
// After a long press: "#PowerOff by button", or refused (external power):
// "#PowerOff refused (external power present)" and two short beeps.
void reportPowerOffPress(bool refused);

// ---- Tones and LEDs ----

void playUSBModeChangeTone();
void playPowerOffTone();
void playPowerOnTone();
void playClickChangeTone();
void playTickTone();  // a short tick: the button press is registered
void playErrorTone(); // three deep tones: the SD card does not work
// Blink the chosen LEDs `count` times, then restore all three.
void blinkLeds(bool useLed1, bool useLed2, bool useLed3, uint16_t delayMs, uint8_t count);

// ---- Power-off ----

// Ship mode (charger BATFET off), without discharging C21 - for the
// power-off by the button: C21 keeps the QON node high, so the unit stays
// off. On battery power the MCU loses power here
// and never returns; with external power the charger ignores it and the
// function returns after 5 s - the caller continues (afterIgnoredPowerOff()).
void powerOff();

// Discharge C21 (1024 Hz on the RTC INTA pin, 3 s), then powerOff().
// Needed when the analog board connector is disconnected. Returns false
// without the power-off when the analog board was put back in meanwhile
// (inserting it starts only a unit that is already off); true when the
// power-off did not happen (external power), as powerOff().
bool powerOffWithDischarge();

// ---- SD card supply ----

// The card really off, then on - its state (SPI mode after SD.begin(), SD
// mode after the card reader) ends only with that. The card reader has to
// be set before or after it by the caller; the SPI is left on the ADC side.
void sdPowerCycle();

// ---- RTC time (stop-watch mode) ----

// Reads the stop-watch; the last values stay when it cannot be read.
void readRTC();
uint32_t rtcSeconds();     // of the last readRTC()
uint8_t rtcHundredths();

// The last synchronization from the EEPROM record (rtc_history[0]):
// reference_timestamp (Unix time at stop-watch 0, not the time of the
// synchronization) and the stop-watch seconds at the synchronization;
// 0, 0 = not synchronized.
void rtcSetSync(uint32_t referenceTime, uint32_t rtcSecondsAtSync);
uint32_t rtcSyncSeconds();

// Once at start-up: RTC in the stop-watch mode (registers 0x07, 0x28)? If
// not, it is reset to it - the time is then relative only (INIT).
void rtcCheckMode();
bool rtcModeWasOk();                 // OK / INIT of $RTCCHK
void rtcModeRegisters(uint8_t &reg07, uint8_t &reg28);  // as read by rtcCheckMode()

// The synchronization applies: a sync record, the RTC not reset at
// start-up and its counter not below the one at the synchronization.
bool rtcSyncValid();

// Unix time at which the stop-watch counter was 0 (0 without a valid
// synchronization): Unix time = rtcEpoch() + rtcSeconds().
uint32_t rtcEpoch();

// Unix time from the last readRTC(): rtcEpoch() + rtcSeconds().
uint32_t getCurrentUnixTime();
