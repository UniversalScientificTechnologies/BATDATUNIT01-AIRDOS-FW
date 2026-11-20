#include "record.h"

#include <Wire.h>

#include "bms_env.h"
#include "output.h"

// ---- EEPROM records and serial numbers ----

// Read EEPROM structure from internal EEPROM
bool readEEPROMRecord(uint8_t eeprom_addr, DosimeterEeprom &record)
{
  Wire.beginTransmission(eeprom_addr);
  Wire.write((uint8_t)0x00); // MSB - start from address 0
  Wire.write((uint8_t)0x00); // LSB
  Wire.endTransmission();
  
  uint8_t* ptr = (uint8_t*)&record;
  uint8_t bytesRead = 0;
  
  // Read in chunks due to Wire buffer limitations
  while (bytesRead < sizeof(DosimeterEeprom))
  {
    uint8_t toRead = min(sizeof(DosimeterEeprom) - bytesRead, 16u);
    Wire.requestFrom(eeprom_addr, toRead);
    
    while (Wire.available() && bytesRead < sizeof(DosimeterEeprom))
    {
      ptr[bytesRead++] = Wire.read();
    }
    
    if (bytesRead < sizeof(DosimeterEeprom))
    {
      // Set address for next chunk
      Wire.beginTransmission(eeprom_addr);
      Wire.write((uint8_t)(bytesRead >> 8));   // MSB
      Wire.write((uint8_t)(bytesRead & 0xFF)); // LSB
      Wire.endTransmission();
    }
  }
  
  return (bytesRead == sizeof(DosimeterEeprom));
}

void readEepromSN(uint8_t eeprom_addr, uint8_t sn[16])
{
  Wire.beginTransmission(eeprom_addr);                   // request SN from EEPROM
  Wire.write((int)0x08); // MSB
  Wire.write((int)0x00); // LSB
  Wire.endTransmission();
  Wire.requestFrom((uint8_t)eeprom_addr, (uint8_t)16);
  for (int8_t reg=0; reg<16; reg++)
  {
    sn[reg] = Wire.read(); // receive a byte
  }
}

// ---- Log file header ----

// githash.h is written by the UST CI as `String githash = "<sha>,<type>";`
// - read here as a plain C string, the firmware uses no String.
#define String const char *
#include "githash.h"
#undef String

#define FW_VERSION XSTR(MAJOR) "." XSTR(MINOR) "." XSTR(GHRELEASE) "-" XSTR(GHBUILD) "-" XSTR(GHBUILDTYPE)

// What the header needs from one board: kept from start-up, the external
// I2C bus (analog board) is off during the measurement.
struct BoardInfo
{
  uint8_t sn[16];        // serial number from the SN EEPROM
  uint8_t config[2];     // first two bytes of the configuration record
  char name[24];         // device_identifier, may lack the terminating 0
};

static BoardInfo digitalBoard;
static BoardInfo analogBoard;
static float calibration_constants[3];
static uint32_t calibration_version;

static void keepBoardInfo(BoardInfo &b, uint8_t snAddr, const DosimeterEeprom &record)
{
  readEepromSN(snAddr, b.sn);
  b.config[0] = ((const uint8_t*)&record)[0];
  b.config[1] = ((const uint8_t*)&record)[1];
  memcpy(b.name, record.device_identifier, sizeof(b.name));
}

void initLogHeader(const DosimeterEeprom &eeprom_record, const DosimeterEeprom &eeprom_adc_record)
{
  keepBoardInfo(digitalBoard, EEPROM_DIGITAL_SN_ADDR, eeprom_record);
  keepBoardInfo(analogBoard, EEPROM_ANALOG_SN_ADDR, eeprom_adc_record);
  memcpy(calibration_constants, eeprom_adc_record.calibration_constants, sizeof(calibration_constants));
  calibration_version = eeprom_adc_record.calibration_version;
}

// "<serial>,<config>" of $DIG / $ADC: serial as 32 hex digits, the two
// configuration bytes as hex without a leading zero.
static void printBoardId(Print &o, const BoardInfo &b)
{
  for (uint8_t i = 0; i < sizeof(b.sn); i++)
  {
    if (b.sn[i] < 0x10) o.print('0');
    printHex(o, b.sn[i]);
  }
  o.print(',');
  printHex(o, b.config[0]); //first byte of eeprom - conf1
  printHex(o, b.config[1]); //second byte of eeprom - conf2
}

// Board name up to the first 0 (at most 24 characters); empty if the record
// could not be read (zero-initialized).
static void printBoardName(Print &o, const BoardInfo &b)
{
  for (uint8_t i = 0; i < sizeof(b.name); i++)
  {
    if (b.name[i] == '\0') break;
    o.print(b.name[i]);
  }
  o.println();
}

void printLogHeader(Print &o)
{
  o.print(F("$DOS," TYPE "," FW_VERSION ",0,"));  // FW version and Git hash
  o.print(githash);
  o.println(',');

  o.print(F("$DIG," DIGTYPE ","));
  printBoardId(o, digitalBoard);
  o.println();
  o.print(F("$DIG_NAME,"));
  printBoardName(o, digitalBoard);

  o.print(F("$ADC," ADCTYPE ","));
  printBoardId(o, analogBoard);
  o.println();
  o.print(F("$ADC_NAME,"));
  printBoardName(o, analogBoard);

  // Calibration coefficients from analog board EEPROM
  o.print(F("$CALIB,"));
  printFixed(o, calibration_constants[0], 6);
  o.print(',');
  printFixed(o, calibration_constants[1], 6);
  o.print(',');
  printFixed(o, calibration_constants[2], 6);
  o.print(',');
  o.println(calibration_version);

  o.print(F("$BATP,"));
  o.print(batteryPresent ? '1' : '0');
  o.print(',');
  o.println(detectedBatteryMv); // measured once at start-up
}
