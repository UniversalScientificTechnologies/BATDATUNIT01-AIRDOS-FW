// AIRDOS on BATDATUNIT01: start-up and the dispatcher of the modes.
// Every mode has a function that runs until the mode is left and returns
// the next one (ARCHITEKTURA.md, "Režimy a stavový automat"); the rules
// are in modes.cpp.

#include "wiring_private.h"
#include <avr/wdt.h>

#include <arduino/xdos_i2c_wire.h>
#include <drivers/pca9541.h>
#include <drivers/pcf85263a.h>
#include <xdos_eeprom.h>

#include "config.h"
#include "board.h"
#include "measurement.h"
#include "modes.h"
#include "output.h"
#include "usb_mode.h"

using namespace xdos;

static Mode mode = Mode::Start;
static Mode previous = Mode::Start;

// "#EEPROM read failed,<status>" on Serial1: why a board record is not used.
static void printRecordFailed(const __FlashStringHelper *what, RecordStatus s)
{
  Serial1.print(what);
  Serial1.print(',');
  switch (s)
  {
    case RecordStatus::Blank: Serial1.println(F("Blank")); break;     // erased EEPROM
    case RecordStatus::BadCrc: Serial1.println(F("BadCrc")); break;   // CRC does not match
    case RecordStatus::NotRead: Serial1.println(F("NotRead")); break; // no answer on I2C
    default: Serial1.println((uint8_t)s); break;
  }
}

void setup()
{
  //disable watchdog from previous run:
  uint8_t mcusr = MCUSR;
  MCUSR = 0;
  wdt_disable();

  // Open serial communications and wait for port to open:
  Serial.begin(115200);
  Serial1.begin(115200);
  // I2C at 100 kHz with the Wire timeout; frees a bus held low by a device
  bool i2cIdle = i2cBegin(100000);

  Serial1.println("#Cvak...");
  if (!i2cIdle) Serial1.println(F("#I2C bus stuck (SDA or SCL low)"));
  Serial1.print("#Reset bits: (JTAG,Watchdog,Low Voltage, Reset Pin, Power On): ");
  Serial1.println(mcusr,BIN);

  Serial1.print("#I2C: Own Bus:");
  Serial1.println(pca9541::isBusMine(PCA9541_ADDR),BIN);

  Serial1.print("#I2C Force Bus Owner:");
  Serial1.println(pca9541::forceTakeBus(PCA9541_ADDR),BIN);

  // ---- Pins and power rails ----
  pinMode(ACONNECT, INPUT);       // detection of the analog board
  pinMode(ENUM_FT260_USB, INPUT); // USB host on the FT260
  pinMode(RTS, INPUT);            // handshake of the FT260 UART
  pinMode(BTN_USER_A, INPUT);     // button on the front panel

  pinMode(DRESET, OUTPUT);   // peak detector
  pinMode(DSET, OUTPUT);
  pinMode(CONV, INPUT);

  pinMode(BUZZER, OUTPUT);
  pinMode(LED1, OUTPUT);
  pinMode(LED2, OUTPUT);
  pinMode(LED3, OUTPUT);

  pinMode(SPI_MUX_SEL, OUTPUT);    // SDcard/ADC
  digitalWrite(SPI_MUX_SEL, HIGH); // ADC

  pinMode(POWER3V3, OUTPUT);    // Analog power 3.3 V
  analogPowerAcquire();         // on until the end of the start-up
  pinMode(POWER5V, OUTPUT);     // Analog power 5 V
  digitalWrite(POWER5V, HIGH);  // on

  pinMode(SDpower, OUTPUT);  // SDcard interface
  pinMode(SDmode, OUTPUT);
  pinMode(SS, OUTPUT);
  pinMode(MOSI, INPUT);
  pinMode(MISO, INPUT);
  pinMode(SCK, OUTPUT);

  digitalWrite(SCK, LOW);

  // After a restart by the watchdog the card reader (MAX14502) may still be
  // on - it keeps the card off the SPI and only a power-off resets it - and
  // the card may be in the SD mode. Both back to the state after power-on.
  // The reader leaves its mode with its clock running. 0x18 is its power-on
  // default: bits 4, 3 are the switches between the card and the MCU (0 =
  // disconnected, the card would not answer), bits 2-0 = 0 reader off.
  digitalWrite(SDmode, HIGH);    // SD card reader oscillator on
  delay(10);
  if (i2cWriteReg(SD_READER_ADDR, 0x00, 0b00011000) != I2cResult::Ok) // reader off
    Serial1.println(F("#SD reader does not answer"));
  delay(10);
  digitalWrite(SDmode, LOW);     // SD card reader oscillator off
  sdPowerCycle();                // leaves the card on

  pinMode(EXT_I2C_EN, OUTPUT);   // Disable external I2C
  digitalWrite(EXT_I2C_EN, LOW);

  batteryDetect();  // and the charger set up for it

  mode = nextMode(Mode::Start, boardReadPins());
  previous = mode;
  if (mode != Mode::Measure) return;

  // ---- Entry action of the measurement ----
  digitalWrite(EXT_I2C_EN, HIGH); // Enable external I2C

  blinkLeds(true,false,false,80,5);
  digitalWrite(LED1, HIGH);
  playPowerOnTone();

  Serial1.println("#Hmmm...");

  digitalWrite(DSET, LOW);       // Disable ADC
  digitalWrite(DRESET, HIGH);

  pcf85263a::initStopwatch(RTC_ADDR);
  // Stop-watch mode? If not, the RTC is reset to it (INIT in $RTCCHK of
  // every file) - before any time is taken.
  rtcCheckMode();

  wdt_enable(WDTO_8S);  // watchdog for preventing I2C hanging

  readRTC();
  Serial1.print("#RTC_TIME,");
  Serial1.println(rtcSeconds());

  // Records of both boards: the RTC synchronization from the digital board,
  // the device from the analog one. Only that stays in RAM - the header of
  // every file reads the records again (printLogHeader()).
  BoardRecord digitalBoard, analogBoard;
  checkBoardRecord(digitalBoard, EEPROM_DIGITAL_CFG_ADDR, EEPROM_DIGITAL_SN_ADDR);
  checkBoardRecord(analogBoard, EEPROM_ANALOG_CFG_ADDR, EEPROM_ANALOG_SN_ADDR);
  if (!recordUsable(digitalBoard.status))
    printRecordFailed(F("#EEPROM read failed"), digitalBoard.status);
  if (!recordUsable(analogBoard.status))
    printRecordFailed(F("#EEPROM analog read failed"), analogBoard.status);
  rtcSetSync(recordRtcSync(digitalBoard));  // none without a usable record

  hwDetect(analogBoard);
  printHwCaps(Serial1);

  enableSD();
  {
    Out usb(TO_USB);
    printLogHeader(usb);
  }

  uint32_t startTime = rtcSeconds();  // without a synchronization
  rtcUnixNow(startTime);
  logStart(startTime);  // first file: header, $TIME, $RTCCHK
  checkBatteryAtStart();           // low: power-off after the first block
  if (chargerStart() & CHG_CHANGED) writeChg(0, false);  // charger state at the start

  disableSD();

  digitalWrite(EXT_I2C_EN, LOW); // Disable external I2C
  blinkLeds(false,false,true,80,5);
  digitalWrite(LED1, LOW);
  digitalWrite(LED2, LOW);
  digitalWrite(LED_ERROR, !sdCardPresent());  // red: no card, card failed or full

  analogPowerRelease(); // Analog power 3.3 V off (already off with an RP2040)

  wdt_disable();

  measurementTimersInit();
}

void loop()
{
  Mode next = mode;
  switch (mode)
  {
    case Mode::Measure:
      next = measurementRun();
      break;
    case Mode::UsbSdReader:
    case Mode::UsbI2c:
      next = usbServiceRun(mode);
      break;
    case Mode::PowerOff:
      powerOff();  // returns only if the power-off did not happen
      next = afterIgnoredPowerOff(previous, false);
      break;
    case Mode::DischargeOff:
      // Returns only if the power-off did not happen: the analog board put
      // back in (false) or external power.
      next = powerOffWithDischarge() ? afterIgnoredPowerOff(previous, true) : Mode::Halt;
      break;
    case Mode::Start:
      break;
    case Mode::Halt:
      wdt_enable(WDTO_2S);  // off when coming from the measurement
      while (true) {}       // waiting for the watchdog reset
  }
  previous = mode;
  mode = next;
}
