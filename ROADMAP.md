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
  knihovnou. Čtení po polích splní až stage 27: stage 08 čte záznam
  celý a drží ho v RAM (2 × 171 B).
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

### 25 — Ze čtečky SD spolehlivě zpět do měření

Uživatel stáhne data přes USB, odpojí ho a kus zasune do analogové části
(v libovolném pořadí): kus má měřit a zapisovat na kartu.

- **Karta po restartu bez vypnutí napájení:** watchdog resetuje jen
  procesor. MAX14502 zůstane v režimu čtečky (registr 0x00, `setup()` ho
  nevrací; karta je odpojená od SPI) a karta inicializovaná čtečkou.
  `setup()` proto vždy vypne režim čtečky (0x00 = `0b00010000`) a kartu
  skutečně vypne a zapne (napájení, CS do 0, pauza, CS do 1 před
  napájením — jako `usbModeEnter()`). Týká se i dnešního `Halt` ze
  stage 24.
- **Zasunutí během vypínání (`DischargeOff`):** při vybíjení C21 (3 s)
  a naposledy těsně před ship mode kontrolovat `ACONNECT`; je-li
  analogová část zasunutá, vypnutí zrušit a restartovat do měření.
  Vypnutí tlačítkem (`PowerOff`) beze změny.
- Zasunutí s připojeným USB nic nemění: čtečka běží do odpojení USB.
- Na HW: čtečka → zasunout → odpojit USB; čtečka → odpojit USB → zasunout
  hned, po 1, 2, 3 a 5 s. Vždy nový soubor na kartě a bloky v něm (doplnit
  i do PWR-20 v [TESTY_HW.md](TESTY_HW.md)).

### 26 — Čas z RTC jednou funkcí v `xDOS-lib`

Jeden výpočet pro stopky (AIRDOS) i kalendář (SPACEDOS04) podle
„RTC history semantics“ v README `xDOS-versions`: Unix čas =
`reference_timestamp` + čítač; u kalendáře je čítač Unix čas
a `reference_timestamp` 0.

- `xDOS-lib`: struktura `RtcSync` (Unix čas při čítači 0, čítač při
  synchronizaci; 8 B) a nad ní Unix čas a stáří synchronizace. Neplatné:
  samé nuly, `0xFFFFFFFF`, čítač nižší než při synchronizaci. Samotná 0
  v `reference_timestamp` (kalendář) ani samotná 0 v čítači při
  synchronizaci (reset stopek z dosview) chyba není. Nahradí `syncAge()`.
- Nativní testy: stopky s čítačem při synchronizaci 0, 3 s a ~14 mil. s;
  kalendář; prázdný záznam; vynulované RTC; kalendářový záznam u stopek.
- AIRDOS: použít místo vlastního výpočtu v `board.cpp`; `$TIME` a data
  souborů beze změny.
- README `xDOS-versions`: doplnit kalendářové RTC (dnes jen v komentářích
  dosview a `sdu_setup.py`).
- HWTEST: po vynulování stopek (`t`) varovat, že synchronizace v EEPROM
  neplatí — ze záznamu se to vždy poznat nedá.

### 27 — Záznamy EEPROM mimo RAM

Čtení po polích podle rozhodnutí výše; ušetřená RAM (342 B) je pro buffer
částic. V RAM zůstane `RtcSync`, `HW_CAPS` a stav záznamů.

- `xDOS-lib`: CRC po kusech, hlavička čte pole přímo z EEPROM.
- AIRDOS: pro hlavičku každého souboru zapnout `POWER3V3` a `EXT_I2C_EN`
  a vrátit je do původního stavu. Krátké spuštění RP2040 mimo předávání
  bloku nevadí.
- Selhané čtení zopakovat; když nevyjde, `$ERROR` v hlavičce a měřit dál.
- Výstup beze změny; na HW ověřit hlavně hlavičku druhého souboru
  v jednom sezení (AIRDOS04 i AIRDOS05).

### 28 — Testy v simavr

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
- **Poškozená FAT na kartě (pojistky, odloženo):** smyčka v řetězu
  clusterů adresáře zacyklí `SdVolume::chainSize()` (bez limitu) při
  každém otevření adresáře → watchdog 8 s → restart dokola, kus neměří.
  Předčasně ukončený výpis (chyba čtení, položka 0x00) může dát nižší
  číslo souboru a `FILE_WRITE` pak připíše do existujícího souboru.
  Navržené pojistky: limit kroků v `chainSize()` v kopii knihovny SD
  (zacyklení = chyba karty: tóny, červená LED, měření dál) a ověření, že
  vybrané číslo je volné (jinak posun na další).
- **LED gauge (A–H přes U14)** řídí gauge sám podle datové flash
  (LED_Comm Configuration, podtřída 64: režim, počet LED, LED_ON; doba
  LED Hold Time, podtřída 67). Nastavovat je bude **HWTEST** (výpis v `g`,
  příkaz pro zápis), jen s článkem nad ~2,9 V jako u `W` — na kusu bez
  baterie gauge zápis odmítne, proto nastavit před odstraněním baterie
  nebo s dočasným článkem. Režim LED zatím nerozhodnut; později i vybitý
  článek na LED gauge. Zatím odloženo.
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
  „není úplně ono“ — nové rozdělení hotové ve stage 24 (STATE.md); další
  chyby (vybitý článek → LED gauge) později.
- Při vysokém toku částic může textový přenos bloku do RP2040 prodloužit
  mrtvou dobu; SPACEDOS04 kvůli tomu přešel na binární rámce. Zatím se
  neřeší.
