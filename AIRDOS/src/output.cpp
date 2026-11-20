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

char filename[13] = "";   // "<fn>.TXT"
uint16_t fn;
boolean SDinserted = true;
uint32_t measurement_start_unix_time = 0; // Unix timestamp of measurement start (for $FSEQ)
uint16_t file_seq = 0;              // File sequence number within one measurement (0 = first file)

static void setFilename(uint16_t n)
{
  utoa(n, filename, 10);
  strcat(filename, ".TXT");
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
  sdActive = SDinserted;
  sdError = NULL;
  if (!SDinserted) return false;

  digitalWrite(LED3, HIGH);
  // make sure that the default chip select pin is set to output
  // see if the card is present and can be initialized:
  if (!SD.begin(SS))//, SPI_HALF_SPEED))
  {
    sdError = F("#SD init false");
    SDinserted = false;
  }
  else
  {
    // open the file. note that only one file can be open at a time,
    // so you have to close this one before opening another.
    logFile = SD.open(filename, FILE_WRITE);
    if (!logFile)
    {
      sdError = F("#SD false");
      SDinserted = false;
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
  o.print(file_seq);
  o.print(',');
  o.println(measurement_start_unix_time);
  sdClose();
}

//file log rotation logic.
//filename,fn <>
//logHeader >
void updateUsedFile()
{

  // make sure that the default chip select pin is set to output
  // see if the card is present and can be initialized:
  if (!SD.begin(SS))//, SPI_HALF_SPEED))
  {
    Serial1.println(F("#SD init false"));
    SDinserted = false;
  }
  for (fn = 1; fn<MAXFILES; fn++) // find last file -- tohle najde nenižší neexistující, trochu riskantní
  {
     setFilename(fn);
     if (SD.exists(filename) == 0) break;
  }
  
  if(fn==MAXFILES)
  {
    Serial1.println(F("#No available File, MAXFILES reached"));
    //fatal error...
  }

  blinkLeds(false,true,false,80,5);
  digitalWrite(LED2, HIGH);

  Serial1.print(F("#Filename,"));
  Serial1.println(filename);
  //SD.end()

  // The first file: file sequence 0, measurement start unix time
  writeFileHeader();
}

// Continue in the next file (fn + 1) and write the header to it, so each
// rotated file can be identified on its own.
void nextLogFile()
{
  fn++;
  setFilename(fn);
  file_seq++;
  Serial1.print(F("#Filename,"));
  Serial1.println(filename);

  writeFileHeader();
}

// ---- Buzzer tones and LEDs ----

void playUSBModeChangeTone()
{
  // Signal: USB reader mode activated or normal mode resumed
  // First tone sequence: 2 kHz (high pitched)
  for( uint16_t n=0; n<200; n++)
  {
    delayMicroseconds(250);
    digitalWrite(BUZZER, HIGH);
    delayMicroseconds(250);
    digitalWrite(BUZZER, LOW);
  }
  // Second tone sequence: ~2.8 kHz (higher pitch)
  for( uint16_t n=0; n<200; n++)
  {
    delayMicroseconds(180);
    digitalWrite(BUZZER, HIGH);
    delayMicroseconds(180);
    digitalWrite(BUZZER, LOW);
  }
}


void playPowerOffTone()
{
  for( uint16_t n=0; n<200; n++)
  {
    delayMicroseconds(250);
    digitalWrite(BUZZER, HIGH);
    delayMicroseconds(250);
    digitalWrite(BUZZER, LOW);
  }
}

void playErrorTone()
{
  for( uint16_t n=0; n<200; n++)
  {
    delayMicroseconds(250);
    digitalWrite(BUZZER, HIGH);
    delayMicroseconds(250);
    digitalWrite(BUZZER, LOW);
  }
}

void playPowerOnTone()
{
  for( uint16_t n=0; n<200; n++)
  {
    delayMicroseconds(180);
    digitalWrite(BUZZER, HIGH);
    delayMicroseconds(180);
    digitalWrite(BUZZER, LOW);
  }
}

void playClickChangeTone()
{
   for( uint16_t n=0; n<200; n++)
    {
      delayMicroseconds(150);
      pinMode(BUZZER, OUTPUT);
      digitalWrite(BUZZER, HIGH);
      delayMicroseconds(150);
      pinMode(BUZZER, OUTPUT);
      digitalWrite(BUZZER, LOW);
    }
}

void blinkLeds(bool useLed1, bool useLed2,bool useLed3,uint16_t delayMs, uint8_t count)
{
  uint8_t led1=digitalRead(LED1);
  uint8_t led2=digitalRead(LED2);
  uint8_t led3=digitalRead(LED3); 

  for( uint8_t n=0; n<count; n++)
  {
    delay(delayMs);
    if(useLed1)
      digitalWrite(LED1, HIGH);
    if(useLed2)
      digitalWrite(LED2, HIGH);
    if(useLed3)
      digitalWrite(LED3, HIGH);
    delay(delayMs);
    if(useLed1)
      digitalWrite(LED1, LOW);
    if(useLed2)
      digitalWrite(LED2, LOW);
    if(useLed3)
      digitalWrite(LED3, LOW);
  }

  digitalWrite(LED1, led1);
  digitalWrite(LED2, led2);
  digitalWrite(LED3, led3);

}
