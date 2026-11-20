#include "output.h"

#include <SD.h>

#include "record.h"
#include "rtc.h"

// ---- SD card and log files ----

String filename = "";
uint16_t fn;
boolean SDinserted = true;
uint32_t measurement_start_unix_time = 0; // Unix timestamp of measurement start (for $FSEQ)
uint16_t file_seq = 0;              // File sequence number within one measurement (0 = first file)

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

void writeToSD(const String &dataString)
{
  if (SDinserted)
  {
    digitalWrite(LED3, HIGH);
    // make sure that the default chip select pin is set to output
    // see if the card is present and can be initialized:
    if (!SD.begin(SS))//, SPI_HALF_SPEED))
    {
      Serial1.println("#SD init false");
      SDinserted = false;
      // don't do anything more:
    }
    else
    {
      // open the file. note that only one file can be open at a time,
      // so you have to close this one before opening another.
      File dataFile = SD.open(filename, FILE_WRITE);

      // if the file is available, write to it:
      if (dataFile)
      {
        dataFile.println(dataString);  // write to SDcard (800 ms)
        dataFile.close();
      }
      // if the file isn't open, pop up an error:
      else
      {
        Serial1.println("#SD false");
        SDinserted = false;
      }
    }

    digitalWrite(SS, HIGH);    // Disable SD card     
    digitalWrite(LED3, LOW);
  }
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
    Serial1.println("#SD init false");
    SDinserted = false;
  }
  for (fn = 1; fn<MAXFILES; fn++) // find last file -- tohle najde nenižší neexistující, trochu riskantní
  {
     filename = String(fn) + ".TXT";
     if (SD.exists(filename) == 0) break;
  }
  
  if(fn==MAXFILES)
  {
    Serial1.println("#No available File, MAXFILES reached");
    //fatal error...
  }

  blinkLeds(false,true,false,80,5);
  digitalWrite(LED2, HIGH);

  Serial1.print("#Filename,");
  Serial1.println(filename);
  //SD.end()


  String dataString = logHeader;
  appendTimeLine(dataString);

  // Append $FSEQ line to the first file header (file sequence 0, measurement start unix time)
  dataString += "\r\n$FSEQ,";
  dataString += String(file_seq);
  dataString += ",";
  dataString += String(measurement_start_unix_time);

  writeToSD(dataString);

}

// Continue in the next file (fn + 1) and write the header to it.
void nextLogFile()
{
  fn++;
  filename = String(fn) + ".TXT";
  file_seq++;
  Serial1.print("#Filename,");
  Serial1.println(filename);

  // Write detector identification header + $FSEQ line to the new file,
  // so each rotated file can be identified on its own.
  String hdr = logHeader;
  appendTimeLine(hdr);
  hdr += "\r\n$FSEQ,";
  hdr += String(file_seq);
  hdr += ",";
  hdr += String(measurement_start_unix_time);

  writeToSD(hdr);    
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
