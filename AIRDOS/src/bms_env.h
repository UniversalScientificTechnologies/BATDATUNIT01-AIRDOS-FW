// Battery and environment: charger, battery gauge BQ34Z100, environmental
// sensors; status messages $BATT and $ENV.
#pragma once

#include "config.h"

// ---- Charger and battery gauge ----

// At start-up: charging off, battery presence from its voltage, then the
// charger configured for it (charging only with a battery).
void batteryDetect();
bool batteryIsPresent();
uint16_t batteryDetectedMv();  // voltage measured by batteryDetect()

uint8_t readChargerReg(uint8_t regaddr);
uint16_t readChargerReg16(uint8_t regaddr);
void writeChargerReg(uint8_t regaddr, uint8_t value);
void configCharger(bool EnCharging);
bool detectBatteryPresence(uint16_t &batteryMv);
uint8_t getChargerVBUSVoltage();
int16_t readBat(int8_t regaddr);

// ---- Status messages $ENV and $BATT ----

void EnvOut();
void BattOut();
