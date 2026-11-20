# Testy na HW

Seznam ověření na kusu, která se nahromadila a čekají na hardware.
Postup a automatizace se upřesní, až bude HW k dispozici. Výsledek se
zapisuje do sloupce **Stav**: `—` neověřeno, `OK (kus, datum)`, nebo
`chyba (kus, datum)` s odkazem na popis. Stres testy SD karty a napájení
běží zvlášť a sem nepatří.

Firmware: `AIRDOS` = měřicí firmware (`AIRDOS/`), `HWTEST` = test ovladačů
(`HWTEST/`), `starý` = stav před stage 01 (`51bd620`).

## Ovladače a I2C (stage 04)

| ID | Co ověřuje | Firmware | Očekává se | Stav |
|---|---|---|---|---|
| I2C-01 | sken I2C | `HWTEST` | nalezené všechny obvody: 0x44, 0x45, 0x50, 0x51, 0x53, 0x55, 0x58, 0x5B, 0x6A, 0x70, 0x71, 0x77 | — |
| I2C-02 | každý obvod přes svůj ovladač | `HWTEST` | `OK` a rozumné hodnoty (čas RTC běží, napětí, teploty, jména a výrobní čísla z EEPROM) | — |
| I2C-03 | CRC PROM MS5611 | `HWTEST` | `prom_crc=OK`; pak CRC ve firmwaru vynucovat | — |
| I2C-04 | CRC SHT31 | `HWTEST` | `OK`, ne `CRC` | — |
| I2C-05 | zaseknutá sběrnice za běhu (SDA na GND) | `AIRDOS` | timeout místo zamrznutí, po uvolnění se měří dál | — |
| I2C-06 | start se zaseknutou sběrnicí | `AIRDOS` | `#I2C bus stuck` nebo obnova a normální start | — |
| I2C-07 | odpojená analogová deska (externí I2C za TCA4307) | `HWTEST` | interní obvody `OK`, externí `NACK_ADDR`, nic nezamrzne | — |
| I2C-08 | umístění TCA4307 | — (schéma) | potvrdit, že odděluje externí I2C s `EXT_I2C_EN` na EN | — |

## Výstup (stages 02–04)

| ID | Co ověřuje | Firmware | Očekává se | Stav |
|---|---|---|---|---|
| OUT-01 | start, hlavička, bloky, `$ENV`, `$BATT` | `AIRDOS` | běží jako dřív, soubory na kartě | — |
| OUT-02 | výstup proti dřívějšímu firmwaru (stejný kus a karta) | `AIRDOS`, `starý` | bloky, `$ENV`, `$BATT`, `$TIME`, `$RTCCHK` shodné až na časové hodnoty; hlavička ve v2.1 (od stage 09) | — |
| OUT-03 | střídání souborů (`count > MAX_MEASUREMENTS`) | `AIRDOS` | nový soubor s hlavičkou, `$FSEQ` +1 | — |
| OUT-04 | bez karty | `AIRDOS` | blok na FT260 (čte se HID knihovnou, bez bajtu 0) a na `Serial1` jednou | — |

## Zápis na SD

| ID | Co ověřuje | Firmware | Očekává se | Stav |
|---|---|---|---|---|
| SD-01 | doba zápisu bloku (mrtvá doba mezi bloky) pro `SD_BUFFER_SIZE` 64 / 128 / 512 B a pro `starý` | `AIRDOS` | podklad pro volbu bufferu a pro soubor otevřený mezi bloky | — |
| SD-02 | vytažení a vrácení karty za běhu | `AIRDOS` | definované chování (dnes `SDinserted = false` do restartu) | — |

## Napájení a režimy

| ID | Co ověřuje | Firmware | Očekává se | Stav |
|---|---|---|---|---|
| PWR-01 | vypnutí tlačítkem (podržet 3 s a pustit) | `AIRDOS` | ship mode, kus vypnutý | — |
| PWR-02 | vypnutí tlačítkem při externím napájení | `AIRDOS` | `#PowerOff ignored …`, měří se dál | — |
| PWR-03 | zaseknuté tlačítko (přes 15 s) | `AIRDOS` | `#PowerOff aborted …`, nevypne se | — |
| PWR-04 | odpojení analogové části za měření | `AIRDOS` | vybití C21 a vypnutí | — |
| PWR-05 | USB režim: čtečka SD a přepnutí na USB-I2C tlačítkem | `AIRDOS` | karta jako disk / I2C přes FT260 | — |
| PWR-06 | USB režim: odpojení VBUS | `AIRDOS` | vypnutí po 10 kontrolách | — |
| PWR-07 | kus s baterií a bez baterie | `AIRDOS` | `$BATP` podle detekce, nabíječka podle toho | — |
| PWR-08 | nabíječka, zápis 0x60 do registru 0x02 | `HWTEST` / `AIRDOS` | ICHG po nastavení = 440 mA (horní bajt 0x03 z resetu), nabíjecí proud odpovídá | — |
| PWR-09 | watchdogy kolem I2C po zavedení timeoutu Wire | `AIRDOS` | podklad pro zjednodušení (stage 06) | — |
| PWR-10 | bezbateriový kus: gauge osazený? co vrací `$BATT` | `HWTEST`, `AIRDOS` | rozhodnout, zda `$BATT` zapisovat | — |
| PWR-11 | sběrnice u FT260 (USB-I2C z PC) za měření | `AIRDOS` | jak se chová konec bloku (RTC, senzory, vstupy) | — |

## Později

| ID | Co ověřuje | Firmware | Očekává se | Stav |
|---|---|---|---|---|
| HW-01 | `hw_caps` na AIRDOS04 a AIRDOS05, s platným i prázdným záznamem (stage 10) | `AIRDOS` | bity podle [HW_VARIANTY.md](HW_VARIANTY.md) | — |
| RP-01 | linka do RP2040: R → blok → D, s `fw_rp` | `AIRDOS` (env `airdos05`), `AIRDOS05/fw_rp` | BLE advertising s počtem z bloku; blok na `Serial1` jednou v okně; doba startu RP2040 do `R` a do `D` (podklad pro `RP_READY_TIMEOUT_MS`, `RP_DONE_TIMEOUT_MS`); mrtvá doba mezi bloky s RP2040 a bez něj | — |
| RP-02 | RP2040 neodpovídá (odpojený, bez `fw_rp`) | `AIRDOS` (env `airdos05`) | měření běží, `$ERROR,RP2040 not responding …` jednou, pokus po 6 blocích, po připojení `#RP2040_OK` | — |
| RP-03 | `$ENV` v bloku s RP2040 | `AIRDOS` (env `airdos05`) | RP2040 se nespustí dvakrát, senzory čtené, `fw_rp` ignoruje `$ENV` a `#` řádky | — |
| V21-01 | formát v2.1 v dosview a parser `$E`/`$STOP` v `fw_rp` | `AIRDOS` | soubor se načte, dávka v `fw_rp` jako dřív; `$TIME` (epocha) a `$RTCCHK` v každém souboru, `NaN` v `$ENV` | — |
