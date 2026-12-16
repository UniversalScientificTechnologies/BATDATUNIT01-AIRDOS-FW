#include "output.h"

#include <SD.h>
#include <math.h>
#include <stdlib.h>
#include <avr/wdt.h>

#include <drivers/bq34z100.h>
#include <drivers/ms5611.h>
#include <drivers/pcf85263a.h>
#include <drivers/sht31.h>
#include <xdos_header.h>

#include "board.h"

using namespace xdos;

// ---- Text output ----

static File logFile;  // open between sdOpen() and sdClose()

// Text staged for logFile, written in SD_BUFFER_SIZE chunks and by sdClose().
static uint8_t sdBuffer[SD_BUFFER_SIZE];
static uint16_t sdBufferLen = 0;

// A write wrote less than asked (the card is full, or a write error):
// reported by sdClose() as a failed card.
static bool sdWriteFailed = false;

static void sdFlush()
{
  if (sdBufferLen > 0 && logFile && logFile.write(sdBuffer, sdBufferLen) != sdBufferLen)
    sdWriteFailed = true;
  sdBufferLen = 0;
}

static void sdStage(const uint8_t *buf, size_t n)
{
  while (n > 0)
  {
    if (sdBufferLen == SD_BUFFER_SIZE) sdFlush();
    size_t k = SD_BUFFER_SIZE - sdBufferLen;
    if (k > n) k = n;
    memcpy(sdBuffer + sdBufferLen, buf, k);
    sdBufferLen += k;
    buf += k;
    n -= k;
  }
}

size_t Out::write(const uint8_t *buf, size_t n)
{
  if (to & TO_USB) Serial1.write(buf, n);
  if ((to & TO_SD) && logFile) sdStage(buf, n);
  if (to & TO_HID)
  {
    for (size_t i = 0; i < n; i++)
    {
      for(uint8_t k=0; k<255; k++) if (!digitalRead(RTS)) break;
      delayMicroseconds(50);
      Serial.write(buf[i]);
    }
  }
  return n;
}

void printHex(Print &o, uint8_t value)
{
  char buf[3];
  utoa(value, buf, 16);
  o.print(buf);
}

void printFixed(Print &o, double value, uint8_t decimals)
{
  char buf[33];
  o.print(dtostrf(value, (decimals + 2), decimals, buf));
}

void printValue(Print &o, double value, uint8_t decimals)
{
  if (isnan(value)) o.print(F("NaN"));
  else printFixed(o, value, decimals);
}

// ---- Header of a log file ----

// FW_VERSION ("3.0.2-User"), FW_GIT_HASH and FW_BUILD from scripts/version.py
#if !defined(FW_VERSION) || !defined(FW_BUILD) || !defined(FW_GIT_HASH)
#error "FW_VERSION, FW_BUILD, FW_GIT_HASH: build with PlatformIO (scripts/version.py)"
#endif

void printLogHeader(Print &o)
{
  // The analog board EEPROM: 3.3 V (an RP2040 on it starts too, it does not
  // mind) and the external I2C. Off before: time for the supply to settle.
  bool i2cWasOn = digitalRead(EXT_I2C_EN) == HIGH;
  bool ready = i2cWasOn && digitalRead(POWER3V3) == HIGH;
  analogPowerAcquire();
  digitalWrite(EXT_I2C_EN, HIGH);
  if (!ready) delay(10);

  BoardRecord analogBoard, digitalBoard;
  checkBoardRecord(analogBoard, EEPROM_ANALOG_CFG_ADDR, EEPROM_ANALOG_SN_ADDR);
  checkBoardRecord(digitalBoard, EEPROM_DIGITAL_CFG_ADDR, EEPROM_DIGITAL_SN_ADDR);

  HeaderInfo h;
  h.sensor = &analogBoard;
  h.digital = &digitalBoard;
  h.deviceFallback = TYPE;
  h.digitalFallback = DIGTYPE_FALLBACK;
  h.fwVersion = FW_VERSION;
  h.gitHashAndBuild = FW_GIT_HASH "," FW_BUILD;
  h.hasBattery = true;
  h.batteryPresent = hw(HW_BATTERY);
  h.batteryMv = batteryDetectedMv();
  h.numChannels = 65536;            // 16-bit ADC
  h.integrationPeriodS = 10;        // two Timer 1 periods of 5 s
  h.tickS = 128e-6f;                // Timer 1 and 3: 8 MHz / 1024
  writeHeader(o, h);

  if (!i2cWasOn) digitalWrite(EXT_I2C_EN, LOW);
  analogPowerRelease();
}

// ---- $TIME and $RTCCHK ----

// Convert Unix timestamp to human readable format (UTC)
static void unixToDateTime(uint32_t unix_time, uint16_t &year, uint8_t &month, uint8_t &day,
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
static void printDateTime(Print &o, uint32_t unixTime)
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

// $TIME line from the RTC reading done before (readRTC()): when the file
// was actually created, not when the measurement started. Unix time =
// epoch (Unix time at stop-watch 0, 0 without a valid synchronization) +
// RTC seconds; the sync age is empty without a valid synchronization.
static void printTimeLine(Print &o)
{
  uint32_t now = rtcSeconds();
  rtcUnixNow(now);
  uint32_t epoch = now - rtcSeconds();

  o.print(F("$TIME,"));
  o.print(rtcSeconds());
  o.print(',');
  o.print(epoch);
  o.print(',');
  o.print(now);
  o.print(',');
  uint32_t age;
  if (rtcSyncAgeNow(age)) o.print(age);
  o.print(',');
  printDateTime(o, now);
  o.println();
}

// "0x" and two hex digits.
static void printReg(Print &o, uint8_t value)
{
  o.print(F("0x"));
  if (value < 16) o.print('0');
  printHex(o, value);
}

// $RTCCHK from the last readRTC() and the check at start-up
// (rtcCheckMode()): INIT when the RTC was reset then, OK otherwise.
static void printRtcCheck(Print &o)
{
  uint8_t r07, r28;
  rtcModeRegisters(r07, r28);
  o.print(F("$RTCCHK,"));
  o.print(rtcSeconds());
  o.print('.');
  o.print(rtcHundredths());
  o.print(rtcModeWasOk() ? F(",OK,reg07=") : F(",INIT,reg07="));
  printReg(o, r07);
  o.print(F(",reg28="));
  printReg(o, r28);
  o.println();
}

// ---- $ENV and $BATT ----

// "<count>,<rtc seconds>.<hundredths>," - beginning of $ENV and $BATT,
// from the last readRTC().
static void printCountAndTime(Print &o, uint16_t count)
{
  o.print(count);
  o.print(',');
  o.print(rtcSeconds());
  o.print('.');
  o.print(rtcHundredths());
  o.print(',');
}

// Soft reset and one low repeatability measurement; NaN when the sensor
// does not answer or fails the CRC.
static void readSht31(uint8_t addr, float &temperature, float &humidity)
{
  uint16_t rawT, rawH;
  sht31::softReset(addr);
  if (sht31::measure(addr, sht31::Repeatability::Low, rawT, rawH) != I2cResult::Ok)
  {
    temperature = humidity = NAN;
    return;
  }
  temperature = sht31::temperatureC(rawT);
  humidity = sht31::humidityPercent(rawH);
}

// Reset, PROM and both conversions at OSR 256; NaN when the sensor does
// not answer. The PROM CRC is not enforced yet (not verified on hardware).
static void readMs5611(float &temperature, float &pressure)
{
  temperature = pressure = NAN;
  if (!i2cProbe(MS5611_ADDR)) return;

  ms5611::Prom prom;
  uint32_t d1, d2;
  ms5611::reset(MS5611_ADDR);
  if (ms5611::readProm(prom, MS5611_ADDR) != I2cResult::Ok) return;
  if (ms5611::convertD1(ms5611::Osr::Osr256, d1, MS5611_ADDR) != I2cResult::Ok) return;
  if (ms5611::convertD2(ms5611::Osr::Osr256, d2, MS5611_ADDR) != I2cResult::Ok) return;
  ms5611::compute(prom, d1, d2, temperature, pressure);
}

void writeEnv(uint16_t count)
{
  wdt_enable(WDTO_2S);  // watchdog for preventing I2C hanging

  enableSD();

  analogPowerAcquire();           // Analog power 3.3 V on
  digitalWrite(EXT_I2C_EN, HIGH);// Enable external I2C

  readRTC();

  // A sensor that is not fitted (hwDetect()) is not read: NaN.
  float t1 = NAN, h1 = NAN, t2 = NAN, h2 = NAN, t3 = NAN, p3 = NAN;
  if (hw(HW_SHT31_A)) readSht31(SHT31_ADDR_PRIMARY, t1, h1);
  if (hw(HW_SHT31_B)) readSht31(SHT31_ADDR_SECONDARY, t2, h2);
  if (hw(HW_MS5611)) readMs5611(t3, p3);
  
  digitalWrite(EXT_I2C_EN, LOW);  // Disable external I2C
  analogPowerRelease();           // Analog power 3.3 V off

  wdt_disable();

  // Written only after all sensors are read - the log file is not open
  // while the watchdog guards the I2C bus.
  sdOpen();
  Out o(TO_SD | TO_DEBUG);
  o.print(F("$ENV,"));
  printCountAndTime(o, count);
  printValue(o, t1, 1);
  o.print(',');
  printValue(o, h1, 1);
  o.print(',');
  printValue(o, t2, 1);
  o.print(',');
  printValue(o, h2, 1);
  o.print(',');
  printValue(o, t3, 2);
  o.print(',');
  printValue(o, p3, 2);
  o.println();
  sdClose();
  disableSD();
}

static void writeBatteryLow(uint16_t mv);

void writeBatt(uint16_t count)
{
  enableSD();

  readRTC();

  // All five values or no $BATT: its integer fields cannot be NaN (v2.1).
  int16_t voltage, current, remaining, full, t;
  bool ok = bq34z100::readWord(bq34z100::kCmdVoltage, voltage, BQ34Z100) == I2cResult::Ok &&
            bq34z100::readWord(bq34z100::kCmdAverageCurrent, current, BQ34Z100) == I2cResult::Ok &&
            bq34z100::readWord(bq34z100::kCmdRemainingCapacity, remaining, BQ34Z100) == I2cResult::Ok &&
            bq34z100::readWord(bq34z100::kCmdFullChargeCapacity, full, BQ34Z100) == I2cResult::Ok &&
            bq34z100::readWord(bq34z100::kCmdTemperature, t, BQ34Z100) == I2cResult::Ok;
  if (!ok)
  {
    Serial1.println(F("#BATT not readable"));
    disableSD();
    return;
  }
  double temperature = t * 0.1 - 273.15;  // 0.1 K -> degC

  sdOpen();
  Out o(TO_SD | TO_DEBUG);
  o.print(F("$BATT,"));
  printCountAndTime(o, count);
  o.print((uint16_t)voltage);    // mV
  o.print(',');
  o.print(current);              // mA, negative when discharging
  o.print(',');
  o.print((uint16_t)remaining);  // mAh
  o.print(',');
  o.print((uint16_t)full);       // mAh
  o.print(',');
  printFixed(o, temperature, 2);
  o.println();
  sdClose();
  bool low = batteryCheckLow((uint16_t)voltage);
  {
    sdOpen();
    Out d(TO_SD | TO_USB);
    printBatteryWatch(d);  // diagnostics
    sdClose();
  }
  if (low) writeBatteryLow((uint16_t)voltage);
  disableSD();
}

// The battery is low (batteryCheckLow()): to the card and Serial1; the
// power-off follows at the end of the next block.
static void writeBatteryLow(uint16_t mv)
{
  sdOpen();
  Out o(TO_SD | TO_USB);
  o.print(F("$ERROR,battery low "));
  o.print(mv);
  o.println(F(" mV without USB - powering off"));
  sdClose();
  Serial1.println(F("#PowerOff low battery"));
}

void checkBatteryAtStart()
{
  int16_t voltage;
  I2cResult r = bq34z100::readWord(bq34z100::kCmdVoltage, voltage, BQ34Z100);
  if (r != I2cResult::Ok)
  {
    sdOpen();
    Out d(TO_SD | TO_USB);
    d.print(F("#BATWATCH,gauge not read,"));  // diagnostics
    d.println((uint8_t)r);
    sdClose();
    return;
  }
  bool low = batteryCheckLow((uint16_t)voltage);
  {
    sdOpen();
    Out d(TO_SD | TO_USB);
    printBatteryWatch(d);  // diagnostics
    sdClose();
  }
  if (low) writeBatteryLow((uint16_t)voltage);
}


void writeChg(uint16_t count, bool withBatt)
{
  enableSD();
  readRTC();
  sdOpen();
  {
    Out o(TO_SD | TO_USB);
    o.print(F("$CHG,"));
    printCountAndTime(o, count);
    printChargerStatus(o);
    o.println();
  }
  sdClose();
  if (withBatt) writeBatt(count);
  disableSD();
}

// ---- RP2040 link ----

// Order after the FW AIRDOS05 (DataOut()): the RP2040 is powered when the
// block end starts and starts BTstack while the block goes to the card;
// then 'R' -> block -> 'D', with timeouts instead of waiting for ever and
// without debug characters on Serial1 (the RP2040 hears them).

static uint32_t rpPowerOnMs = 0;
static bool rpOk = true;            // last hand-over worked
static bool rpOkReported = true;    // state written last
static uint8_t rpSkipBlocks = 0;    // blocks left without a hand-over

bool rpLinkBegin()
{
  if (!hw(HW_RP2040)) return false;
  if (rpSkipBlocks > 0)
  {
    rpSkipBlocks--;
    return false;
  }
  while (Serial1.available() > 0) Serial1.read();
  analogPowerAcquire();
  rpPowerOnMs = millis();
  return true;
}

// Waits for `c` on Serial1 until `startMs + timeoutMs`; other bytes ignored.
static bool rpWaitFor(char c, uint32_t startMs, uint32_t timeoutMs)
{
  while ((uint32_t)(millis() - startMs) < timeoutMs)
  {
    wdt_reset();
    if (Serial1.available() > 0 && Serial1.read() == c) return true;
  }
  return false;
}

static void rpFailed()
{
  rpOk = false;
  rpSkipBlocks = RP_RETRY_BLOCKS;
}

bool rpLinkReady()
{
  if (rpWaitFor('R', rpPowerOnMs, RP_READY_TIMEOUT_MS)) return true;
  rpFailed();
  return false;
}

void rpLinkDone()
{
  Serial1.flush();  // the block is out
  if (rpWaitFor('D', millis(), RP_DONE_TIMEOUT_MS)) rpOk = true;
  else rpFailed();
}

void rpLinkEnd()
{
  analogPowerRelease();
  if (rpOk == rpOkReported) return;
  rpOkReported = rpOk;
  if (rpOk)
  {
    Serial1.println(F("#RP2040_OK"));
    return;
  }
  enableSD();
  sdOpen();
  Out o(TO_SD | TO_USB);
  o.println(F("$ERROR,RP2040 not responding - blocks not handed over, retrying"));
  sdClose();
  disableSD();
}

// ---- SD card and log files ----

// Log files "NNNN.TXT" (0001 ... 9999) in folders of a hundred, the folder
// is the number / 100: "00/0001.TXT" ... "00/0099.TXT", "01/0100.TXT" ...
// "99/9999.TXT". A measurement session continues after the highest number
// on the card (logStart()) and in the following ones (logNextFile()).
static char filename[12] = "";       // "DD/NNNN.TXT"
static uint16_t fileNumber;
static bool fileNew = false;           // its folder may not exist yet
static uint16_t fileSequence = 0;      // file within the session, 0 = first ($FSEQ)
static uint32_t sessionStartUnix = 0;  // Unix time of the session start ($FSEQ)

// false after the card failed or is full (no name left, a write wrote less
// than asked); sdMaintenance() tries it again every SD_RETRY_BLOCKS blocks
// (with the error tone).
static bool cardPresent = true;
static uint8_t sdRetryBlocks = 0;

static void put2(char *p, uint8_t v)
{
  p[0] = (char)('0' + v / 10);
  p[1] = (char)('0' + v % 10);
}

static void setFilename(uint16_t n)
{
  fileNumber = n;
  fileNew = true;
  put2(filename, (uint8_t)(n / 100));     // folder
  filename[2] = '/';
  put2(filename + 3, (uint8_t)(n / 100));
  put2(filename + 5, (uint8_t)(n % 100));
  strcpy(filename + 7, ".TXT");
}

// Digits of a name: the value, or -1 when the n characters are not all
// digits.
static int16_t digitsValue(const char *p, uint8_t n)
{
  int16_t v = 0;
  for (uint8_t i = 0; i < n; i++)
  {
    if (p[i] < '0' || p[i] > '9') return -1;
    v = (int16_t)(v * 10 + (p[i] - '0'));
  }
  return v;
}

// listDir() callbacks: the highest folder "DD" and the highest file
// "NNNN.TXT" (other names are ignored).
static void highestFolder(const char *name, boolean isDir, void *ctx)
{
  wdt_reset();
  int16_t v = isDir && strlen(name) == 2 ? digitsValue(name, 2) : -1;
  int16_t *best = (int16_t *)ctx;
  if (v > *best) *best = v;
}

static void highestFile(const char *name, boolean isDir, void *ctx)
{
  wdt_reset();
  int16_t v = !isDir && strlen(name) == 8 && strcmp(name + 4, ".TXT") == 0
                  ? digitsValue(name, 4) : -1;
  int16_t *best = (int16_t *)ctx;
  if (v > *best) *best = v;
}

// The number after the highest one on the card (1 on an empty card): one
// pass through the root (folders) and one through the highest folder
// (files) with SD.listDir() (lib/SD, README.airdos).
static uint32_t fileSearchMs = 0;  // how long the search took (#FILES)

static uint16_t nextFileNumber()
{
  uint32_t t0 = millis();
  int16_t folder = -1;
  SD.listDir("/", highestFolder, &folder);
  uint16_t next = 1;
  if (folder >= 0)
  {
    char path[3];
    put2(path, (uint8_t)folder);
    path[2] = '\0';
    int16_t file = -1;
    SD.listDir(path, highestFile, &file);
    if (file >= 0) next = (uint16_t)(file + 1);
    else if (folder > 0) next = (uint16_t)(folder * 100);  // an empty folder
  }
  fileSearchMs = millis() - t0;
  return next;
}

// FAT date and time of the log files (created, last written): the RTC time
// read last, 2000-01-01 00:00 without a valid synchronization.
static void fatDateTime(uint16_t *date, uint16_t *time)
{
  uint32_t now;
  if (!rtcUnixNow(now))
  {
    *date = FAT_DATE(2000, 1, 1);
    *time = FAT_TIME(0, 0, 0);
    return;
  }
  uint16_t year;
  uint8_t month, day, hour, minute, second;
  unixToDateTime(now, year, month, day, hour, minute, second);
  *date = FAT_DATE(year, month, day);
  *time = FAT_TIME(hour, minute, second);
}

bool sdCardPresent()
{
  return cardPresent;
}

// SD card power. CS (SS, PB4) goes straight to the MAX14502, the other
// lines through the multiplexer: CS held high back-powers an "off" card to
// ~1.8 V, so it never really powers off and keeps its SPI mode (SDSTRESS,
// 20. 11. 2026). Off: CS low after the supply; on: CS high before it, and
// not sooner than SD_MIN_OFF_MS after the power-off (the switch discharges
// the card; re-powered after 1 ms it answered CMD8 with errors). The users
// are counted: the end of a block powers the card once for the block,
// $ENV, $BATT and $ERROR, whose own enableSD()/disableSD() only count.
static uint8_t sdUsers = 0;
static bool sdPowered = true;      // setup() powers the card at start
static uint32_t sdOffSince = 0;    // millis() of the last power-off

void enableSD()
{
  if (sdUsers++ != 0) return;
  if (!sdPowered)
  {
    while (millis() - sdOffSince < SD_MIN_OFF_MS) {}
    digitalWrite(SS, HIGH);         // CS high before the supply
    digitalWrite(SDpower, HIGH);    // SD card power on
    sdPowered = true;
  }
  digitalWrite(SPI_MUX_SEL, LOW);   // SPI to the card
}

void disableSD()
{
  if (sdUsers == 0 || --sdUsers != 0) return;
  digitalWrite(SS, HIGH);
  digitalWrite(SPI_MUX_SEL, HIGH);  // SPI back to the ADC
  digitalWrite(SDpower, LOW);       // SD card power off ...
  digitalWrite(SS, LOW);            // ... really: no back-powering through CS
  sdPowered = false;
  sdOffSince = millis();
  delay(1);
}

static bool sdActive = false;                     // sdOpen() found a card
static const __FlashStringHelper *sdError = NULL;  // reported by sdClose()

static void printFilename()
{
  Serial1.print(F("#Filename,"));
  Serial1.println(filename);
}

// The folder of a new file. When a file has its name (left by a power loss
// in mkdir(), or not ours), the next free folder is taken, with the first
// number in it. false: the card failed or is full.
static bool makeFolder()
{
  while (true)
  {
    char folder[3] = {filename[0], filename[1], '\0'};
    if (!SD.mkdir(folder)) return false;  // true when the name exists
    if (SD.isDir(folder)) return true;
    uint16_t n = (fileNumber / 100 + 1) * 100;
    if (n >= MAXFILES) return false;
    setFilename(n);
    printFilename();
  }
}

bool sdOpen()
{
  sdActive = cardPresent;
  sdError = NULL;
  if (!cardPresent) return false;

  digitalWrite(LED_CARD, HIGH);
  // The card is initialized for every write (SD.begin()); opening the file
  // once for the whole session would be faster - see ROADMAP.
  if (!SD.begin(SS))
  {
    sdError = F("#SD init false");
    cardPresent = false;
  }
  else
  {
    bool folderOk = !fileNew || makeFolder();
    fileNew = false;
    if (folderOk) logFile = SD.open(filename, FILE_WRITE);  // appends
    if (!logFile)
    {
      sdError = F("#SD false");
      cardPresent = false;
    }
  }
  return logFile;
}

// The search for free space on the card (a nearly full FAT32 card), when it
// took long.
static const uint16_t ALLOC_REPORT_MS = 100;

static void printAllocSearch(Print &o)
{
  if (SdVolume::allocSearchMs < ALLOC_REPORT_MS) return;
  o.print(F("#ALLOC,"));
  o.println(SdVolume::allocSearchMs);
  SdVolume::allocSearchMs = 0;
}

void sdClose()
{
  if (!sdActive) return;
  sdActive = false;
  sdFlush();
  if (logFile) logFile.close();
  printAllocSearch(Serial1);  // not reported in the file header
  SdVolume::allocSearchMs = 0;
  if (sdWriteFailed)
  {
    sdWriteFailed = false;
    sdError = F("#SD write failed");
    cardPresent = false;
  }
  if (sdError)
  {
    Serial1.println(sdError);
    if (!cardPresent)  // the card failed now: error tone, a new try later
    {
      playErrorTone();
      sdRetryBlocks = SD_RETRY_BLOCKS;
    }
  }

  digitalWrite(SS, HIGH);    // Disable SD card
  digitalWrite(LED_CARD, LOW);
}

// Start of a log file: the header, $FSEQ, #HW_CAPS, then $TIME and
// $RTCCHK (in every file, v2.1). The time lines go to Serial1 too.
static void writeFileHeader()
{
  readRTC();
  sdOpen();
  Out o(TO_SD);
  printLogHeader(o);
  o.print(F("$FSEQ,"));
  o.print(fileSequence);
  o.print(',');
  o.println(sessionStartUnix);
  printHwCaps(o);
  if (fileSearchMs)  // the search of the file number (diagnostics, stage 22)
  {
    o.print(F("#FILES,"));
    o.println(fileSearchMs);
    fileSearchMs = 0;
  }
  Out both(TO_SD | TO_USB);
  printAllocSearch(both);  // of the folder and the first cluster of the file
  printTimeLine(both);
  printRtcCheck(both);
  sdClose();
}

// The card failed or is full: error tone, a new try in SD_RETRY_BLOCKS.
static void sdFailed()
{
  cardPresent = false;
  playErrorTone();
  sdRetryBlocks = SD_RETRY_BLOCKS;
}

// The file after the highest number on the card; false when all names up
// to 9999 are used - a full card is an error like a failed one.
static bool setNextFile()
{
  uint16_t n = nextFileNumber();
  if (n >= MAXFILES)
  {
    Serial1.println(F("#No available File, MAXFILES reached"));
    return false;
  }
  setFilename(n);
  return true;
}

void logStart(uint32_t startUnixTime)
{
  sessionStartUnix = startUnixTime;
  fileSequence = 0;
  SdFile::dateTimeCallback(fatDateTime);

  setFilename(1);
  if (!SD.begin(SS))
  {
    Serial1.println(F("#SD init false"));
    cardPresent = false;
  }
  else if (!setNextFile())
  {
    cardPresent = false;  // full
  }

  blinkLeds(false,true,false,80,5);
  digitalWrite(LED2, HIGH);

  if (cardPresent)
  {
    printFilename();
    writeFileHeader();
  }
  // No card or a full one at the start: error tone, a new try later
  // (unless sdClose() reported it already, opening the first file failed).
  if (!cardPresent && sdRetryBlocks == 0) sdFailed();
}

void logNextFile()
{
  fileSequence++;
  if (fileNumber + 1 >= MAXFILES)  // full: an error like a failed card
  {
    Serial1.println(F("#No available File, MAXFILES reached"));
    sdFailed();
    return;
  }
  setFilename(fileNumber + 1);
  printFilename();
  writeFileHeader();
}

void sdMaintenance()
{
  if (cardPresent) return;
  if (sdRetryBlocks > 0 && --sdRetryBlocks > 0) return;
  sdRetryBlocks = SD_RETRY_BLOCKS;
  bool begun = SD.begin(SS);
  if (!begun) Serial1.println(F("#SD init false"));
  if (begun && setNextFile())  // works again (maybe another card): a new file
  {
    cardPresent = true;
    Serial1.println(F("#SD ok"));
    playPowerOnTone();
    fileSequence++;
    printFilename();
    writeFileHeader();
    return;
  }
  playErrorTone();  // still no card or full: reminded every SD_RETRY_BLOCKS blocks
}
