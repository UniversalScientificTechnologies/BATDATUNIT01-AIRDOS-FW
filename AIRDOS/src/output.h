// Output: text output to the SD card and the serial lines, SD card power,
// log files and their rotation, the header of a file, the status messages
// $TIME, $RTCCHK, $ENV and $BATT.
#pragma once

#include "config.h"

#include <xdos_eeprom.h>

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
// printFixed(), "NaN" for a value that is not known.
void printValue(Print &o, double value, uint8_t decimals);

// ---- SD card and log files ----

// SD card power on and SPI to the card / SPI back to the ADC and the card
// really off (CS low). Nested calls only count users: the card is switched
// by the first enableSD() and the last disableSD().
void enableSD();
void disableSD();

// Opens the log file for TO_SD (SD.begin() and open, LED3 on); false if
// there is no card. Every sdOpen() is closed with sdClose(), which writes
// the rest of the buffer and reports a failure of the card on Serial1.
bool sdOpen();
void sdClose();

// false once the card failed (no card, cannot be opened) - until a restart.
bool sdCardPresent();

// The board records for the header of every file (read at start-up; the
// analog board EEPROM is off during the measurement).
void logSetBoards(const xdos::BoardRecord *analog, const xdos::BoardRecord *digital);

// Header of a log file, xDOS VERSION_2.1 (xDOS-lib writeHeader()).
void printLogHeader(Print &o);

// Start of a measurement session: the first free file and its header
// ($FSEQ with sequence 0 and startUnixTime).
void logStart(uint32_t startUnixTime);
// Continue the session in the next file, with its own header.
void logNextFile();
// At the end of every block (the card powered): a failed card is tried
// again every SD_RETRY_BLOCKS blocks - back: "#SD ok", a tone and a new file
// with its header; still failing: the error tone.
void sdMaintenance();

// ---- RP2040 link (AIRDOS05, hw(HW_RP2040)) ----

// The end of a block, before it goes to the SD card: false without an
// RP2040 or while waiting after a failure; true: Serial1 input flushed and
// the analog power (RP2040) on - it starts while the block is written.
bool rpLinkBegin();
// After the SD card: wait for 'R' (RP2040 ready); true = send the block
// to Serial1 now, then rpLinkDone().
bool rpLinkReady();
// Wait for 'D' (RP2040 done).
void rpLinkDone();
// After the rest of the end of the block ($ENV, $BATT): analog power off,
// a change of the RP2040 state reported (#, $ERROR on the card).
void rpLinkEnd();

// ---- Status messages ----

// $ENV (SHT31 x2, MS5611) and $BATT (gauge) of block `count`.
void writeEnv(uint16_t count);
void writeBatt(uint16_t count);
// Start of the measurement (the first file open for writing): the gauge
// voltage checked as with $BATT; a low battery written to the card.
void checkBatteryAtStart();
// $CHG,<count>,<tm>.<tm_s100>,<vbus>,<chg_stat>,0x<fault> - the charger
// state (stage 20); with withBatt a $BATT of the same block too.
void writeChg(uint16_t count, bool withBatt);
