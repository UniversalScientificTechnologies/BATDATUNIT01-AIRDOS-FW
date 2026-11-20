// Configuration records and serial numbers in the board EEPROMs, and the
// header of every log file built from them.
#pragma once

#include "config.h"
#include "../../xDOS-versions/generated/eeprom_layout.h"

// ---- EEPROM records and serial numbers ----

bool readEEPROMRecord(uint8_t eeprom_addr, DosimeterEeprom &record);
void readEepromSNToString(uint8_t eeprom_addr, String& dataString);

// ---- Log file header ----

extern String logHeader;              // Device identification header ($DOS, $DIG, $ADC, $BATP); $TIME is appended fresh per file

void buildLogHeader(const DosimeterEeprom &eeprom_record, const DosimeterEeprom &eeprom_adc_record);
