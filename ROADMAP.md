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

### 22 — Soubory ve složkách po stovkách, datum souborů, chyba karty

Dnes `<n>.TXT` v kořeni karty, `MAXFILES` 200 (~260 dní po 11 000
blocích), hledání volného čísla od 1 (každý pokus prochází adresář);
FAT16 má v kořeni nejvýš 512 položek. Souborům se nezapisuje datum.

- **Číslování:** soubory `0001.TXT` … `9999.TXT` (vedoucí nuly), ve
  složkách po stovkách podle čísla: `00/0001.TXT` … `00/0099.TXT`,
  `01/0100.TXT` … `99/9999.TXT` (složka = číslo / 100, dvě číslice).
  Datum v názvu ne (závisí na platném čase).
- **Nový soubor:** pokračovat za nejvyšším použitým číslem (najít
  nejvyšší složku a v ní nejvyšší soubor) — ne nejnižší volné jako dnes;
  rychlé i při tisících souborů. Po 9999 jako dnes po `MAXFILES`
  (`#No available File`). Rozhodnout při implementaci, jestli zachovat
  doplňování mezer.
- **Datum a čas souborů (FAT):** `SdFile::dateTimeCallback()` — vytvoření
  při založení, poslední zápis při každém `sdClose()` (adresářová položka
  se přepisuje už dnes kvůli velikosti, žádný další zápis); čas z RTC
  přečteného na konci bloku. Bez platné synchronizace pevné datum
  2000-01-01 00:00.
- Nástroje, které čtou kartu (dosview, dosportál, skripty), musí umět
  složky — ověřit s kolegou. `OUTPUT_FORMAT.md` („Where the data goes“),
  `#Filename` s cestou, test na HW (přechod 0099 → 0100, start s plnou
  složkou, datum v PC).
- **Chyba karty zvukem:** při startu (nepodaří se založit první soubor)
  i za běhu (karta selže) chybový tón — **tři hluboké tóny** — a ten se
  opakuje **každých 5 minut** (30 bloků), dokud karta nefunguje.
- **Obnova karty:** dnes po prvním selhání `cardPresent = false` do
  restartu (karta se sice od stage 19 na konci bloku vypíná a zapíná, ale
  `sdOpen()` už nezkouší `SD.begin()`). Nově s připomínkou každých 5 minut
  pokus o `SD.begin()`; po obnovení nový soubor s hlavičkou (`$FSEQ` + 1,
  může jít o jinou kartu), oznámení (`#SD ok` a tón). Pokus jen 1× za
  5 minut — `SD.begin()` na chybějící kartě čeká na timeout (mrtvá doba).
- Vědomý běh bez karty (data jen přes FT260) se zatím nepodporuje — chybový
  tón i s připojeným PC. Test na HW: start bez karty, vytažení a vrácení
  karty za měření (SD-02).

### 23 — Testy v simavr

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
