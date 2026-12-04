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

### 19 — Skutečné vypínání SD karty a jedno zapnutí na konci bloku

Dnes `disableSD()` vypne `SDpower`, ale CS (PB4, vedené přímo do
MAX14502) zůstane v 1 a napájí „vypnutou“ kartu na ~1,8 V — karta se
nikdy nevypne (SDSTRESS v `../BATDATUNIT01-AIRDOS-FW`, 20. 11. 2026,
`SDSTRESS/README.md`, „Vypínání karty“). Ostatní linky odděluje
multiplexer.

- `disableSD()`: CS 1, multiplexer na ADC, `SDpower` 0, pak CS 0;
  `enableSD()`: CS 1, pak `SDpower` 1, multiplexer na kartu — a nejdřív
  100 ms po vypnutí (rychlé zapnutí po skutečném vypnutí dávalo chyby
  CMD8; TPS22965 se vybíjí). Totéž pořadí v `setup()` (dnes `SDpower`
  před CS) a v USB režimu (tam od opravy čtečky po stage 18).
- Konec bloku zapíná kartu několikrát (blok, `$ENV`, `$BATT`, `$ERROR`,
  RP2040): s 100 ms minimem by mrtvá doba narostla — jedno zapnutí karty
  na celý konec bloku. Souvisí s otevřeným bodem „soubor otevřený mezi
  bloky“; rozhodnout podle měření doby zápisu (SD-01).
- Měřicí smyčka beze změny (disassembler); test na HW: mrtvá doba mezi
  bloky před a po, karta po vytažení a v USB režimu.

### 20 — Logování nabíjení

Dnes je nabíjení vidět jen nepřímo (proud v `$BATT` po 30 min); kdy se
připojilo a odpojilo USB, fáze nabíjení a chyby nabíječky (např. TS_COLD)
se nezapisují.

- Na konci bloku (`chargerTrackVbus()` už čte `VBUS_STAT`) číst
  i `CHG_STAT` (týž registr 0x1E) a `FAULT_STATUS_0` (0x1F); při změně
  kterékoli z hodnot a na začátku měření zapsat na kartu a `Serial1`
  `$CHG,<count>,<tm>.<tm_s100>,<vbus 0|1>,<chg_stat>,<fault 0x..>` —
  rozšíření AIRDOS jako `$FSEQ`, readery ho ignorují. `chg_stat`: 0
  nenabíjí / dokončeno, 1 předběžné nebo hlavní nabíjení (CC), 2 dobíjení
  napětím (CV), 3 top-off.
- Při změně USB (připojení, odpojení) navíc hned `$BATT` (napětí a proud
  v tu chvíli).
- Jen v měřicím režimu (v USB servisním režimu je karta ve čtečce).
- `OUTPUT_FORMAT.md`, test na HW (připojit a odpojit USB za měření,
  nabití do plna: `chg_stat` 1 → 2 → 0).

### 21 — Testy v simavr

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
- Při vysokém toku částic může textový přenos bloku do RP2040 prodloužit
  mrtvou dobu; SPACEDOS04 kvůli tomu přešel na binární rámce. Zatím se
  neřeší.
