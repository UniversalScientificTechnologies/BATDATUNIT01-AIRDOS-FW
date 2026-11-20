#include "rtc.h"

#include <Wire.h>
#include <avr/wdt.h>

#include "output.h"

uint8_t rtc_current_time_s100; //.00 part of RTC time
uint32_t rtc_current_time_s;  // Current RTC time in seconds
uint32_t eeprom_sync_time;  // Last sync time from EEPROM
uint32_t eeprom_sync_rtc_seconds; //how many second was on rtc timer when eeprom sync was done
 


static uint8_t bcdToDec(uint8_t b)
{
  return ( ((b >> 4)*10) + (b%16) );
}

void readRTC()
{
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(0);
  Wire.endTransmission();

  Wire.requestFrom((uint8_t)RTC_ADDR, (uint8_t)6);
  rtc_current_time_s100 = bcdToDec(Wire.read()); //setiny
  uint8_t tm_sec = bcdToDec(Wire.read() & 0x7f); //sekundy
  uint8_t tm_min = bcdToDec(Wire.read() & 0x7f); //minuty
  rtc_current_time_s = bcdToDec(Wire.read()); //hodiny
  rtc_current_time_s += bcdToDec(Wire.read()) * 100UL; //stovky hodin
  rtc_current_time_s += bcdToDec(Wire.read()) * 10000UL; //desetitisíce hodin
  rtc_current_time_s = rtc_current_time_s * 60 * 60 + tm_min * 60 + tm_sec;
}

// Read single register from RTC (PCF? at address RTC_ADDR)
uint8_t readRTCreg(uint8_t reg)
{
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(reg);
  Wire.endTransmission();
  Wire.requestFrom((uint8_t)RTC_ADDR, (uint8_t)1);
  if (Wire.available()) return (uint8_t)Wire.read();
  return 0xFF; // error
}

// Write single register to RTC
void writeRTCreg(uint8_t reg, uint8_t value)
{
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(reg);
  Wire.write(value);
  Wire.endTransmission();
}

// Reset RTC into stopwatch mode using the provided initialization sequence
// and append a log entry to SD card (assumes SD is already initialized and `filename` is set).
void ResetRTC()
{
  // Use the exact sequence provided in AIRDOS04X for initialization
  Wire.beginTransmission(RTC_ADDR); // init clock
  Wire.write((uint8_t)0x23); // Start register
  Wire.write((uint8_t)0x00); // 0x23
  Wire.write((uint8_t)0x00); // 0x24 Two's complement offset value
  Wire.write((uint8_t)0b00000101); // 0x25 Normal offset correction, disable low-jitter mode, set load caps to 6 pF
  Wire.write((uint8_t)0x00); // 0x26 Battery switch reg, same as after a reset
  Wire.write((uint8_t)0x00); // 0x27 Enable CLK pin, using bits set in reg 0x28
  Wire.write((uint8_t)0x97); // 0x28 stop watch mode, no periodic interrupts, CLK pin off
  Wire.write((uint8_t)0x00); // 0x29
  Wire.write((uint8_t)0x00); // 0x2a
  Wire.endTransmission();

  Wire.beginTransmission(RTC_ADDR); // reset clock
  Wire.write(0x2f);
  Wire.write(0x2c);
  Wire.endTransmission();

  Wire.beginTransmission(RTC_ADDR); // start stop-watch
  Wire.write(0x28);
  Wire.write(0x97);
  Wire.endTransmission();

  Wire.beginTransmission(RTC_ADDR); // reset stop-watch
  Wire.write((uint8_t)0x00); // Start register
  Wire.write((uint8_t)0x00); // 0x00
  Wire.write((uint8_t)0x00); // 0x01
  Wire.write((uint8_t)0x00); // 0x02
  Wire.write((uint8_t)0x00); // 0x03
  Wire.write((uint8_t)0x00); // 0x04
  Wire.write((uint8_t)0x00); // 0x05
  Wire.endTransmission();
}


// Convert Unix timestamp to human readable format (UTC)
void unixToDateTime(uint32_t unix_time, uint16_t &year, uint8_t &month, uint8_t &day, 
                    uint8_t &hour, uint8_t &minute, uint8_t &second)
{
  second = unix_time % 60;
  unix_time /= 60;
  minute = unix_time % 60;
  unix_time /= 60;
  hour = unix_time % 24;
  unix_time /= 24;
  
  uint16_t days = unix_time;
  year = 1970;
  
  while (true)
  {
    uint16_t days_in_year = ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0)) ? 366 : 365;
    if (days < days_in_year) break;
    days -= days_in_year;
    year++;
  }
  
  uint8_t days_in_month[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0)) days_in_month[1] = 29;
  
  month = 1;
  while (days >= days_in_month[month - 1])
  {
    days -= days_in_month[month - 1];
    month++;
  }
  day = days + 1;
}

void addHumanReadebleFromUnixTime(uint32_t unixTime, String &s)
{
  uint16_t year;
  uint8_t month, day, hour, minute, second;  
  unixToDateTime(unixTime, year, month, day, hour, minute, second);

  s += String(year);
  s += "-";
  if (month < 10) s += "0";
  s += String(month);
  s += "-";
  if (day < 10) s += "0";
  s += String(day);
  s += " ";
  if (hour < 10) s += "0";
  s += String(hour);
  s += ":";
  if (minute < 10) s += "0";
  s += String(minute);
  s += ":";
  if (second < 10) s += "0";
  s += String(second);
}


// Initialization of the RTC at start-up: INTA in high-Z, stop-watch mode.
void rtcInit()
{
  Wire.beginTransmission(RTC_ADDR); // disable output n INTA
  Wire.write((uint8_t)0x27); // Start register
  Wire.write((uint8_t)0x03); // 0x27 High-Z on INTA pin
  Wire.write((uint8_t)0x97); // 0x28 stop-watch mode, no periodic interrupts, INTA in high-Z
  Wire.endTransmission();

  wdt_reset();

  // Initiation of RTC
  Wire.beginTransmission(RTC_ADDR); // init clock
  Wire.write((uint8_t)0x23); // Start register
  Wire.write((uint8_t)0x00); // 0x23
  Wire.write((uint8_t)0x00); // 0x24 Two's complement offset value
  Wire.write((uint8_t)0b00000101); // 0x25 Normal offset correction, disable low-jitter mode, set load caps to 6 pF
  Wire.write((uint8_t)0x00); // 0x26 Battery switch reg, same as after a reset
  Wire.write((uint8_t)0x03); // 0x27 Enable CLK pin, using bits set in reg 0x28
  Wire.write((uint8_t)0x97); // 0x28 stop watch mode, no periodic interrupts, CLK pin off
  Wire.write((uint8_t)0x00); // 0x29
  Wire.write((uint8_t)0x00); // 0x2a
  Wire.endTransmission();
}

// Verify RTC registers: reg 0x07 bit7 == 0 and reg 0x28 bit4 (RTCM) == 1.
// If not in required mode, initialize to stopwatch and log the change.
void CheckRTCconfig()
{
  uint8_t r07 = readRTCreg(0x07);
  uint8_t r28 = readRTCreg(0x28);

  bool ok07 = ((r07 & 0x80) == 0); // bit7 must be zero
  bool okRTCM = ((r28 & (1<<4)) != 0); // RTCM (bit4) must be 1

  if (!ok07 || !okRTCM)
  {
    ResetRTC();
    // Log action to SD card and UART1
    readRTC();
    String s = "$RTCCHK,";
    s += String(rtc_current_time_s);
    s += ".";
    s += String(rtc_current_time_s100);
    s += ",INIT,reg07=0x";
    if (r07 < 16) s += "0";
    s += String(r07, HEX);
    s += ",reg28=0x";
    if (r28 < 16) s += "0";
    s += String(r28, HEX);

    Serial1.println(s);  // Output to debug UART
    writeToSD(s);
  } else {
    // RTC config is OK - log to SD and UART1
    readRTC();
    String s = "$RTCCHK,";
    s += String(rtc_current_time_s);
    s += ".";
    s += String(rtc_current_time_s100);
    s += ",OK,reg07=0x";
    if (r07 < 16) s += "0";
    s += String(r07, HEX);
    s += ",reg28=0x";
    if (r28 < 16) s += "0";
    s += String(r28, HEX);

    Serial1.println(s);  // Output to debug UART
    writeToSD(s);
  }
}

// Build a fresh $TIME line from the current RTC reading. Called both for the
// initial log header and on each file rotation so the timestamp reflects when
// the file was actually created, not when the measurement started.
void appendTimeLine(String &s)
{
  readRTC();
  uint32_t current_unix_time = 0;
  uint32_t sync_age = 0;
  if (eeprom_sync_time > 0)
  {
    current_unix_time = getCurrentUnixTime();
    sync_age = rtc_current_time_s - eeprom_sync_rtc_seconds;
  }

  s += "\r\n$TIME,";
  s += String(rtc_current_time_s);
  s += ",";
  s += String(eeprom_sync_time);
  s += ",";
  s += String(current_unix_time);
  s += ",";
  s += String(sync_age);
  s += ",";
  addHumanReadebleFromUnixTime(current_unix_time,s);
}
