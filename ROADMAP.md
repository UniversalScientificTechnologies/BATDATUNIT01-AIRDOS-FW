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

### 07 — Ovladače s funkcemi s účelem

Práce v `../xDOS-lib`: ovladače nabídnou operace obvodu s pojmenovanými
hodnotami, aby firmware nepsal čísla registrů
([ARCHITEKTURA.md](ARCHITEKTURA.md#ovladače-obvodů)):

- `bq25628`: nastavení nabíjení (dnešní `configCharger()`: zápis do
  0x02, blok 0x14–0x19, NTC 0x1A, ADC 0x26) a měření VBAT s vybíjecím
  pulzem (dnešní `detectBatteryPresence()`), VBUS;
- `pcf85263a`: inicializace a reset stop-watch (dnešní `rtcInit()`,
  `ResetRTC()`), výstup 1024 Hz na INTA a jeho vypnutí (vybití C21),
  kontrola režimu (`CheckRTCconfig()`: reg 0x07, 0x28);
- dnešní magické bajty rozluštit podle datasheetu; **nativní testy, že
  nové funkce s dnešními hodnotami zapíší přesně stejné bajty** —
  chování se nemění. Registr 0x02 nabíječky jen popsat (otevřená otázka).

Firmware se v tomto stage nemění.

### 08 — `xDOS-lib`: záznam EEPROM a hlavička v2.1 přes `Print`

Práce v `../xDOS-lib`:

- čtení záznamu po polích přes abstraktní zdroj (`read(offset, buf, len)`),
  Arduino implementace nad `Wire` v `src/arduino/`, v testech pole v paměti;
- kontrola záznamu (verze, velikost podle `eeprom_record_size()`, CRC po
  kusech) — stav jako dnešní `RecordStatus`;
- hlavička v2.1 do `Print&` (`$DATAFORMAT`, `$DOS`, `$ADC`/`$ADC_NAME`,
  `$CALIB`, `$CHAN`, `$DIODE`, `$ERNG`, `$ITIME`, `$TICK`, `$BATP`,
  `$ERROR`), převzato z `record.cpp` SPACEDOS04;
- **volitelná digitální deska** (AIRDOS: druhá EEPROM): `$DIG` a `$DIG_NAME`
  hned za `$DOS`, chyba digitálního záznamu do `$ERROR` spolu s ostatními,
  takže hlavička zůstane jeden blok (FS-05). Bez digitální desky beze změny.
- nativní testy (stub `Print`, záznamy všech stavů, s digitální deskou
  i bez ní); konfigurační most musí zůstat funkční.

Knihovna je na `xDOS-versions` `9593cf5` (záznam verze 3) od stage 04.
Hlavičku použije firmware rovnou ve stage 09.

### 09 — Přeuspořádání firmwaru

Nový tvar souborů podle
[ARCHITEKTURA.md](ARCHITEKTURA.md#soubory-firmwaru): `main`, `measurement`,
`usb_mode`, `output`, `board`, `modes`, `config.h`, `githash.h` —
`bms_env`, `record`, `rtc`, `power` zaniknou. `setup()` celý v `main.cpp`
(čte se shora dolů), funkce volané jednou se vrátí na místo volání;
**žádné obaly ovladačů** — volají se přímo, s funkcemi ze stage 07, a
náhradní hodnoty při chybě se ošetří tam, kde se hodnota použije.

Záznamy EEPROM (0x50 digitální, 0x53 analogový) čte a kontroluje knihovna
(stage 08); záznam vyšší verze se neodmítá, vadný (CRC) se nepoužije.
**Hlavička souboru rovnou z knihovny** (v2.1, s digitální deskou) —
bloky, `$ENV`, `$BATT`, `$TIME`, `$RTCCHK` zůstávají ve formátu 2.0 do
stage 12. Chování režimů a cesta signálu v měřicí smyčce beze změny.

### 10 — Varianty hardwaru: `hw_caps`

`hwDetect()` v `setup()` a maska `hw_caps` podle
[HW_VARIANTY.md](HW_VARIANTY.md) — jediné místo, které zjišťuje hardware;
za běhu jen `if (hw(HW_…))`. Bity: `HW_RP2040` z typu zařízení
v analogovém záznamu (AIRDOS, `device_version` 5), bez platného záznamu
z `HW_CAPS_DEFAULT` (env `airdos04` = 0, `airdos05` = `HW_RP2040`
v `platformio.ini`), `HW_CAPS_FROM_EEPROM`; `HW_BATTERY` podle napětí
(nahradí `batteryPresent`); `HW_SHT31_A`, `HW_SHT31_B`, `HW_MS5611`
podle ACK na I2C — neosazený senzor se nečte a v `$ENV` dá `NaN`. Maska
jako `#` řádek při startu. Správa `POWER3V3` na jednom místě podle
`hw(HW_RP2040)` (start, `hwDetect()`, `EnvOut()`). RP2040 se zatím
nepoužívá, jen bit a napájení.

### 11 — AIRDOS05: předávání dat do RP2040

Modul `rp_link` podle principu `nrf_link` ze SPACEDOS04: zapnutí
`POWER3V3`, čekání na `R` s timeoutem, blok `$START`…`$STOP` na `Serial1`,
čekání na `D` s timeoutem, vypnutí. Jen při `hw(HW_RP2040)`;
RP2040, který neodpoví, měření nezastaví (v hlavičce/`#` hlášení).
Ověřit s `AIRDOS05/fw_rp` na HW.

RP2040 sedí na stejné lince jako FTDI a bootloader (`Serial1`, viz
`CLAUDE.md`), samostatný cíl `TO_RP` proto není: při `hw(HW_RP2040)` se
ladicí kopie bloku na `Serial1` neposílá hned, ale až v okně R → D, aby
blok šel na linku jen jednou. Ostatní výpis na `Serial1` (`#…`, `$ENV`,
hlavička) RP2040 slyší taky — ověřit, že ho `fw_rp` mimo okno ignoruje.
RP2040 je při startu bez napájení, aby nerušil bootloader.

### 12 — Formát xDOS v2.1

Hlavička je z knihovny od stage 09; zbytek výstupu: `$TIME` a `$RTCCHK`
v každém souboru, `$ENV` s `NaN` i za osazený senzor, jehož čtení selže (viz
[HW_VARIANTY.md](HW_VARIANTY.md#selhání-za-běhu)), maska `hw_caps`
v hlavičce, `$ERROR` při chybách,
pole `$START`/`$E`/`$STOP` podle spec. `MAJOR`/`MINOR` = 2.1.
`OUTPUT_FORMAT.md` přepsat na v2.1 (rozdíly proti spec, např. `$FSEQ`,
vyznačit). Ověřit parser `$STOP` v `AIRDOS05/fw_rp` a načtení v dosview.

### 13 — CI a dokumentace

`build_matrix.yaml` i pro `airdos05`, `TYPE`/`DIGTYPE`/`ADCTYPE` podle
env nebo ze záznamu. Opravit `README.md` a `PLATFORMIO.md`.

### 14 — Testy v simavr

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
- **Nabíječka, registr 0x02:** `configCharger()` zapisuje 0x60 s komentářem
  „input current limit 440 mA“ (`(440/40) << 5`, jen dolní bajt), ale 0x02
  je u BQ25628E nabíjecí proud ICHG [10:5] (vstupní limit IINDPM je 0x06).
  Ponecháno beze změny, ověřit záměr a hodnotu na HW.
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
- Při vysokém toku částic může textový přenos bloku do RP2040 prodloužit
  mrtvou dobu; SPACEDOS04 kvůli tomu přešel na binární rámce. Zatím se
  neřeší.
