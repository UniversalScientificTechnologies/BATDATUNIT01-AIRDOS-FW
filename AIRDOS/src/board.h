// Behaviour of the BATDATUNIT01 board: battery and charger, inputs for the
// modes, the button, tones and LEDs, power-off, the RTC time.
#pragma once

#include "config.h"
#include "modes.h"

// ---- Battery ----

// At start-up: charging off, battery presence from its voltage (with a
// short forced discharge), then the charger set up for it (charging only
// with a battery).
void batteryDetect();
bool batteryIsPresent();
uint16_t batteryDetectedMv();  // voltage measured by batteryDetect()

// ---- Inputs for the modes ----

// GPIO: analog board, USB host, button down (a few us). The I2C inputs and
// the button event are left empty.
Inputs boardReadPins();

// I2C: owner of the bus and VBUS (Unknown when the bus is not ours). VBUS
// is read only with readVbus (no USB host connected, as before); its raw
// value is printed on Serial1 then.
void boardReadBus(Inputs &in, bool readVbus);

// The button is down: LEDs as a countdown (all on, off after 1, 2 and 3 s),
// wait for the release, restore the LEDs and return the event. Held over
// 15 s gives Stuck while the button is still down.
Button waitButtonRelease();

// ---- Tones and LEDs ----

void playUSBModeChangeTone();
void playPowerOffTone();
void playPowerOnTone();
void playClickChangeTone();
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
// Needed when the analog board connector is disconnected.
void powerOffWithDischarge();

// ---- RTC time (stop-watch mode) ----

// Reads the stop-watch; the last values stay when it cannot be read.
void readRTC();
uint32_t rtcSeconds();     // of the last readRTC()
uint8_t rtcHundredths();

// The last synchronization from the EEPROM record (rtc_history[0]): Unix
// time and the stop-watch seconds at that moment; 0, 0 = not synchronized.
void rtcSetSync(uint32_t unixTime, uint32_t rtcSecondsAtSync);
uint32_t rtcSyncUnixTime();
uint32_t rtcSyncSeconds();

// Unix time from the last readRTC() and the synchronization.
uint32_t getCurrentUnixTime();
