# Firmware AIRDOS na BATDATUNIT01 — stav

Skutečný stav firmwaru v `AIRDOS/`. Plán v [ROADMAP.md](ROADMAP.md),
fakta a konvence v [CLAUDE.md](CLAUDE.md). Změny se sem promítají na místo.

## Zařízení

- **AIRDOS04:** podporovaný; kód se hlásí jako `AIRDOS04C` /
  `BATDATUNIT01B` / `USTSIPIN03A` (napevno v `main.cpp`).
- **AIRDOS05:** nepodporovaný. Většina změn z `AIRDOS05/fw/AIRDOS05`
  (watchdog, `MCUSR`, `rtc_history`, `EXT_I2C_EN` a PCA9541 v USB režimu)
  už v kódu je; chybí napájení a handshake RP2040 a odeslání bloku.
- Varianty hardwaru se nerozlišují; dohodnutý návrh v [HW_VARIANTY.md](HW_VARIANTY.md)
  (stage 10).

## Výstup

Formát **2.0**, popis v [AIRDOS/OUTPUT_FORMAT.md](AIRDOS/OUTPUT_FORMAT.md):
bloky po 10 s (`$START`/`$E`/`$STOP`), `$ENV` po 5 min, `$BATT` po 30 min,
hlavička `$DOS`, `$DIG`/`$DIG_NAME`, `$ADC`/`$ADC_NAME`, `$CALIB`, `$BATP`,
`$TIME`, `$FSEQ`. Text jde přes `Print` (třída `Out` v `output.h`), řádky se
nesestavují v paměti. Zápis na SD: `sdOpen()` (`SD.begin()` a otevření
souboru pro každou skupinu řádků), výpis přes buffer `SD_BUFFER_SIZE` (64 B,
`config.h`; každé `File::write()` má pevnou režii, bez bufferu by ji platilo
každé číslo), `sdClose()` zapíše zbytek a zavře soubor. Karta, která
jednou selže (`SD.begin()` nebo otevření), se do restartu nepoužívá
(`sdCardPresent()`). Bez karty jde blok měření na FT260 (`Serial`, po
bajtech s handshake RTS) a na `Serial1` — tam jen jednou (s `DEBUG` už jako
ladicí kopie). Soubory `<n>.TXT`: sezení začne nejnižším volným číslem
(mezera po smazaném souboru se použije), po `MAX_MEASUREMENTS` blocích
pokračuje dalším číslem s vlastní hlavičkou a `$FSEQ` +1; stav souborů drží
jen `output.cpp` (`logStart()`, `logNextFile()`). Data hlavičky (sériová čísla, první bajty záznamů,
jména, kalibrace) se při startu uloží do RAM (`record.cpp`), analogová
EEPROM je za měření nedostupná.

## Záznam EEPROM

Oba záznamy (digitální 0x50, analogový 0x53) se při startu čtou celé do RAM
(`record.cpp`, ovladač AT24CS64) bez kontroly verze a CRC. Layout
z `xDOS-versions` `9593cf5` (verze 3, 150 B); čtená pole (první bajty,
`device_identifier`, `rtc_history`, kalibrace) mají ve všech verzích stejné
offsety. Čas synchronizace RTC z `rtc_history[0]`.

## Kód

Moduly v `AIRDOS/src` (`.h` + `.cpp`) podle částí systému jako ve firmwaru
SPACEDOS04 (stage 22 tamtéž), konstanty a piny v `config.h`:

| modul | obsah |
|---|---|
| `main` | `setup()`: sériové linky, I2C, piny, baterie, první rozhodnutí; dispečer režimů v `loop()`; vstupní akce měření (RTC, záznamy EEPROM, hlavička, první soubor) |
| `modes` | režimy a pravidla přechodů (`nextMode()`, `classifyPress()`, počítadlo VBUS, pokračování po neprovedeném vypnutí) — čistá logika, nativní testy |
| `board` | piny a napájecí větve při startu, vstupy pro režimy (GPIO, sběrnice a VBUS), tlačítko s odpočtem na LED |
| `measurement` | časovače 1 a 3, ISR (`store`), smyčka měření a rozhodnutí na konci bloku, `$START`/`$E`/`$STOP`, plánování `$ENV`/`$BATT`, počet bloků |
| `output` | napájení SD, zápis řádku, hledání a střídání souborů, `$FSEQ`; tóny bzučáku a LED |
| `record` | čtení záznamů a sériových čísel z EEPROM; hlavička souboru (`githash.h`) |
| `bms_env` | nabíječka, detekce baterie, VBUS, gauge BQ34Z100; `$ENV` (SHT31 ×2, MS5611) a `$BATT` |
| `rtc` | RTC ve stop-watch režimu, synchronizace z EEPROM, unixový čas, `$RTCCHK`, `$TIME` |
| `power` | ship mode, vybití C21 |
| `usb_mode` | USB servisní režim (čtečka SD / USB-I2C); přepínač I2C sběrnice PCA9541 |

Stav vlastní moduly (`static`), mezi moduly žádné `extern`.

## Režimy

Stavový automat podle [ARCHITEKTURA.md](ARCHITEKTURA.md#režimy-a-stavový-automat)
(1:1 s chováním před stage 06): `Start` → `Measure` nebo `UsbSdReader`;
`Measure` rozhoduje na konci bloku (tlačítko, analogová část), USB režimy
v každém průchodu smyčkou (tlačítko, VBUS); `PowerOff` / `DischargeOff`
po neprovedeném vypnutí (externí napájení) pokračují podle
`afterIgnoredPowerOff()`, z konce USB režimu `Halt` (restart watchdogem).
Tlačítko: pod 3 s krátký, 3–15 s dlouhý, přes 15 s zaseknuté. Zvláštnosti
dnešního chování k rozhodnutí jsou v ARCHITEKTURA.md.

## I2C a ovladače

Všechny obvody přes ovladače `xDOS-lib` (`src/drivers/`, submodul na větvi
`drivers`), žádné přímé `Wire`. Start sběrnice `xdos::i2cBegin()`: obnova
zaseknuté sběrnice (až 9 hodin na SCL a STOP; když zůstane dole,
`#I2C bus stuck` na `Serial1`), 100 kHz, timeout Wire 30 ms s resetem TWI
(build s `-DWIRE_TIMEOUT`). Watchdogy kolem I2C zůstaly beze změny.

| obvod | ovladač | v AIRDOS |
|---|---|---|
| RTC PCF85263A | `pcf85263a` | `rtc.cpp`; inicializační sekvence registrů zůstaly v AIRDOS |
| nabíječka BQ25628E | `bq25628` | `bms_env.cpp` (konfigurace, detekce baterie, VBUS), `power.cpp` (ship mode) |
| gauge BQ34Z100 | `bq34z100` | `$BATT`; slovo se čte jedním přenosem 2 B (dřív dva přenosy po 1 B) |
| EEPROM AT24CS64 | `at24cs` | `record.cpp` (záznam, výrobní číslo; nečitelné výrobní číslo = `ff…` jako dřív) |
| PCA9541 | `pca9541` | `usb_mode.cpp` |
| SHT31 ×2 | `sht31` | `$ENV`: soft reset, měření s nízkou opakovatelností, nově s kontrolou CRC |
| MS5611 | `ms5611` | `$ENV`: OSR 256, CRC PROM se zatím nevynucuje |
| čtečka SD (0x71) | — | `usb_mode.cpp`, `i2cWriteReg()` |

Hodnoty z obvodů jsou ze stejných surových dat stejné jako dřív (výpočty
SHT31 a MS5611 jako RobTillaart). Při chybě čtení: RTC drží poslední čas,
registr RTC 0xFF, nabíječka 0, VBUS jako přítomné (žádné vypnutí), gauge −1,
SHT31 −45.0 / 0.0 a MS5611 −9.99 (jako dřívější knihovny); `NaN` přijde
s formátem v2.1.

Ovladače nabízejí i operace obvodů (`bq25628::setup()`, `measureVbatMv()`,
`enterShipMode()`, `pcf85263a::initStopwatch()` aj.); firmware zatím
používá vlastní sekvence registrů, operace převezme ve stage 09. Stejně
tak čtení záznamu EEPROM (`xdos::readBoardRecord()`) a hlavičku v2.1
(`xdos::writeHeader()`) z knihovny.

Testovací firmware `HWTEST/` přečte všechny obvody přes ovladače a vypíše
kódy výsledků a hodnoty (I2C sken, CRC PROM MS5611); na HW zatím
neověřený.

## Build a testy

Ověření na kusu, která čekají na HW: [TESTY_HW.md](TESTY_HW.md).

Nativní testy pravidel režimů (`pio test -e native` v `AIRDOS/`, 6 testů);
ovladače mají nativní testy v `xDOS-lib`. `pio run` (`airdos04`,
`bootloader_stk500v2`, `HWTEST`) projde bez varování. Statická RAM
3365 B z 16 384 (z toho buffery událostí
`event_time`/`event_channel`/`event_time2` 1500 B), flash 28 262 B
ze 129 024. Halda už nedrží výstup (dřív `String` bloku měření až ~5 kB
a hlavička), používá ji jen knihovna SD pro otevřený soubor.
