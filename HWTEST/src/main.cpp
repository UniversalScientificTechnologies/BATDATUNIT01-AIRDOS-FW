// Hardware test of the chip drivers on BATDATUNIT01 (with the analog board
// for the external I2C: SHT31, MS5611, analog EEPROM).
//
// Every 2 s: I2C scan, then every chip through its driver, one line each:
//   #<chip>,<result>,<values...>
// <result> is the I2cResult of the driver (OK, NACK_ADDR, TIMEOUT, ...).
// Only reads, except taking the I2C bus switch (PCA9541) and the sensor
// measurements. The charger ADC is not switched on - its readings are 0
// unless the measuring firmware ran before or the command c / d.
//
// Commands on Serial1 (one character, TESTY_HW.md) run the same driver
// operations as the AIRDOS firmware, with the same values:
//   c  charger set-up with charging (bq25628::setup(true)), registers back
//   d  charger set-up without charging (setup(false)), registers back
//   v  VBAT as the battery detection measures it, VBUS (charging stays off)
//   n  toggle: the charging line every 2 s instead of the full report
//   t  RTC set-up of the stop-watch mode (initStopwatch()), mode check
//   s  ship mode - the unit switches off (on battery)
//   ?  help

#include <Arduino.h>

#include <arduino/xdos_i2c_wire.h>
#include <drivers/at24cs.h>
#include <drivers/bq25628.h>
#include <drivers/bq34z100.h>
#include <drivers/ms5611.h>
#include <drivers/pca9541.h>
#include <drivers/pcf85263a.h>
#include <drivers/sht31.h>

#include "config.h"

using namespace xdos;

static const __FlashStringHelper *resultName(I2cResult r)
{
  switch (r)
  {
    case I2cResult::Ok: return F("OK");
    case I2cResult::TooLong: return F("TOO_LONG");
    case I2cResult::NackAddr: return F("NACK_ADDR");
    case I2cResult::NackData: return F("NACK_DATA");
    case I2cResult::Bus: return F("BUS");
    case I2cResult::Timeout: return F("TIMEOUT");
    case I2cResult::Short: return F("SHORT");
    case I2cResult::Crc: return F("CRC");
  }
  return F("?");
}

static void begin(const __FlashStringHelper *chip, I2cResult r)
{
  Serial1.print('#');
  Serial1.print(chip);
  Serial1.print(',');
  Serial1.print(resultName(r));
}

static void field(int32_t v)
{
  Serial1.print(',');
  Serial1.print(v);
}

static void fieldF(float v, uint8_t digits)
{
  Serial1.print(',');
  Serial1.print(v, digits);
}

static void scan()
{
  Serial1.print(F("#SCAN"));
  for (uint8_t a = 0x08; a < 0x78; a++)
  {
    if (!i2cProbe(a)) continue;
    Serial1.print(F(",0x"));
    Serial1.print(a, HEX);
  }
  Serial1.println();
}

static void hex8(const __FlashStringHelper *name, uint8_t v)
{
  Serial1.print(',');
  Serial1.print(name);
  Serial1.print(F("=0x"));
  if (v < 0x10) Serial1.print('0');
  Serial1.print(v, HEX);
}

static void testRtc()
{
  uint32_t s = 0;
  uint8_t h = 0, fn = 0;
  I2cResult r = pcf85263a::readStopwatch(s, h, RTC_ADDR);
  pcf85263a::readReg(pcf85263a::kRegFunction, fn, RTC_ADDR);
  begin(F("RTC"), r);
  field(s);
  field(h);
  Serial1.print(F(",function=0x"));
  Serial1.println(fn, HEX);
}

static void testCharger()
{
  uint8_t part = 0, ctrl0 = 0;
  uint16_t vbat = 0, vbus = 0;
  I2cResult r = bq25628::readReg(bq25628::kRegPartInfo, part, CHARGER_ADDR);
  bq25628::readReg(bq25628::kRegCtrl0, ctrl0, CHARGER_ADDR);
  bq25628::readReg16(bq25628::kRegVbatAdc, vbat, CHARGER_ADDR);
  bq25628::readReg16(bq25628::kRegVbusAdc, vbus, CHARGER_ADDR);
  begin(F("CHARGER"), r);
  Serial1.print(F(",part=0x"));
  Serial1.print(part, HEX);
  Serial1.print(F(",ctrl0=0x"));
  Serial1.print(ctrl0, HEX);
  Serial1.print(F(",vbat_mv="));
  Serial1.print(bq25628::vbatMv(vbat));
  Serial1.print(F(",vbus_adc=0x"));
  Serial1.println(vbus, HEX);
}

static void testGauge()
{
  int16_t u = 0, i = 0, rem = 0, full = 0, t = 0;
  I2cResult r = bq34z100::readWord(bq34z100::kCmdVoltage, u, BQ34Z100);
  bq34z100::readWord(bq34z100::kCmdAverageCurrent, i, BQ34Z100);
  bq34z100::readWord(bq34z100::kCmdRemainingCapacity, rem, BQ34Z100);
  bq34z100::readWord(bq34z100::kCmdFullChargeCapacity, full, BQ34Z100);
  bq34z100::readWord(bq34z100::kCmdTemperature, t, BQ34Z100);
  begin(F("GAUGE"), r);
  field(u);
  field(i);
  field(rem);
  field(full);
  fieldF(t * 0.1 - 273.15, 2);
  Serial1.println();
}

static void testEeprom(const __FlashStringHelper *name, uint8_t addr, uint8_t snAddr)
{
  uint8_t head[2 + 2 + 4 + 2 + 24];  // format_version .. device_identifier
  uint8_t sn[at24cs::kSerialLength];
  I2cResult r = at24cs::read(addr, 0, head, sizeof(head));
  I2cResult rs = at24cs::readSerial(snAddr, sn);
  begin(name, r);
  Serial1.print(F(",version="));
  Serial1.print(head[0] | (head[1] << 8));
  Serial1.print(F(",name="));
  for (uint8_t k = 10; k < sizeof(head) && head[k] >= 0x20 && head[k] < 0x7F; k++)
    Serial1.print((char)head[k]);
  Serial1.print(F(",sn="));
  Serial1.print(resultName(rs));
  Serial1.print(',');
  for (uint8_t k = 0; k < sizeof(sn); k++)
  {
    if (sn[k] < 0x10) Serial1.print('0');
    Serial1.print(sn[k], HEX);
  }
  Serial1.println();
}

static void testSht31(const __FlashStringHelper *name, uint8_t addr)
{
  uint16_t rt = 0, rh = 0;
  sht31::softReset(addr);
  I2cResult r = sht31::measure(addr, sht31::Repeatability::High, rt, rh);
  begin(name, r);
  fieldF(sht31::temperatureC(rt), 2);
  fieldF(sht31::humidityPercent(rh), 2);
  Serial1.println();
}

static void testMs5611()
{
  ms5611::Prom prom = {};
  uint32_t d1 = 0, d2 = 0;
  ms5611::reset(MS5611_ADDR);
  I2cResult r = ms5611::readProm(prom, MS5611_ADDR);
  if (r == I2cResult::Ok) r = ms5611::convertD1(ms5611::Osr::Osr4096, d1, MS5611_ADDR);
  if (r == I2cResult::Ok) r = ms5611::convertD2(ms5611::Osr::Osr4096, d2, MS5611_ADDR);
  float t = 0, p = 0;
  ms5611::compute(prom, d1, d2, t, p);
  begin(F("MS5611"), r);
  Serial1.print(F(",prom_crc="));
  Serial1.print(ms5611::promCrcOk(prom) ? F("OK") : F("BAD"));
  field(d1);
  field(d2);
  fieldF(t, 2);
  fieldF(p, 2);
  Serial1.println();
}

static void testSwitch()
{
  uint8_t c = 0;
  I2cResult r = pca9541::readControl(c, PCA9541_ADDR);
  begin(F("PCA9541"), r);
  Serial1.print(F(",control=0x"));
  Serial1.print(c, HEX);
  Serial1.print(F(",mine="));
  Serial1.println(pca9541::isBusMine(PCA9541_ADDR));
}

// ---- Commands ----

// Registers written by bq25628::setup(), read back.
static void chargerRegisters()
{
  uint16_t ichg = 0, vreg = 0, iindpm = 0, vindpm = 0;
  I2cResult r = bq25628::readReg16(bq25628::kRegChargeCurrent, ichg, CHARGER_ADDR);
  bq25628::readReg16(bq25628::kRegChargeVoltage, vreg, CHARGER_ADDR);
  bq25628::readReg16(bq25628::kRegInputCurrent, iindpm, CHARGER_ADDR);
  bq25628::readReg16(bq25628::kRegInputVoltage, vindpm, CHARGER_ADDR);
  begin(F("CHG_REGS"), r);
  Serial1.print(F(",ichg_ma="));
  Serial1.print(bq25628::ichgMa(ichg));
  Serial1.print(F(",0x02=0x"));
  Serial1.print(ichg, HEX);
  Serial1.print(F(",0x04=0x"));
  Serial1.print(vreg, HEX);
  Serial1.print(F(",0x06=0x"));
  Serial1.print(iindpm, HEX);
  Serial1.print(F(",0x08=0x"));
  Serial1.print(vindpm, HEX);
  // 0x14 .. 0x1A as setup() writes them, and the ADC control
  for (uint8_t reg = bq25628::kRegChargeCtrl; reg <= bq25628::kRegNtcCtrl0; reg++)
  {
    uint8_t v = 0;
    bq25628::readReg(reg, v, CHARGER_ADDR);
    Serial1.print(F(",0x"));
    Serial1.print(reg, HEX);
    Serial1.print(F("=0x"));
    if (v < 0x10) Serial1.print('0');
    Serial1.print(v, HEX);
  }
  uint8_t adc = 0;
  bq25628::readReg(bq25628::kRegAdcCtrl, adc, CHARGER_ADDR);
  hex8(F("0x26"), adc);
  Serial1.println();
}

static void chargerSetup(bool enableCharging)
{
  begin(enableCharging ? F("CMD_SETUP_CHARGING") : F("CMD_SETUP_NO_CHARGING"),
        bq25628::setup(enableCharging, CHARGER_ADDR));
  Serial1.println();
  chargerRegisters();
}

static void measureVbat()
{
  uint16_t mv = 0;
  I2cResult r = bq25628::measureVbatMv(mv, CHARGER_ADDR);
  uint8_t vbus = bq25628::vbusAdcHigh(CHARGER_ADDR);
  begin(F("CMD_VBAT"), r);
  Serial1.print(F(",vbat_mv="));
  Serial1.print(mv);
  Serial1.print(F(",battery="));
  Serial1.print(mv >= VBAT_PRESENT_THRESHOLD_MV ? 1 : 0);
  Serial1.print(F(",vbus_adc_high="));
  Serial1.print(vbus);
  Serial1.print(F(",external_power="));
  Serial1.println(vbus < 17 ? 0 : 1);  // the threshold of the firmware (~4.3 V)
  Serial1.println(F("#charging off, ADC one shot: c or d to set up again"));
}

// One line about charging: the charger state and current, the gauge.
static void charging()
{
  uint8_t st0 = 0, st1 = 0, fault = 0;
  uint16_t ibat = 0, vbat = 0;
  I2cResult r = bq25628::readReg(bq25628::kRegChargerStatus1, st1, CHARGER_ADDR);
  bq25628::readReg(bq25628::kRegChargerStatus0, st0, CHARGER_ADDR);
  bq25628::readReg(bq25628::kRegFaultStatus0, fault, CHARGER_ADDR);
  bq25628::readReg16(bq25628::kRegIbatAdc, ibat, CHARGER_ADDR);
  bq25628::readReg16(bq25628::kRegVbatAdc, vbat, CHARGER_ADDR);
  begin(F("CHARGING"), r);
  Serial1.print(F(",chg_stat="));
  Serial1.print(bq25628::chargeStatus(st1));
  Serial1.print(F(",vbus_stat="));
  Serial1.print(st1 & 0x07);
  hex8(F("status0"), st0);
  hex8(F("fault"), fault);
  Serial1.print(F(",ibat_ma="));
  int16_t ma = bq25628::ibatMa(ibat);
  if (ma == bq25628::kIbatAborted) Serial1.print(F("aborted"));
  else Serial1.print(ma);
  Serial1.print(F(",vbat_mv="));
  Serial1.print(bq25628::vbatMv(vbat));

  int16_t u = 0, i = 0, rem = 0, full = 0, soc = 0;
  I2cResult g = bq34z100::readWord(bq34z100::kCmdVoltage, u, BQ34Z100);
  bq34z100::readWord(bq34z100::kCmdAverageCurrent, i, BQ34Z100);
  bq34z100::readWord(bq34z100::kCmdRemainingCapacity, rem, BQ34Z100);
  bq34z100::readWord(bq34z100::kCmdFullChargeCapacity, full, BQ34Z100);
  bq34z100::readWord(bq34z100::kCmdStateOfCharge, soc, BQ34Z100);
  Serial1.print(F(",gauge="));
  Serial1.print(resultName(g));
  field(u);
  field(i);
  field(rem);
  field(full);
  field(soc);
  Serial1.println();
}

static void rtcSetup()
{
  begin(F("CMD_RTC_INIT"), pcf85263a::initStopwatch(RTC_ADDR));
  uint8_t reg07 = 0, reg28 = 0;
  pcf85263a::readModeRegisters(reg07, reg28, RTC_ADDR);
  hex8(F("reg07"), reg07);
  hex8(F("reg28"), reg28);
  Serial1.print(F(",mode="));
  Serial1.println(pcf85263a::modeOk(reg07, reg28) ? F("OK") : F("BAD"));
}

static void shipMode()
{
  Serial1.println(F("#CMD_SHIP_MODE,switching off"));
  Serial1.flush();
  begin(F("CMD_SHIP_MODE"), bq25628::enterShipMode(CHARGER_ADDR));
  // only seen when the unit keeps running (external power)
  Serial1.println(F(",still running"));
}

static void help()
{
  Serial1.println(F("#HELP,c charger setup with charging,d without charging,"
                    "v VBAT and VBUS,n charging line on/off,t RTC init,"
                    "s ship mode (off),? help"));
}

static bool chargingOnly = false;

static void command(char c)
{
  switch (c)
  {
    case 'c': chargerSetup(true); break;
    case 'd': chargerSetup(false); break;
    case 'v': measureVbat(); break;
    case 'n':
      chargingOnly = !chargingOnly;
      Serial1.print(F("#CMD_CHARGING_LINE,"));
      Serial1.println(chargingOnly ? F("on") : F("off"));
      break;
    case 't': rtcSetup(); break;
    case 's': shipMode(); break;
    case '?': help(); break;
    default: break;  // line ends, unknown characters
  }
}

static void report()
{
  if (chargingOnly)
  {
    charging();
    return;
  }
  scan();
  testSwitch();
  testRtc();
  testCharger();
  testGauge();
  testEeprom(F("EEPROM_DIG"), EEPROM_DIGITAL_CFG_ADDR, EEPROM_DIGITAL_SN_ADDR);
  testEeprom(F("EEPROM_ADC"), EEPROM_ANALOG_CFG_ADDR, EEPROM_ANALOG_SN_ADDR);
  testSht31(F("SHT31_A"), SHT31_ADDR_PRIMARY);
  testSht31(F("SHT31_B"), SHT31_ADDR_SECONDARY);
  testMs5611();
  Serial1.println();
}

void setup()
{
  Serial1.begin(115200);
  Serial1.println(F("#HWTEST,xDOS-lib drivers"));

  pinMode(POWER3V3, OUTPUT);
  digitalWrite(POWER3V3, HIGH);   // analog board 3.3 V
  pinMode(POWER5V, OUTPUT);
  digitalWrite(POWER5V, HIGH);    // analog board 5 V
  pinMode(EXT_I2C_EN, OUTPUT);
  digitalWrite(EXT_I2C_EN, HIGH); // external I2C (analog board)
  pinMode(LED1, OUTPUT);

  bool idle = i2cBegin(100000);
  Serial1.print(F("#I2C_BEGIN,"));
  Serial1.println(idle ? F("idle") : F("stuck"));
  Serial1.print(F("#PCA9541_TAKE,"));
  Serial1.println(pca9541::forceTakeBus(PCA9541_ADDR));
  help();
}

void loop()
{
  static uint32_t last = 0;
  static bool first = true;

  while (Serial1.available()) command((char)Serial1.read());

  if (first || millis() - last >= 2000)
  {
    first = false;
    last = millis();
    digitalWrite(LED1, HIGH);
    report();
    digitalWrite(LED1, LOW);
  }
}
