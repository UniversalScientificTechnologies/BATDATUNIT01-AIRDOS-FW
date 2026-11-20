// RTC (stop-watch mode counter) and conversion to Unix time.
#pragma once

#include "config.h"

extern uint8_t rtc_current_time_s100; //.00 part of RTC time
extern uint32_t rtc_current_time_s;  // Current RTC time in seconds
extern uint32_t eeprom_sync_time;  // Last sync time from EEPROM
extern uint32_t eeprom_sync_rtc_seconds; //how many second was on rtc timer when eeprom sync was done

inline uint32_t getCurrentUnixTime()
{
  return rtc_current_time_s+eeprom_sync_time-eeprom_sync_rtc_seconds;
}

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
