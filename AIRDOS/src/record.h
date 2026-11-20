// Configuration records and serial numbers in the board EEPROMs, and the
// header of every log file built from them.
#pragma once

#include "config.h"
#include "../../xDOS-versions/generated/eeprom_layout.h"

// ---- EEPROM records and serial numbers ----

bool readEEPROMRecord(uint8_t eeprom_addr, DosimeterEeprom &record);
void readEepromSN(uint8_t eeprom_addr, uint8_t sn[16]);

// ---- Log file header ----

// Reads the serial numbers and keeps what the header needs from the records
// (eeprom_record: digital board, eeprom_adc_record: analog board; a record
// that could not be read is zero-initialized). Once at start-up.
void initLogHeader(const DosimeterEeprom &eeprom_record, const DosimeterEeprom &eeprom_adc_record);

// Identification header of a log file ($DOS, $DIG, $DIG_NAME, $ADC,
// $ADC_NAME, $CALIB, $BATP), each line ended by println().
void printLogHeader(Print &o);
