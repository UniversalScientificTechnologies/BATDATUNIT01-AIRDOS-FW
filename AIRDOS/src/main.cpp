// AIRDOS on BATDATUNIT01: start-up and the dispatcher of the modes.
// Every mode has a function that runs until the mode is left and returns
// the next one (ARCHITEKTURA.md, "Režimy a stavový automat"); the rules
// are in modes.cpp.

#include "wiring_private.h"
#include <avr/wdt.h>

#include <arduino/xdos_i2c_wire.h>

#include "config.h"
#include "bms_env.h"
#include "board.h"
#include "measurement.h"
#include "modes.h"
#include "output.h"
#include "power.h"
#include "record.h"
#include "rtc.h"
#include "usb_mode.h"

static Mode mode = Mode::Start;
static Mode previous = Mode::Start;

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
  bool i2cIdle = xdos::i2cBegin(100000);

  Serial1.println("#Cvak...");
  if (!i2cIdle) Serial1.println(F("#I2C bus stuck (SDA or SCL low)"));
  Serial1.print("#Reset bits: (JTAG,Watchdog,Low Voltage, Reset Pin, Power On): ");
  Serial1.println(mcusr,BIN);

  Serial1.print("#I2C: Own Bus:");
  Serial1.println(i2c_switch_isBusMine(),BIN);

  Serial1.print("#I2C Force Bus Owner:");
  Serial1.println(i2c_switch_forceTakeBus(),BIN);

  boardInit();

  batteryDetect();  // and the charger accordingly

  mode = nextMode(Mode::Start, boardReadPins());
  previous = mode;
}

// Entry action of the measurement (once): RTC, EEPROM records, header,
// first log file, timers.
static void measureEnter()
{
  digitalWrite(EXT_I2C_EN, HIGH); // Enable external I2C

  blinkLeds(true,false,false,80,5);
  digitalWrite(LED1, HIGH);
  playPowerOnTone();

  wdt_reset();

  Serial1.println("#Hmmm...");

  digitalWrite(DSET, LOW);       // Disable ADC
  digitalWrite(DRESET, HIGH);

  rtcInit();
  
  wdt_disable();

  wdt_enable(WDTO_8S);  // watchdog for preventing I2C hanging

  // Read current RTC time
  readRTC();
  Serial1.print("#RTC_TIME,");
  Serial1.println(rtcSeconds());

  // Sync time from the digital board record, names, serial numbers and
  // calibration for the header from both records.
  DosimeterEeprom eeprom_record = {};
  if (readEEPROMRecord(EEPROM_DIGITAL_CFG_ADDR, eeprom_record))
  {
    rtcSetSync(eeprom_record.rtc_history[0].reference_timestamp,
               eeprom_record.rtc_history[0].rtc_value_at_reference_timestamp);
  }
  else
  {
    Serial1.println("#EEPROM read failed");
    rtcSetSync(0, 0);
  }

  DosimeterEeprom eeprom_adc_record = {};
  if (!readEEPROMRecord(EEPROM_ANALOG_CFG_ADDR, eeprom_adc_record))
  {
    Serial1.println("#EEPROM analog read failed");
  }

  enableSD();
  initLogHeader(eeprom_record, eeprom_adc_record);

  {
    Out usb(TO_USB);
    printLogHeader(usb);  // print header
  }

  logStart(getCurrentUnixTime());

  // Check RTC registers and initialize to stopwatch mode if necessary.
  // The log file is chosen by now, so the check goes to the card too.
  CheckRTCconfig();

  disableSD();

  digitalWrite(EXT_I2C_EN, LOW); // Disable external I2C
  blinkLeds(false,false,true,80,5);
  digitalWrite(LED1, LOW);
  digitalWrite(LED2, LOW);

  digitalWrite(POWER3V3, LOW); // Analog power 3.3 V off

  wdt_disable();

  measurementTimersInit();
}

static Mode runMeasure()
{
  static bool entered = false;
  if (!entered)
  {
    entered = true;
    measureEnter();
  }
  return measurementRun();
}

static Mode runPowerOff(Mode from)
{
  powerOff();  // returns only if the power-off did not happen
  return afterIgnoredPowerOff(from, false);
}

static Mode runDischargeOff(Mode from)
{
  powerOffWithDischarge();  // returns only if the power-off did not happen
  return afterIgnoredPowerOff(from, true);
}

void loop()
{
  Mode next = mode;
  switch (mode)
  {
    case Mode::Measure:      next = runMeasure(); break;
    case Mode::UsbSdReader:
    case Mode::UsbI2c:       next = usbServiceRun(mode); break;
    case Mode::PowerOff:     next = runPowerOff(previous); break;
    case Mode::DischargeOff: next = runDischargeOff(previous); break;
    case Mode::Halt:         while (true) {}  // waiting for the watchdog reset
    case Mode::Start:        break;
  }
  previous = mode;
  mode = next;
}
