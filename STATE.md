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
každé číslo), `sdClose()` zapíše zbytek a zavře soubor. Bez karty jde blok
měření na `Serial` (po bajtech s handshake RTS, zakončený bajtem 0 a `\r\n`)
a znovu na `Serial1`. Data hlavičky (sériová čísla, první bajty záznamů,
jména, kalibrace) se při startu uloží do RAM (`record.cpp`), analogová
EEPROM je za měření nedostupná.

## Záznam EEPROM

Oba záznamy (digitální 0x50, analogový 0x53) se při startu čtou celé do RAM
(`record.cpp`) bez kontroly verze a CRC. Layout z `xDOS-versions`
`2f34cf8`; čas synchronizace RTC z `rtc_history[0]`.

## Kód

Moduly v `AIRDOS/src` (`.h` + `.cpp`) podle částí systému jako ve firmwaru
SPACEDOS04 (stage 22 tamtéž), konstanty a piny v `config.h`:

| modul | obsah |
|---|---|
| `main` | `setup()`: piny, napájení, baterie, USB režim, RTC, záznamy EEPROM, hlavička, první soubor; `loop()` volá `measurementRun()` |
| `measurement` | časovače 1 a 3, ISR (`store`), smyčka měření, `$START`/`$E`/`$STOP`, plánování `$ENV`/`$BATT`, `count` |
| `output` | napájení SD, zápis řádku, hledání a střídání souborů, `$FSEQ`; tóny bzučáku a LED |
| `record` | čtení záznamů a sériových čísel z EEPROM; hlavička souboru (`logHeader`, `githash.h`) |
| `bms_env` | nabíječka, detekce baterie, VBUS, gauge BQ34Z100; `$ENV` (SHT31 ×2, MS5611) a `$BATT` |
| `rtc` | RTC ve stop-watch režimu, unixový čas, `$RTCCHK`, `$TIME` |
| `power` | vypnutí tlačítkem, s vybitím C21, ship mode |
| `usb_mode` | USB servisní režim (čtečka SD / USB-I2C); přepínač I2C sběrnice PCA9541 |

`xDOS-lib` není napojená.

## Build a testy

Testy nejsou. `pio run` (`airdos04` i `bootloader_stk500v2`) projde bez
varování. Statická RAM
3334 B z 16 384 (`.data` 498, `.bss` 2836; z toho buffery událostí
`event_time`/`event_channel`/`event_time2` 1500 B), flash 28 740 B
ze 129 024. Halda už nedrží výstup (dřív `String` bloku měření až ~5 kB
a hlavička), používá ji jen knihovna SD pro otevřený soubor.
