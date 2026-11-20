#include "output.h"

#include <SD.h>
#include <stdlib.h>

#include "record.h"
#include "rtc.h"

// ---- Text output ----

static File logFile;  // open between sdOpen() and sdClose()

// Text staged for logFile, written in SD_BUFFER_SIZE chunks and by sdClose().
static uint8_t sdBuffer[SD_BUFFER_SIZE];
static uint16_t sdBufferLen = 0;

static void sdFlush()
{
  if (sdBufferLen > 0 && logFile) logFile.write(sdBuffer, sdBufferLen);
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

// ---- SD card and log files ----

// Log files "<n>.TXT"; a measurement session starts in the lowest number
// not used yet and continues in the following ones (logNextFile()).
static char filename[13] = "";
static uint16_t fileNumber;
static uint16_t fileSequence = 0;      // file within the session, 0 = first ($FSEQ)
static uint32_t sessionStartUnix = 0;  // Unix time of the session start ($FSEQ)

// false after the card failed once; nothing is written to it any more
// until a restart.
static bool cardPresent = true;

static void setFilename(uint16_t n)
{
  fileNumber = n;
  utoa(n, filename, 10);
  strcat(filename, ".TXT");
}

bool sdCardPresent()
{
  return cardPresent;
}

void enableSD()
{
  digitalWrite(SDpower, HIGH);   // SD card power on
  digitalWrite(SPI_MUX_SEL, LOW); // SDcard
}

void disableSD()
{
  digitalWrite(SPI_MUX_SEL, HIGH); // ADC
  digitalWrite(SDpower, LOW);   // SD card power off
  delay(1);
}

static bool sdActive = false;                     // sdOpen() found a card
static const __FlashStringHelper *sdError = NULL;  // reported by sdClose()

bool sdOpen()
{
  sdActive = cardPresent;
  sdError = NULL;
  if (!cardPresent) return false;

  digitalWrite(LED3, HIGH);
  // The card is initialized for every write (SD.begin()); opening the file
  // once for the whole session would be faster - see ROADMAP.
  if (!SD.begin(SS))
  {
    sdError = F("#SD init false");
    cardPresent = false;
  }
  else
  {
    logFile = SD.open(filename, FILE_WRITE);  // appends
    if (!logFile)
    {
      sdError = F("#SD false");
      cardPresent = false;
    }
  }
  return logFile;
}

void sdClose()
{
  if (!sdActive) return;
  sdActive = false;
  sdFlush();
  if (logFile) logFile.close();
  if (sdError) Serial1.println(sdError);

  digitalWrite(SS, HIGH);    // Disable SD card
  digitalWrite(LED3, LOW);
}

// Header of a log file: identification, $TIME, $FSEQ.
static void writeFileHeader()
{
  readRTC();
  sdOpen();
  Out o(TO_SD);
  printLogHeader(o);
  printTimeLine(o);
  o.print(F("$FSEQ,"));
  o.print(fileSequence);
  o.print(',');
  o.println(sessionStartUnix);
  sdClose();
}

static void printFilename()
{
  Serial1.print(F("#Filename,"));
  Serial1.println(filename);
}

void logStart(uint32_t startUnixTime)
{
  sessionStartUnix = startUnixTime;
  fileSequence = 0;

  if (!SD.begin(SS))
  {
    Serial1.println(F("#SD init false"));
    cardPresent = false;
  }
  // The lowest number not on the card yet - a gap left by a deleted file
  // is reused, the files of the session may then not be in a row.
  uint16_t n;
  for (n = 1; n < MAXFILES; n++)
  {
    setFilename(n);
    if (SD.exists(filename) == 0) break;
  }
  if (n == MAXFILES)
  {
    // The last name (MAXFILES - 1) is appended to.
    Serial1.println(F("#No available File, MAXFILES reached"));
  }

  blinkLeds(false,true,false,80,5);
  digitalWrite(LED2, HIGH);

  printFilename();
  writeFileHeader();
}

void logNextFile()
{
  setFilename(fileNumber + 1);
  fileSequence++;
  printFilename();
  writeFileHeader();
}

// ---- Buzzer tones and LEDs ----

// `cycles` periods of a square wave with the half period `halfUs`.
static void beep(uint16_t halfUs, uint16_t cycles)
{
  for (uint16_t n = 0; n < cycles; n++)
  {
    delayMicroseconds(halfUs);
    digitalWrite(BUZZER, HIGH);
    delayMicroseconds(halfUs);
    digitalWrite(BUZZER, LOW);
  }
}

// USB reader mode activated or normal mode resumed: 2 kHz, then ~2.8 kHz.
void playUSBModeChangeTone()
{
  beep(250, 200);
  beep(180, 200);
}

void playPowerOffTone()
{
  beep(250, 200);  // 2 kHz
}

void playPowerOnTone()
{
  beep(180, 200);  // ~2.8 kHz
}

void playClickChangeTone()
{
  pinMode(BUZZER, OUTPUT);
  beep(150, 200);  // ~3.3 kHz
}

// Blink the chosen LEDs `count` times, then restore all three.
void blinkLeds(bool useLed1, bool useLed2, bool useLed3, uint16_t delayMs, uint8_t count)
{
  uint8_t led1 = digitalRead(LED1);
  uint8_t led2 = digitalRead(LED2);
  uint8_t led3 = digitalRead(LED3);

  for (uint8_t n = 0; n < count; n++)
  {
    delay(delayMs);
    if (useLed1) digitalWrite(LED1, HIGH);
    if (useLed2) digitalWrite(LED2, HIGH);
    if (useLed3) digitalWrite(LED3, HIGH);
    delay(delayMs);
    if (useLed1) digitalWrite(LED1, LOW);
    if (useLed2) digitalWrite(LED2, LOW);
    if (useLed3) digitalWrite(LED3, LOW);
  }

  digitalWrite(LED1, led1);
  digitalWrite(LED2, led2);
  digitalWrite(LED3, led3);
}
