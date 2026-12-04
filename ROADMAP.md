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

### 23 — Chybová signalizace LED: chyba karty

Chyba nemá vlastní LED (zelená = režim, oranžová = práce s kartou,
červená = částice, odpočet tlačítka všemi třemi), proto vzor, který se
jinde nevyskytuje: **všechny tři LED krátce dvakrát bliknou na konci
každého bloku**, dokud chyba trvá (odpočet tlačítka je rozsvítí všechny
a zhasíná je po sekundách — jiný vzor).

- Zatím jen **chyby karty** (stage 22: chybí, selhala, plná; dnes jen
  tři hluboké tóny po 5 min). Další chyby později (vybitý článek bliká
  LED gauge).
- V USB servisním režimu karta jako chyba nehlásí (je ve čtečce).
- Krátké (např. 2 × 40 ms), aby neprodlužovalo konec bloku; měřicí
  smyčka beze změny (disassembler). Dokumentace a diagram/PDF, test na HW
  (bez karty: dvojité bliknutí všech LED každých 10 s).

### 24 — Testy v simavr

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
- **Nabíječka, vyhrazené hodnoty:** nastavení zapisuje IBAT_PK = 00 v 0x19
  (datasheet: vyhrazeno) a měření VBAT nastavuje bit 1 v 0x26 jako
  „ADC_AVG_INIT“, který je ale bit 2 (bit 1 vyhrazený). Ponecháno 1:1.
- **Testy na HW** čekají na kus, seznam v [TESTY_HW.md](TESTY_HW.md)
  (mj. CRC PROM MS5611 — do potvrzení se nevynucuje).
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
- **Gauge BQ34Z100 po nastavení (stage 17):** chemie článku (CHEM_ID,
  tovární 0x0100 LiCoO2 — pro INR18650MJ1 z TI bqStudio) a učicí cyklus
  (Impedance Track, Qmax) zatím neřešené; rozhodnout po prvním nastavení
  na kusu. Design Energy omezená na 32767 mWh (pack má 63,6 Wh, Design
  Energy Scale 1) — `$BATT` energii nepíše.
- **Použití LED** (zelená LED1 PD4, červená LED2 PD5, oranžová LED3 PD6;
  dnešní stav: zelená svítí v USB režimu a při startu, červená cvakání
  s částicemi + chybějící analogová část + běh bez karty + cizí I2C v USB
  režimu, oranžová práce s kartou; odpočet tlačítka všemi třemi). Záměr:
  **zelená = rozlišení režimu** (USB servisní / měření), **oranžová =
  práce s kartou** (měření i USB režim), **červená = částice**, odpočet
  tlačítka dál všemi. Otevřené: jak ukázat chybu (karta, vybitý článek,
  chybějící analogová část) — trvale rozsvícená oranžová při chybě karty
  „není úplně ono“ — chyba karty: stage 23 (dvojité bliknutí všech LED);
  zelená jako ukazatel režimu zatím nerozhodnuta.
- Při vysokém toku částic může textový přenos bloku do RP2040 prodloužit
  mrtvou dobu; SPACEDOS04 kvůli tomu přešel na binární rámce. Zatím se
  neřeší.
