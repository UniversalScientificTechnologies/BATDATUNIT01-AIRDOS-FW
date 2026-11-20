#include "bms_env.h"

#include <Wire.h>
#include <SHT31.h>
#include <MS5611.h>
#include <avr/wdt.h>

#include "measurement.h"
#include "output.h"
#include "rtc.h"

// ---- Charger and battery gauge ----

bool batteryPresent = true;
uint16_t detectedBatteryMv = 0;

uint8_t readChargerReg(uint8_t regaddr)
{
  Wire.beginTransmission(CHARGER_ADDR);
  Wire.write(regaddr);
  Wire.endTransmission(false);
  Wire.requestFrom((uint8_t)CHARGER_ADDR, (uint8_t)1);
  if (!Wire.available()) return 0;
  return (uint8_t)Wire.read();
}

uint16_t readChargerReg16(uint8_t regaddr)
{
  Wire.beginTransmission(CHARGER_ADDR);
  Wire.write(regaddr);
  Wire.endTransmission(false);

  Wire.requestFrom((uint8_t)CHARGER_ADDR, (uint8_t)2);
  if (Wire.available() < 2) return 0;

  uint16_t lsb = (uint16_t)Wire.read();  // první byte = LSB
  uint16_t msb = (uint16_t)Wire.read();  // druhý byte = MSB

  return (msb << 8) | lsb;               // složit správně
}

void writeChargerReg(uint8_t regaddr, uint8_t value)
{
  Wire.beginTransmission(CHARGER_ADDR);
  Wire.write(regaddr);
  Wire.write(value);
  Wire.endTransmission();
}

// Single charger configuration function: enable or disable charging
void configCharger(bool EnCharging)
{
  // Input current limit register (same in both modes)
  Wire.beginTransmission(CHARGER_ADDR);
  Wire.write((uint8_t)0x02); // Input current limit register
  Wire.write((uint8_t)(int(440/40))<<5); // 440 mA
  Wire.endTransmission();

  // Charge control block: different payload depending on desired state
  Wire.beginTransmission(CHARGER_ADDR);
  Wire.write((uint8_t)0x14); // Charge control block
  if (EnCharging)
  {
    Wire.write((uint8_t)0b00100110);
    Wire.write((uint8_t)0b00011001);
    Wire.write((uint8_t)0b10100000); // Enable charger
    Wire.write((uint8_t)0b01010110);
    Wire.write((uint8_t)0b00000000);
    Wire.write((uint8_t)0b00000001);
  }
  else
  {
    Wire.write((uint8_t)0b00100110);
    Wire.write((uint8_t)0b10011001);
    Wire.write((uint8_t)0b00000000); // Disable charger
    Wire.write((uint8_t)0b01010110);
    Wire.write((uint8_t)0b00000000);
    Wire.write((uint8_t)0b00000001);
  }
  Wire.endTransmission();
  // NTC configuration (same in both modes)
  Wire.beginTransmission(CHARGER_ADDR); // NTC
  Wire.write((uint8_t)0x1a);
  Wire.write((uint8_t)0b10111111);
  Wire.endTransmission();

  // ADC configuration (same in both modes)
  Wire.beginTransmission(CHARGER_ADDR); // ADC configuration
  Wire.write((uint8_t)0x26);
  Wire.write((uint8_t)0b10001100);
  Wire.endTransmission();
}

bool detectBatteryPresence(uint16_t &batteryMv)
{
  // Step 1: Disable charging (EN_CHG = 0)
  uint8_t reg16 = readChargerReg(0x16);
  reg16 &= ~(1u << 5);
  writeChargerReg(0x16, reg16);
  delay(50);

  // Step 2: vynutit vybíjecí proud IBAT (FORCE_IBATDIS = 1) 
  reg16 |= (1u << 6);                      // bit6 = FORCE_IBATDIS
  writeChargerReg(0x16, reg16);
  delay(200);                               // krátký vybíjecí „pulz“

  // Step 3: zrušit vybíjení IBAT (FORCE_IBATDIS = 0) 
  reg16 &= ~(1u << 6);
  writeChargerReg(0x16, reg16);
  delay(20);                               // mezera po pulzu

  // Step 4: povolit VBAT ADC a nastavit one-shot 
  // (jen pro jistotu zajistíme, že VBAT ADC není zakázaný v REG0x27)
  uint8_t reg27 = readChargerReg(0x27);    // ADC_FUNCTION_DISABLE_0
  reg27 &= ~(1u << 4);                     // bit4 = VBAT_ADC_DIS -> 0 = enable
  writeChargerReg(0x27, reg27);

  uint8_t reg26 = readChargerReg(0x26);    // ADC_CONTROL
  reg26 |= (1u << 7);                      // bit7 = ADC_EN
  reg26 |= (1u << 6);                      // bit6 = ADC_RATE = 1 (one-shot)
  reg26 &= ~(3u << 4);    // ADC_SAMPLE = 00
  reg26 |= (1u << 1);     // ADC_AVG_INIT = 1
  writeChargerReg(0x26, reg26);

  // dle datasheetu ~30 ms pro prevod ADC
  delay(50);

  //  Step 5: přečíst VBAT_ADC (REG0x30, bity 12:1) 
  uint16_t vbatRaw  = readChargerReg16(0x30);
  uint16_t vbatCode = (vbatRaw >> 1) & 0x0FFF;   // bity 12:1, bit0 je reserved

  uint32_t tmp = (uint32_t)vbatCode * VBAT_ADC_LSB_0P01_MV;
  batteryMv = (uint16_t)(tmp / 100u);               // mV

  // //  Debug výpis 
  // Serial1.print("#BATDEBUG raw=0x");
  // Serial1.print(vbatRaw, HEX);
  // Serial1.print(" bin=0b");
  // Serial1.print(vbatRaw, BIN);
  // Serial1.print(" code=");
  // Serial1.print(vbatCode);
  // Serial1.print(" mv=");
  // Serial1.print(batteryMv);

  bool present = (batteryMv >= VBAT_PRESENT_THRESHOLD_MV);

  return present;
}

uint8_t getChargerVBUSVoltage()
{
  Wire.beginTransmission(CHARGER_ADDR);      // ADC of VBUS
  Wire.write(0x2D); // MSB 0.264 V/bit
  Wire.endTransmission();
  Wire.requestFrom((uint8_t)CHARGER_ADDR, (uint8_t)1);
  uint8_t vbus = Wire.read() & 0x7F;
  return vbus;
}


int16_t readBat(int8_t regaddr)
{
  Wire.beginTransmission(BQ34Z100);
  Wire.write(regaddr);
  Wire.endTransmission();

  Wire.requestFrom(BQ34Z100,1);

  unsigned int low = Wire.read();

  Wire.beginTransmission(BQ34Z100);
  Wire.write(regaddr+1);
  Wire.endTransmission();

  Wire.requestFrom(BQ34Z100,1);

  unsigned int high = Wire.read();

  unsigned int high1 = high<<8;

  return (high1 + low);
}

// ---- Status messages $ENV and $BATT ----

// "<count>,<rtc seconds>.<hundredths>," - beginning of $ENV and $BATT,
// from the last readRTC().
static void printCountAndTime(Print &o)
{
  o.print(count);
  o.print(',');
  o.print(rtc_current_time_s);
  o.print('.');
  o.print(rtc_current_time_s100);
  o.print(',');
}

// Enviromental sensors out
void EnvOut()
{
  wdt_enable(WDTO_2S);  // watchdog for preventing I2C hanging

  enableSD();

  digitalWrite(POWER3V3, HIGH); // Analog power 3.3 V on 
  digitalWrite(EXT_I2C_EN, HIGH);// Enable external I2C

  readRTC();

  SHT31 sht(SHT31_ADDR_PRIMARY);
  sht.begin();
  sht.read();         //  default = true/fast       slow = false
  float t1 = sht.getTemperature();
  float h1 = sht.getHumidity();

  SHT31 sht2(SHT31_ADDR_SECONDARY);
  sht2.begin();
  sht2.read();         //  default = true/fast       slow = false
  float t2 = sht2.getTemperature();
  float h2 = sht2.getHumidity();

  MS5611 ms5611(MS5611_ADDR);
  ms5611.begin();
  ms5611.read();           //  note no error checking => "optimistic".
  float t3 = ms5611.getTemperature();
  float p3 = ms5611.getPressure();
  
  digitalWrite(EXT_I2C_EN, LOW);  // Disable external I2C
  digitalWrite(POWER3V3, LOW);  // Analog power 3.3 V off

  wdt_disable();

  // Written only after all sensors are read - the log file is not open
  // while the watchdog guards the I2C bus.
  sdOpen();
  Out o(TO_SD | TO_DEBUG);
  o.print(F("$ENV,"));
  printCountAndTime(o);
  printFixed(o, t1, 1);
  o.print(',');
  printFixed(o, h1, 1);
  o.print(',');
  printFixed(o, t2, 1);
  o.print(',');
  printFixed(o, h2, 1);
  o.print(',');
  printFixed(o, t3, 2);
  o.print(',');
  printFixed(o, p3, 2);
  o.println();
  sdClose();
  disableSD();

}

// Battery status out
void BattOut()
{
  enableSD();

  readRTC();

  int16_t voltage = readBat(0x8);      // mV - U
  int16_t current = readBat(0xa);      // mA - I
  int16_t remaining = readBat(0x4);    // mAh - remaining capacity
  int16_t full = readBat(0x6);         // mAh - full charge
  double temperature = readBat(0xc) * 0.1 - 273.15;   // temperature

  sdOpen();
  Out o(TO_SD | TO_DEBUG);
  o.print(F("$BATT,"));
  printCountAndTime(o);
  o.print(voltage);
  o.print(',');
  o.print(current);
  o.print(',');
  o.print(remaining);
  o.print(',');
  o.print(full);
  o.print(',');
  printFixed(o, temperature, 2);
  o.println();
  sdClose();
  disableSD();
}
