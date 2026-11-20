#include "record.h"

#include <Wire.h>

#include "bms_env.h"
#include "githash.h"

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

void readEepromSNToString(uint8_t eeprom_addr, String& dataString)
{
  Wire.beginTransmission(eeprom_addr);                   // request SN from EEPROM
  Wire.write((int)0x08); // MSB
  Wire.write((int)0x00); // LSB
  Wire.endTransmission();
  Wire.requestFrom((uint8_t)eeprom_addr, (uint8_t)16);
  for (int8_t reg=0; reg<16; reg++)
  {
    uint8_t serialbyte = Wire.read(); // receive a byte
    if (serialbyte<0x10) dataString += "0";
    dataString += String(serialbyte,HEX);
  }
}

// ---- Log file header ----

String FWversion = XSTR(MAJOR) "." XSTR(MINOR) "." XSTR(GHRELEASE) "-" XSTR(GHBUILD) "-" XSTR(GHBUILDTYPE);
String logHeader = "";              // Device identification header ($DOS, $DIG, $ADC, $BATP); $TIME is appended fresh per file

// eeprom_record: digital board, eeprom_adc_record: analog board; a record
// that could not be read is zero-initialized.
void buildLogHeader(const DosimeterEeprom &eeprom_record, const DosimeterEeprom &eeprom_adc_record)
{
  // make logfile header
  logHeader = "$DOS," TYPE "," + FWversion + ",0," + githash + ","; // FW version and Git hash
  logHeader += "\r\n$DIG," DIGTYPE ",";
  readEepromSNToString(EEPROM_DIGITAL_SN_ADDR,logHeader); //DIGITAL SN to Output
  logHeader += ",";

  logHeader += String(((uint8_t*)&eeprom_record)[0],HEX); //first byte of eeprom - //DIGconf1 
  logHeader += String(((uint8_t*)&eeprom_record)[1],HEX); //second byte of eeprom - //DIGconf2 
  

  // Digital module name from EEPROM digital cfg (up to 10 chars, may not be null-terminated).
  // Empty if EEPROM read failed (eeprom_record is zero-initialized).
  logHeader += "\r\n$DIG_NAME,";
  for (uint8_t i = 0; i < sizeof(eeprom_record.device_identifier); i++)
  {
    char c = eeprom_record.device_identifier[i];
    if (c == '\0') break;
    logHeader += c;
  }

  logHeader += "\r\n$ADC," ADCTYPE ",";
  readEepromSNToString(EEPROM_ANALOG_SN_ADDR,logHeader); //ANALOG SN to Output
  logHeader += ",";

  
  logHeader += String(((uint8_t*)&eeprom_adc_record)[0],HEX); //first byte of eeprom - //ADCconf1 
  logHeader += String(((uint8_t*)&eeprom_adc_record)[1],HEX); //second byte of eeprom - //ADCconf2 

  // Analog module name from EEPROM analog cfg (up to 10 chars, may not be null-terminated).
  // Empty if EEPROM read failed (eeprom_adc_record is zero-initialized).
  logHeader += "\r\n$ADC_NAME,";
  for (uint8_t i = 0; i < sizeof(eeprom_adc_record.device_identifier); i++)
  {
    char c = eeprom_adc_record.device_identifier[i];
    if (c == '\0') break;
    logHeader += c;
  }

  // Calibration coefficients from analog board EEPROM
  logHeader += "\r\n$CALIB,";
  logHeader += String(eeprom_adc_record.calibration_constants[0], 6);
  logHeader += ",";
  logHeader += String(eeprom_adc_record.calibration_constants[1], 6);
  logHeader += ",";
  logHeader += String(eeprom_adc_record.calibration_constants[2], 6);
  logHeader += ",";
  logHeader += String(eeprom_adc_record.calibration_version);

  logHeader += "\r\n$BATP,";
  logHeader += batteryPresent ? "1" : "0";
  logHeader += ",";
  logHeader += String(detectedBatteryMv); //tohle se neaktualizuje a je to v halvičce..
}
