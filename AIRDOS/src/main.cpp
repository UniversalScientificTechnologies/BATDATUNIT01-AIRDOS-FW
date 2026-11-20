// AIRDOS on BATDATUNIT01 - start-up. The measurement itself runs in
// measurementRun() (measurement.cpp), see STATE.md for the modules.

#include "wiring_private.h"
#include <avr/wdt.h>

#include <arduino/xdos_i2c_wire.h>

#include "config.h"
#include "bms_env.h"
#include "measurement.h"
#include "output.h"
#include "power.h"
#include "record.h"
#include "rtc.h"
#include "usb_mode.h"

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

  pinMode(ACONNECT, INPUT);      // detection of analog frontend
  pinMode(ENUM_FTDI_USB, INPUT); // detection of USB
  pinMode(RTS, INPUT);           // UART handshake

  pinMode(BTN_USER_A, INPUT);   // Button st the front panel

  pinMode(DRESET, OUTPUT);   // peak detetor
  pinMode(DSET, OUTPUT);
  pinMode(CONV, INPUT);

  pinMode(BUZZER, OUTPUT); // Set the buzzer pin as an output
  pinMode(LED1, OUTPUT);
  pinMode(LED2, OUTPUT);
  pinMode(LED3, OUTPUT);

  pinMode(SPI_MUX_SEL, OUTPUT);   // SDcard/ADC
  digitalWrite(SPI_MUX_SEL, HIGH); // ADC

  pinMode(EXT_I2C_EN, OUTPUT); 

  pinMode(POWER3V3, OUTPUT);    // Analog power 3.3 V
  digitalWrite(POWER3V3, HIGH); // on
  pinMode(POWER5V, OUTPUT);     // Analog power 5 V
  digitalWrite(POWER5V, HIGH);  // on

  pinMode(SDpower, OUTPUT);  // SDcard interface
  pinMode(SDmode, OUTPUT);
  pinMode(SS, OUTPUT);
  pinMode(MOSI, INPUT);
  pinMode(MISO, INPUT);
  pinMode(SCK, OUTPUT);

  digitalWrite(SDpower, HIGH);   // SD card power on
  digitalWrite(SS, HIGH);        // Disable SD card
  digitalWrite(SCK, LOW);        
  delay(100); 

  digitalWrite(SDmode, LOW);     // SD card reader oscilator off

  pinMode(EXT_I2C_EN, OUTPUT);    // Disable external I2C
  digitalWrite(EXT_I2C_EN, LOW);

  // Detect battery presence and configure charger accordingly
  configCharger(false);
  delay(100);
  batteryPresent = detectBatteryPresence(detectedBatteryMv);
  configCharger(batteryPresent);
  
  if (digitalRead(ACONNECT) || !digitalRead(BTN_USER_A) )  // Analog board disconnected, or button for usbServiceMode
  {
    usbServiceMode();    
    powerOffWithDischarge();        
    while(true); // Waiting for reset

  }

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
  Serial1.println(rtc_current_time_s);

  // Read sync_time and device name from internal EEPROM (digital cfg)
  DosimeterEeprom eeprom_record = {};
  if (readEEPROMRecord(EEPROM_DIGITAL_CFG_ADDR, eeprom_record))
  {
    eeprom_sync_time = eeprom_record.rtc_history[0].reference_timestamp;
    eeprom_sync_rtc_seconds = eeprom_record.rtc_history[0].rtc_value_at_reference_timestamp;
  }
  else
  {
    Serial1.println("#EEPROM read failed");
    eeprom_sync_time = 0;
    eeprom_sync_rtc_seconds = 0;
  }

  // Read device name from analog cfg EEPROM
  DosimeterEeprom eeprom_adc_record = {};
  if (readEEPROMRecord(EEPROM_ANALOG_CFG_ADDR, eeprom_adc_record))
  {

  }
  else
  {
    Serial1.println("#EEPROM analog read failed");
  }


  enableSD();
  initLogHeader(eeprom_record, eeprom_adc_record);

  {
    Out usb(TO_USB);
    printLogHeader(usb);  // print header
  }

  measurement_start_unix_time = getCurrentUnixTime();
  file_seq = 0;
  updateUsedFile();

  // Check RTC registers and initialize to stopwatch mode if necessary.
  // SD is already initialized here and `filename` set, so logging is possible.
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

void loop()
{
  measurementRun();
}
