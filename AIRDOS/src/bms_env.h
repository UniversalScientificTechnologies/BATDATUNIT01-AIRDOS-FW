// Battery and environment: charger, battery gauge BQ34Z100, environmental
// sensors; status messages $BATT and $ENV.
#pragma once

#include "config.h"

// ---- Charger and battery gauge ----

extern bool batteryPresent;
extern uint16_t detectedBatteryMv;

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
