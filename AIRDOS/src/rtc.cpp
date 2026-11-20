#include "rtc.h"

#include <avr/wdt.h>

#include <drivers/pcf85263a.h>

#include "output.h"

using namespace xdos;

static uint8_t rtc_current_time_s100; //.00 part of RTC time
static uint32_t rtc_current_time_s;  // Current RTC time in seconds
static uint32_t eeprom_sync_time;  // Last sync time from EEPROM
static uint32_t eeprom_sync_rtc_seconds; //how many second was on rtc timer when eeprom sync was done

uint32_t rtcSeconds()
{
  return rtc_current_time_s;
}

uint8_t rtcHundredths()
{
  return rtc_current_time_s100;
}

void rtcSetSync(uint32_t unixTime, uint32_t rtcSecondsAtSync)
{
  eeprom_sync_time = unixTime;
  eeprom_sync_rtc_seconds = rtcSecondsAtSync;
}

uint32_t getCurrentUnixTime()
{
  return rtc_current_time_s+eeprom_sync_time-eeprom_sync_rtc_seconds;
}

// Stop-watch time of the RTC; the last values stay when it cannot be read.
void readRTC()
{
  pcf85263a::readStopwatch(rtc_current_time_s, rtc_current_time_s100, RTC_ADDR);
}

// Read single register from RTC, 0xFF on an error.
uint8_t readRTCreg(uint8_t reg)
{
  uint8_t value;
  if (pcf85263a::readReg(reg, value, RTC_ADDR) != I2cResult::Ok) return 0xFF;
  return value;
}

// Write single register to RTC
void writeRTCreg(uint8_t reg, uint8_t value)
{
  pcf85263a::writeRegs(reg, &value, 1, RTC_ADDR);
}

// Reset RTC into stopwatch mode using the provided initialization sequence.
void ResetRTC()
{
  // Use the exact sequence provided in AIRDOS04X for initialization
  static const uint8_t init[] = {
    0x00,        // 0x23
    0x00,        // 0x24 Two's complement offset value
    0b00000101,  // 0x25 Normal offset correction, disable low-jitter mode, set load caps to 6 pF
    0x00,        // 0x26 Battery switch reg, same as after a reset
    0x00,        // 0x27 Enable CLK pin, using bits set in reg 0x28
    0x97,        // 0x28 stop watch mode, no periodic interrupts, CLK pin off
    0x00,        // 0x29
    0x00,        // 0x2a
  };
  pcf85263a::writeRegs(0x23, init, sizeof(init), RTC_ADDR);  // init clock

  writeRTCreg(0x2f, 0x2c);  // reset clock
  writeRTCreg(0x28, 0x97);  // start stop-watch

  static const uint8_t zero[6] = {};  // 0x00 - 0x05
  pcf85263a::writeRegs(0x00, zero, sizeof(zero), RTC_ADDR);  // reset stop-watch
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

// Prints a number with a leading zero below 10.
static void print2(Print &o, uint8_t value)
{
  if (value < 10) o.print('0');
  o.print(value);
}

// "YYYY-MM-DD hh:mm:ss" (UTC) of a Unix timestamp.
void printDateTime(Print &o, uint32_t unixTime)
{
  uint16_t year;
  uint8_t month, day, hour, minute, second;  
  unixToDateTime(unixTime, year, month, day, hour, minute, second);

  o.print(year);
  o.print('-');
  print2(o, month);
  o.print('-');
  print2(o, day);
  o.print(' ');
  print2(o, hour);
  o.print(':');
  print2(o, minute);
  o.print(':');
  print2(o, second);
}


// Initialization of the RTC at start-up: INTA in high-Z, stop-watch mode.
void rtcInit()
{
  static const uint8_t inta[] = {
    0x03,  // 0x27 High-Z on INTA pin
    0x97,  // 0x28 stop-watch mode, no periodic interrupts, INTA in high-Z
  };
  pcf85263a::writeRegs(0x27, inta, sizeof(inta), RTC_ADDR);  // disable output n INTA

  wdt_reset();

  // Initiation of RTC
  static const uint8_t init[] = {
    0x00,        // 0x23
    0x00,        // 0x24 Two's complement offset value
    0b00000101,  // 0x25 Normal offset correction, disable low-jitter mode, set load caps to 6 pF
    0x00,        // 0x26 Battery switch reg, same as after a reset
    0x03,        // 0x27 Enable CLK pin, using bits set in reg 0x28
    0x97,        // 0x28 stop watch mode, no periodic interrupts, CLK pin off
    0x00,        // 0x29
    0x00,        // 0x2a
  };
  pcf85263a::writeRegs(0x23, init, sizeof(init), RTC_ADDR);  // init clock
}

// "0x" and two hex digits.
static void printReg(Print &o, uint8_t value)
{
  o.print(F("0x"));
  if (value < 16) o.print('0');
  printHex(o, value);
}

// Verify RTC registers: reg 0x07 bit7 == 0 and reg 0x28 bit4 (RTCM) == 1.
// If not in required mode, initialize to stopwatch and log the change.
void CheckRTCconfig()
{
  uint8_t r07 = readRTCreg(0x07);
  uint8_t r28 = readRTCreg(0x28);

  bool ok07 = ((r07 & 0x80) == 0); // bit7 must be zero
  bool okRTCM = ((r28 & (1<<4)) != 0); // RTCM (bit4) must be 1
  bool ok = ok07 && okRTCM;

  if (!ok)
  {
    ResetRTC();
  }

  // Log the check to SD card and UART1
  readRTC();
  sdOpen();
  Out o(TO_SD | TO_USB);
  o.print(F("$RTCCHK,"));
  o.print(rtc_current_time_s);
  o.print('.');
  o.print(rtc_current_time_s100);
  o.print(ok ? F(",OK,reg07=") : F(",INIT,reg07="));
  printReg(o, r07);
  o.print(F(",reg28="));
  printReg(o, r28);
  o.println();
  sdClose();
}

// $TIME line from the RTC reading done before (readRTC()). Printed both for
// the initial log header and on each file rotation so the timestamp reflects
// when the file was actually created, not when the measurement started.
void printTimeLine(Print &o)
{
  uint32_t current_unix_time = 0;
  uint32_t sync_age = 0;
  if (eeprom_sync_time > 0)
  {
    current_unix_time = getCurrentUnixTime();
    sync_age = rtc_current_time_s - eeprom_sync_rtc_seconds;
  }

  o.print(F("$TIME,"));
  o.print(rtc_current_time_s);
  o.print(',');
  o.print(eeprom_sync_time);
  o.print(',');
  o.print(current_unix_time);
  o.print(',');
  o.print(sync_age);
  o.print(',');
  printDateTime(o, current_unix_time);
  o.println();
}
