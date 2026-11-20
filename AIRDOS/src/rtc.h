// RTC (stop-watch mode counter) and conversion to Unix time.
#pragma once

#include "config.h"

// Stop-watch time of the last readRTC(): seconds and hundredths.
uint32_t rtcSeconds();
uint8_t rtcHundredths();

// The last synchronization of the RTC from the EEPROM record
// (rtc_history[0]): Unix time and the stop-watch seconds at that moment;
// 0, 0 = not synchronized.
void rtcSetSync(uint32_t unixTime, uint32_t rtcSecondsAtSync);

// Unix time from the last readRTC() and the synchronization.
uint32_t getCurrentUnixTime();

void rtcInit();
void readRTC();
uint8_t readRTCreg(uint8_t reg);
void writeRTCreg(uint8_t reg, uint8_t value);
void ResetRTC();
void CheckRTCconfig();
void unixToDateTime(uint32_t unix_time, uint16_t &year, uint8_t &month, uint8_t &day,
                    uint8_t &hour, uint8_t &minute, uint8_t &second);
void printDateTime(Print &o, uint32_t unixTime);
// $TIME line from the last readRTC(), ended by println().
void printTimeLine(Print &o);
