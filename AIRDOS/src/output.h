// Output: text output to the SD card and the serial lines, SD card power,
// log files and their rotation; buzzer tones and LEDs.
#pragma once

#include "config.h"

// ---- Text output ----

// Where a text line goes.
enum : uint8_t
{
  TO_SD = 1,   // the open log file, see sdOpen()
  TO_USB = 2,  // Serial1: debug terminal (USB bridge)
  TO_HID = 4,  // Serial: data line, byte by byte with the RTS handshake
};

// Copy of the data messages for the debug terminal.
#ifdef DEBUG
#define TO_DEBUG TO_USB
#else
#define TO_DEBUG 0
#endif

// A Print that writes to the outputs in `to` - numbers, F() strings and
// all of Print's formatting go out without building the line in memory;
// a line ends with println() ("\r\n").
class Out : public Print
{
public:
  explicit Out(uint8_t to) : to(to) {}

  using Print::write;
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t *buf, size_t n) override;

private:
  const uint8_t to;
};

// The same text as String(value, HEX): lowercase, no leading zero.
void printHex(Print &o, uint8_t value);
// The same text as String(value, decimals) (dtostrf).
void printFixed(Print &o, double value, uint8_t decimals);

// ---- SD card and log files ----

void enableSD();   // SD card power on, SPI to the card
void disableSD();  // SPI back to the ADC, SD card power off

// Opens the log file for TO_SD (SD.begin() and open, LED3 on); false if
// there is no card. Every sdOpen() is closed with sdClose(), which writes
// the rest of the buffer and reports a failure of the card on Serial1.
bool sdOpen();
void sdClose();

// false once the card failed (no card, cannot be opened) - until a restart.
bool sdCardPresent();

// Start of a measurement session: the first free file and its header
// ($FSEQ with sequence 0 and startUnixTime).
void logStart(uint32_t startUnixTime);
// Continue the session in the next file, with its own header.
void logNextFile();

// ---- Buzzer tones and LEDs ----

void playUSBModeChangeTone();
void playPowerOffTone();
void playPowerOnTone();
void playClickChangeTone();
void blinkLeds(bool useLed1, bool useLed2, bool useLed3, uint16_t delayMs, uint8_t count);
