// Output: SD card power, log files and their rotation; buzzer tones and LEDs.
#pragma once

#include "config.h"

// ---- SD card and log files ----

extern String filename;
extern uint16_t fn;
extern boolean SDinserted;
extern uint32_t measurement_start_unix_time; // Unix timestamp of measurement start (for $FSEQ)
extern uint16_t file_seq;              // File sequence number within one measurement (0 = first file)

void enableSD();
void disableSD();
void writeToSD(const String &dataString);
void updateUsedFile();
void nextLogFile();

// ---- Buzzer tones and LEDs ----

void playUSBModeChangeTone();
void playPowerOffTone();
void playErrorTone();
void playPowerOnTone();
void playClickChangeTone();
void blinkLeds(bool useLed1, bool useLed2,bool useLed3,uint16_t delayMs, uint8_t count);
