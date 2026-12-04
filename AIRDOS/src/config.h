// Build configuration, pins and I2C addresses of AIRDOS on BATDATUNIT01.
#pragma once

// Arduino.h first: pins_arduino.h declares SS, MOSI, MISO and SCK as
// constants, the macros below would break those declarations.
#include <Arduino.h>

// The device for $DOS and $ADC of the header when the analog board record
// cannot name it (the analog board defines the device), by the build env
// (platformio.ini: -DAIRDOS05); $DIG without a digital board record:
// DIGTYPE_FALLBACK. AIRDOS05 is also taken as a unit with the RP2040
// without a valid analog record (HW_CAPS_DEFAULT, HW_VARIANTY.md).
#ifdef AIRDOS05
#define TYPE "AIRDOS05A"
#define HW_CAPS_DEFAULT HW_RP2040
#else
#define TYPE "AIRDOS04C"
#endif
#define DIGTYPE_FALLBACK "NOTSET"

// The firmware version (FW_VERSION, FW_BUILD, FW_GIT_HASH) is passed by
// scripts/version.py from the file AIRDOS/version.

#define DEBUG

#define CHANNELS 4 // number of channels in the buffer for histogram
#define MAX_EVENTS 300 // number of events per integration time

#define MAX_MEASUREMENTS 11000ul // blocks per log file (~1.3 days at 10 s, ~4 MB at ~400 B per block)
#define MAXFILES 10000 // log files 0001 ... 9999 (in folders of a hundred, output.cpp)
#define SD_RETRY_BLOCKS 30 // a failed card: error tone and a new try every 30 blocks (5 min)
#define _5S 39063  // ticks of timer during 5 s

// Text for the SD card is collected in a buffer of this size and written to
// the log file in chunks: every File::write() has a fixed cost (library
// checks, position, cache lookup), small writes from Print would pay it for
// every number. See STATE.md, "Výstup".
#define SD_BUFFER_SIZE 64

// The SD card is powered again not sooner than this after a power-off
// (output.cpp enableSD(); SDSTRESS: 1 ms gave CMD8 errors).
#define SD_MIN_OFF_MS 100ul

// Hand-over of a block to the RP2040 (AIRDOS05, output.cpp): 'R' within
// RP_READY_TIMEOUT_MS after its power-on (it starts BTstack meanwhile, the
// block goes to the SD card), 'D' within RP_DONE_TIMEOUT_MS after the block
// (fw_rp advertises 500 ms). After a timeout the next RP_RETRY_BLOCKS
// blocks are not handed over (dead time). To be tuned on a unit (RP-01).
#define RP_READY_TIMEOUT_MS 5000ul
#define RP_DONE_TIMEOUT_MS 2000ul
#define RP_RETRY_BLOCKS 6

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
#define LED1        12   // PD4, green D3
#define LED2        13   // PD5, red D5
#define LED3        14   // PD6, orange D4
// The meaning of the LEDs (stage 24); the button countdown and the start
// light all three.
#define LED_CARD    LED1 // green: SD card work; the clicks (particles); USB mode: card reader
#define LED_ERROR   LED2 // red: an error (card, analog part); USB mode: I2C held by the PC
#define LED_USB     LED3 // orange: USB service mode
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
#define ENUM_FT260_USB 21 // PC5, #ENUM_FTDI_USB in the schematic: FT260 DIO7, LOW = enumerated by a USB host

#define RTC_ADDR 0x51
#define CHARGER_ADDR 0x6A
#define BQ34Z100 0x55
#define SD_READER_ADDR 0x71
#define PCA9541_ADDR 0x70
#define EEPROM_ANALOG_SN_ADDR 0x5B
#define EEPROM_DIGITAL_SN_ADDR 0x58
#define EEPROM_DIGITAL_CFG_ADDR 0x50
#define EEPROM_ANALOG_CFG_ADDR 0x53
#define SHT31_ADDR_PRIMARY 0x44
#define SHT31_ADDR_SECONDARY 0x45
#define MS5611_ADDR 0x77
// Running from the cell (no USB): power-off below this voltage of the
// gauge - the discharge limit of the cells, and not below the charger's
// limit for starting from the cell (VBAT_UVLOZ 2.4 V, 2.3-2.5 V; the cell
// recovers after the power-off), so a unit switched off here starts again.
// Checked with $BATT (every 30 min) and at the start of the measurement;
// below VBAT_WATCH_MV in every block (the voltage falls steeply there).
#define VBAT_LOW_MV 2500u
// The gauge (BQ34Z100) has its first measurement this long after the start
// of the unit (it updates the voltage every 1 s).
#define GAUGE_READY_MS 2000ul
#define VBAT_WATCH_MV 2800u
#define VBAT_PRESENT_THRESHOLD_MV 1500u

// Battery pack of BATDATUNIT01: 5 x LG INR18650MJ1 in parallel (3500 mAh,
// 3.635 V nominal, 4.2 V charge, 2.5 V cut-off each); gauge sense
// resistor R61 = 10 mOhm, NTC TH1 on TS (schematic, sheet liion).
// HWTEST writes this into the gauge (bq34z100::configureOneCell()); the
// measuring firmware does not use it.
#define GAUGE_DESIGN_CAPACITY_MAH 17500u  // 5 x 3500 mAh
#define GAUGE_CELL_NOMINAL_MV 3635u       // Design Energy = capacity x this
#define GAUGE_TERMINATE_MV 2500u          // 0 % SOC = the cut-off of the cells
#define GAUGE_SENSE_MOHM 10.0f            // R61    // 1.5 V jako hranice „baterie je přítomna“ - pod hranicí 2.2V což je limit vypnutí napájení chargeru
