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

### 17 — Nastavení gauge BQ34Z100 (HWTEST) a jeho kontrola ve firmwaru

Gauge hlásí plnou kapacitu 939 mAh, zbývající 0, článek má 15 Wh. Nastavení
je jednorázové na kus (data flash gauge), dělá se v přípravku přes HWTEST.

- **`xDOS-lib` `bq34z100`:** přístup k data flash (unseal/seal, čtení
  a zápis bloku, kontrolní součet, reset) a operace pro jeden Li-ion
  článek podle SPACEDOS04 `fw/atmega/lib/bms_bq/bq34z100.cpp` (`set1s`,
  `cap`, `gcfg`, `iten`), s nativními testy nad falešným I2C (zapsané
  bajty proti SPACEDOS04). Hodnoty (kapacita mAh/mWh, chemie, napětí)
  rozhodnout při implementaci — chybí typ článku a odpor snímacího
  rezistoru na BATDATUNIT01 (schéma).
- **HWTEST:** příkazy pro výpis konfigurace gauge, zadání kapacity, zápis
  konfigurace (destruktivní, s potvrzením) a Impedance Track. Zároveň:
  - interval přehledu 5 s (dnes 2 s), řádek nápovědy (nebo připomínka
    `?`) v každém přehledu;
  - odpověď příkazu jasně oddělená od pravidelného přehledu (řádek
    podtržítek před a za ní).
- **Firmware `AIRDOS`:** při startu přečíst z gauge jmenovitou kapacitu
  (případně chemii); nesedí-li s očekávaným nastavením, `$ERROR,battery
  gauge not configured` v hlavičce a `#` řádek — kapacita v `$BATT` pak
  neplatí. Gauge firmware sám nenastavuje.

### 18 — Testy v simavr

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
