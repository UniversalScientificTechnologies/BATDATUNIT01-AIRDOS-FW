// Build configuration, pins and I2C addresses of AIRDOS on BATDATUNIT01.
#pragma once

// Arduino.h first: pins_arduino.h declares SS, MOSI, MISO and SCK as
// constants, the macros below would break those declarations.
#include <Arduino.h>

#define TYPE "AIRDOS04C"
#define DIGTYPE "BATDATUNIT01B"
#define ADCTYPE "USTSIPIN03A"

#define MAJOR 2   // Data format
#define MINOR 0   // Features

#define DEBUG

#define XSTR(s) STR(s)
#define STR(s) #s

#define CHANNELS 4 // number of channels in the buffer for histogram
#define MAX_EVENTS 300 // number of events per integration time

#define MAXFILESIZE MAX_MEASUREMENTS * BYTES_MEASUREMENT // in bytes, 4 MB per day, 28 MB per week, 122 MB per month
#define MAX_MEASUREMENTS 11000ul // in measurement cycles, 5 500 per day
#define BYTES_MEASUREMENT 400ul // number of bytes per one measurement
#define MAXFILES 200 // maximal number of files on the SD card
#define _5S 39063  // ticks of timer during 5 s

// Text for the SD card is collected in a buffer of this size and written to
// the log file in chunks: every File::write() has a fixed cost (library
// checks, position, cache lookup), small writes from Print would pay it for
// every number. See STATE.md, "Výstup".
#define SD_BUFFER_SIZE 64

/*
ISP
---
PD0     RX
PD1     TX
RESET#  through 50M capacitor to RST#


                     Mighty 1284p
                      +---\/---+
           (D 0) PB0 1|        |40 PA0 (AI 0 / D24)
           (D 1) PB1 2|        |39 PA1 (AI 1 / D25)
      INT2 (D 2) PB2 3|        |38 PA2 (AI 2 / D26)
       PWM (D 3) PB3 4|        |37 PA3 (AI 3 / D27)
    PWM/SS (D 4) PB4 5|        |36 PA4 (AI 4 / D28)
      MOSI (D 5) PB5 6|        |35 PA5 (AI 5 / D29)
  PWM/MISO (D 6) PB6 7|        |34 PA6 (AI 6 / D30)
   PWM/SCK (D 7) PB7 8|        |33 PA7 (AI 7 / D31)
                 RST 9|        |32 AREF
                VCC 10|        |31 GND
                GND 11|        |30 AVCC
              XTAL2 12|        |29 PC7 (D 23)
              XTAL1 13|        |28 PC6 (D 22)
      RX0 (D 8) PD0 14|        |27 PC5 (D 21) TDI
      TX0 (D 9) PD1 15|        |26 PC4 (D 20) TDO
RX1/INT0 (D 10) PD2 16|        |25 PC3 (D 19) TMS
TX1/INT1 (D 11) PD3 17|        |24 PC2 (D 18) TCK
     PWM (D 12) PD4 18|        |23 PC1 (D 17) SDA
     PWM (D 13) PD5 19|        |22 PC0 (D 16) SCL
     PWM (D 14) PD6 20|        |21 PD7 (D 15) PWM
                      +--------+
*/

#define CONV        0    // PB0, MOLEX B0, D Q, ADC CONV signal
#define DRESET      22   // PC6, MOLEX C0, D #Reset
#define DSET        23   // PC7, MOLEX C1, D #Set
#define SDpower     19   // PC3
#define SDmode      3    // PB3
#define SS          4    // PB4
#define MOSI        5    // PB5
#define MISO        6    // PB6
#define SCK         7    // PB7
#define LED1        12   // PD4
#define LED2        13   // PD5
#define LED3        14   // PD6
#define BUZZER      15   // PD7
#define POWER5V     26   // PA2
#define POWER3V3    2    // PB2
#define SPI_MUX_SEL 18   // PC2
#define EXT_I2C_EN  20   // PC4
#define ACONNECT    27   // PA3 = LOW = analogue frontend connected
#define CTS         28   // PA4
#define RTS         29   // PA5
#define BTN_USER_A  30   // PA6
//#define BTN_USER_B  31   // PA7
#define ENUM_FTDI_USB 21 // PC5 = LOW = USB connected

#define RTC_ADDR 0x51
#define CHARGER_ADDR 0x6A
#define BQ34Z100 0x55
#define SD_READER_ADDR 0x71
#define EEPROM_ANALOG_SN_ADDR 0x5B
#define EEPROM_DIGITAL_SN_ADDR 0x58
#define EEPROM_DIGITAL_CFG_ADDR 0x50
#define EEPROM_ANALOG_CFG_ADDR 0x53
#define SHT31_ADDR_PRIMARY 0x44
#define SHT31_ADDR_SECONDARY 0x45
#define MS5611_ADDR 0x77
#define VBAT_ADC_LSB_0P01_MV     199u      // 1.99 mV = 199 × 0.01 mV
#define VBAT_PRESENT_THRESHOLD_MV 1500u    // 1.5 V jako hranice „baterie je přítomna“ - pod hranicí 2.2V což je limit vypnutí napájení chargeru
