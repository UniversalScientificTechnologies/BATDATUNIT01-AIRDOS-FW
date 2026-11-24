# Firmware AIRDOS na BATDATUNIT01 — plán

Jen budoucnost. Co existuje, je ve [STATE.md](STATE.md), hotové stages
v [CHANGELOG.md](CHANGELOG.md), fakta a konvence
v [CLAUDE.md](CLAUDE.md).

## Cíl

Jeden firmware pro AIRDOS04 a AIRDOS05 na BATDATUNIT01: dokončený refaktor,
sdílený kód z `xDOS-lib`, záznam EEPROM verze 3, výstup ve formátu
**xDOS v2.1** a u AIRDOS05 předávání dat do RP2040.

Pořadí dávají závislosti: hlavička v2.1 potřebuje metadata ze záznamu
verze 2+, AIRDOS05 se čistě napojí až nad výstupem přes `Print` a nad
maskou schopností.

## Rozhodnutí

- **`xDOS-lib`, varianta B:** záznam EEPROM a hlavička v2.1 se do knihovny
  převezmou podle firmwaru SPACEDOS04 (`fw/atmega/main/src/record.cpp` na
  větvi `SPACEDOS04_EM3_nordic_link`): čtení po polích přímo z EEPROM
  (celý záznam se nedrží v RAM), CRC po kusech, výstup přes `Print&`.
  Dnešní knihovní `checkRecord(raw…)` a `writeHeader(LineSink&…)` se tím
  nahradí — v produkci je nikdo nepoužívá (SPACEDOS04 z knihovny bere jen
  konfigurační most a jen v buildech `_cfg`). SPACEDOS04 na knihovnu
  zatím nepřechází; časem pro něj vznikne alternativní firmware nad
  knihovnou.
- Knihovna se mění přímo (`../xDOS-lib`, push dělá uživatel přes vetrak).
- **Protokol s RP2040 zůstává** jako ve FW AIRDOS05 a `AIRDOS05/fw_rp`
  (`R` → blok `$START`…`$STOP` → `D`), jen s timeouty. RP2040 z dat parsuje
  jen `$STOP`.
- **Testy:** v tomto repu překlad a ověření na HW uživatelem; čistá logika
  v `xDOS-lib` přes `pio test -e native`.

## Stages

Pro všechny další stages platí z úklidu (konvence v `CLAUDE.md`): měřicí
smyčka a ISR se nesmí zpomalit (ověřit disassemblerem), výstup beze změny,
pokud stage neříká jinak.

### 16 — Typy v hlavičce ze záznamů EEPROM

Analogová deska definuje zařízení: `$DOS` i `$ADC` nesou jméno složené
ze **záznamu analogové desky** (`device_type` + `device_version` +
`hardware_revision`, např. `AIRDOS05A`, u SPACEDOS04 `SPACEDOS04A`/`Z`);
při nepoužitelném záznamu stejná náhrada z buildu pro oba (`TYPE`,
např. `AIRDOS05A`).
`$DIG` nese jméno ze **záznamu digitální desky** (např. `BATDATUNIT01C`),
při nepoužitelném záznamu `NOTSET`; výrobní číslo (z oblasti SN AT24CS,
nezávislé na záznamu) se vypisuje vždy.

- `xDOS-lib` `writeHeader()`: `$ADC` a `$DIG` stejně jako `$DOS`
  (`formatDeviceName()` ze záznamu, náhrada z `HeaderInfo`); test v
  `test_eeprom`.
- AIRDOS: náhrada pro `$DIG` `NOTSET` místo `DIGTYPE`, pro `$ADC` `TYPE`
  místo `ADCTYPE`; `DIGTYPE` a `ADCTYPE` z `config.h` zmizí, pokud je nic
  jiného nepotřebuje.
- `OUTPUT_FORMAT.md`: `$ADC` nese jméno zařízení z analogového záznamu,
  ne typ desky jako v příkladu specifikace (`USTSIPIN03A`) — odchylka
  vědomá (dosportál to tak už čte).

### 17 — Testy v simavr

Harness pro simavr, modely obvodů v `xDOS-lib/drivers-avrsim/`, celý
firmware v simavr; porovnání výstupu na sériových linkách a na SD (také
jako náhrada ověření „výstup beze změny“ bez HW). simavr je nainstalovaný
(`simavr`, `libsimavr-dev`, `libelf-dev` z Debianu).

## Otevřené otázky

- **Chybová politika:** watchdogy kolem I2C (2 s / 8 s) zjednodušit, když
  zaseknutou sběrnici řeší timeout Wire; po ověření na HW (PWR-09).
- **Změny chování režimů** — zvláštnosti dnešního chování v
  [ARCHITEKTURA.md](ARCHITEKTURA.md#zvláštnosti-k-pozdějšímu-rozhodnutí),
  každá jako samostatné rozhodnutí.
- **Nabíječka, registr 0x02:** zapisuje se 0x60 (jen dolní bajt) s dřívějším
  komentářem „input current limit 440 mA“. 0x02 je ale nabíjecí proud ICHG
  (vstupní limit IINDPM je 0x06); s horními bity ICHG z resetu vyjde
  ICHG = 11 = 440 mA, tedy nabíjecí proud 440 mA — jen dokud je horní bajt
  v resetovém stavu (a watchdog nabíječky je vypnutý, jinak by ICHG
  půlil). Rozhodnout: zapisovat celé 16bitové ICHG, a jestli 440 mA jako
  nabíjecí proud sedí na článek. Popis v `xDOS-lib/src/drivers/bq25628.cpp`.
- **Nabíječka, vyhrazené hodnoty:** nastavení zapisuje IBAT_PK = 00 v 0x19
  (datasheet: vyhrazeno) a měření VBAT nastavuje bit 1 v 0x26 jako
  „ADC_AVG_INIT“, který je ale bit 2 (bit 1 vyhrazený). Ponecháno 1:1.
- **Testy na HW** čekají na kus, seznam v [TESTY_HW.md](TESTY_HW.md)
  (mj. `HWTEST/`, CRC PROM MS5611 — do potvrzení se nevynucuje). Chybí datasheety PCF85263A,
  PCA9541A a MS5611 (weby výrobců odmítají skriptované stažení) — doplnit
  ručně do `xDOS-lib/docs/datasheets/`.
- **Velikost bufferu pro SD** (`SD_BUFFER_SIZE`, dnes 64 B) podle měření
  doby zápisu bloku (SD-01 v [TESTY_HW.md](TESTY_HW.md)).
- **Soubor otevřený mezi bloky** místo `SD.begin()` a `open()` při každé
  skupině řádků — v SPACEDOS04 (stage 23 tam) zkrátil zápis bloku
  čtyřikrát. Pozor na výměnu a vytažení karty (`flush()` místo `close()`,
  detekce výměny podle CID). Možná pozdější optimalizace, rozhodne se po
  měření (SD-01). Zarovnání zápisů na sektory 512 B se nevyplácí
  (zbytek v RAM = ztráta při výpadku, nebo výplň).
- Varianty hardwaru — viz [HW_VARIANTY.md, otevřené](HW_VARIANTY.md#otevřené).
- Doplnit AIRDOS05 do `known_devices` v `xDOS-versions`.
- **Nastavení gauge BQ34Z100:** článek má 15 Wh, gauge hlásí plnou
  kapacitu 941 mAh — data flash gauge neodpovídá článku. Vyřešit
  nastavení (kapacita, chemie, případně kalibrace), jinak `$BATT`
  zbývající kapacita a stav nabití nesedí. Přístup k data flash je ve
  SPACEDOS04 `fw/atmega/lib/bms_bq`.
- Při vysokém toku částic může textový přenos bloku do RP2040 prodloužit
  mrtvou dobu; SPACEDOS04 kvůli tomu přešel na binární rámce. Zatím se
  neřeší.
