#include "bms_env.h"

#include <avr/wdt.h>

#include <drivers/bq25628.h>
#include <drivers/bq34z100.h>
#include <drivers/ms5611.h>
#include <drivers/sht31.h>

#include "measurement.h"
#include "output.h"
#include "rtc.h"

using namespace xdos;

// ---- Charger and battery gauge ----

static bool batteryPresent = true;
static uint16_t detectedBatteryMv = 0;

// Charger register, 0 on an error.
uint8_t readChargerReg(uint8_t regaddr)
{
  uint8_t value;
  if (bq25628::readReg(regaddr, value, CHARGER_ADDR) != I2cResult::Ok) return 0;
  return value;
}

// 16-bit charger register (little endian), 0 on an error.
uint16_t readChargerReg16(uint8_t regaddr)
{
  uint16_t value;
  if (bq25628::readReg16(regaddr, value, CHARGER_ADDR) != I2cResult::Ok) return 0;
  return value;
}

void writeChargerReg(uint8_t regaddr, uint8_t value)
{
  bq25628::writeReg(regaddr, value, CHARGER_ADDR);
}

// Single charger configuration function: enable or disable charging
void configCharger(bool EnCharging)
{
  // 0x60 into register 0x02 (same in both modes). Written as "input current
  // limit 440 mA" ((440/40) << 5, the low byte only), but 0x02 is the charge
  // current ICHG [10:5] of the BQ25628E - see ROADMAP, kept as it was.
  writeChargerReg(bq25628::kRegChargeCurrent, (uint8_t)((440 / 40) << 5));

  // Charge control block 0x14 - 0x19: different payload depending on desired state
  static const uint8_t enabled[] = {
    0b00100110, 0b00011001,
    0b10100000,  // Enable charger
    0b01010110, 0b00000000, 0b00000001,
  };
  static const uint8_t disabled[] = {
    0b00100110, 0b10011001,
    0b00000000,  // Disable charger
    0b01010110, 0b00000000, 0b00000001,
  };
  bq25628::writeRegs(bq25628::kRegChargeCtrl, EnCharging ? enabled : disabled,
                     sizeof(enabled), CHARGER_ADDR);

  writeChargerReg(bq25628::kRegNtcCtrl0, 0b10111111);  // NTC configuration (same in both modes)
  writeChargerReg(bq25628::kRegAdcCtrl, 0b10001100);   // ADC configuration (same in both modes)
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
  uint16_t vbatRaw  = readChargerReg16(bq25628::kRegVbatAdc);
  batteryMv = bq25628::vbatMv(vbatRaw);   // bits 12:1, 1.99 mV

  // //  Debug výpis 
  // Serial1.print("#BATDEBUG raw=0x");
  // Serial1.print(vbatRaw, HEX);
  // Serial1.print(" bin=0b");
  // Serial1.print(vbatRaw, BIN);
  // Serial1.print(" mv=");
  // Serial1.print(batteryMv);

  bool present = (batteryMv >= VBAT_PRESENT_THRESHOLD_MV);

  return present;
}

// Upper byte of the VBUS ADC (bits 6:0, ~0.25 V/bit). A failed read gives
// 0x7F as before (Wire read 0xFF): counts as VBUS present, no power-off.
uint8_t getChargerVBUSVoltage()
{
  uint8_t value;
  if (bq25628::readReg(bq25628::kRegVbusAdc + 1, value, CHARGER_ADDR) != I2cResult::Ok)
    value = 0xFF;
  return value & 0x7F;
}

// Standard command of the gauge (bq34z100::kCmd...), -1 on an error.
int16_t readBat(int8_t regaddr)
{
  int16_t value;
  if (bq34z100::readWord((uint8_t)regaddr, value, BQ34Z100) != I2cResult::Ok) return -1;
  return value;
}

void batteryDetect()
{
  configCharger(false);
  delay(100);
  batteryPresent = detectBatteryPresence(detectedBatteryMv);
  configCharger(batteryPresent);
}

bool batteryIsPresent()
{
  return batteryPresent;
}

uint16_t batteryDetectedMv()
{
  return detectedBatteryMv;
}

// ---- Status messages $ENV and $BATT ----

// "<count>,<rtc seconds>.<hundredths>," - beginning of $ENV and $BATT,
// from the last readRTC().
static void printCountAndTime(Print &o)
{
  o.print(blockCount());
  o.print(',');
  o.print(rtcSeconds());
  o.print('.');
  o.print(rtcHundredths());
  o.print(',');
}

// Soft reset and one low repeatability measurement. A sensor that does not
// answer (or fails the CRC) gives -45.0 degC and 0.0 % as the former
// library did (raw values 0) - NaN comes with format v2.1 (ROADMAP).
static void readSht31(uint8_t addr, float &temperature, float &humidity)
{
  uint16_t rawT = 0, rawH = 0;
  sht31::softReset(addr);
  sht31::measure(addr, sht31::Repeatability::Low, rawT, rawH);
  temperature = sht31::temperatureC(rawT);
  humidity = sht31::humidityPercent(rawH);
}

// Reset, PROM and both conversions at OSR 256. A sensor that does not answer
// gives -9.99 for both as the former library did; the PROM CRC is not
// enforced yet (not verified on hardware).
static void readMs5611(float &temperature, float &pressure)
{
  temperature = pressure = -9.99f;
  if (!i2cProbe(MS5611_ADDR)) return;

  ms5611::Prom prom;
  uint32_t d1, d2;
  ms5611::reset(MS5611_ADDR);
  if (ms5611::readProm(prom, MS5611_ADDR) != I2cResult::Ok) return;
  if (ms5611::convertD1(ms5611::Osr::Osr256, d1, MS5611_ADDR) != I2cResult::Ok) return;
  if (ms5611::convertD2(ms5611::Osr::Osr256, d2, MS5611_ADDR) != I2cResult::Ok) return;
  ms5611::compute(prom, d1, d2, temperature, pressure);
}

// Enviromental sensors out
void EnvOut()
{
  wdt_enable(WDTO_2S);  // watchdog for preventing I2C hanging

  enableSD();

  digitalWrite(POWER3V3, HIGH); // Analog power 3.3 V on 
  digitalWrite(EXT_I2C_EN, HIGH);// Enable external I2C

  readRTC();

  float t1, h1, t2, h2, t3, p3;
  readSht31(SHT31_ADDR_PRIMARY, t1, h1);
  readSht31(SHT31_ADDR_SECONDARY, t2, h2);
  readMs5611(t3, p3);
  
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
