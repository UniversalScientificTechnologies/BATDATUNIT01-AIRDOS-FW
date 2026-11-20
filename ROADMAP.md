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

Stages 04–07 jsou úklid a testovatelnost podle
[ARCHITEKTURA.md](ARCHITEKTURA.md); v každém se uklidí moduly, na které
sahá (sdílené globální proměnné → stav vlastněný modulem, pojmenování,
komentáře v kódu anglicky, mrtvý a zakomentovaný kód, `const` a typy
argumentů), zbytek ve stage 06. Pro všechny platí:

- **Pozor na cenu volání:** měřicí smyčka (`measurementRun()`) a ISR
  Timer1 se nesmí zpomalit — v nich žádná volání přes moduly navíc,
  proměnné sdílené s ISR `volatile`. Ověřit disassemblerem smyčky měření
  (před/po) a porovnáním RAM a flash; mimo smyčku (start, konec bloku)
  na volání tolik nezáleží.
- Výstup beze změny, pokud stage neříká jinak.
- Zjištěné konvence zapsat do `CLAUDE.md` (platí i pro úpravy
  v SPACEDOS04).

### 04 — I2C a ovladače obvodů

Práce v `../xDOS-lib` podle [ARCHITEKTURA.md](ARCHITEKTURA.md#umístění-v-xdos-lib):

- rozhraní platformy `src/drivers/xdos_i2c.h` (`i2cReadReg`, `i2cWriteReg`,
  `i2cWrite`, `i2cProbe`, `delayMs`; adresa a kód výsledku, aby šla
  později doplnit varianta C), implementace nad `Wire` v `src/arduino/`
  s `-DWIRE_TIMEOUT`, `setWireTimeout(…, true)` a obnovou sběrnice při
  startu;
- ovladače v `src/drivers/`: PCF85263A, BQ25628, BQ34Z100, AT24CS64,
  PCA9541 (základ z `SPACEDOS04/fw/atmega/lib/bms_bq` a `i2c_bus`),
  vlastní SHT31 a MS5611 (vzorce, CRC, kompenzace 2. řádu); čtečka SD
  (0x71) podle toho, co z ní firmware potřebuje;
- nativní testy ovladačů nad falešným I2C, výpočty SHT31 a MS5611 proti
  datasheetu a proti knihovnám RobTillaart;
- datasheety v PDF do `docs/datasheets/`;
- `CLAUDE.md` knihovny upravit (plánuje ji i tento ROADMAP, ne jen
  SPACEDOS04); konfigurační most musí zůstat funkční.

V tomto repu:

- submodul `xDOS-lib` a `xDOS-versions` posunout na `9593cf5` (větev
  `eeprom-format-v3`), obojí přes `lib_deps = symlink://…` — knihovna se
  s dnešním layoutem (`2f34cf8`) nepřeloží. Pole záznamu se jen přidávají,
  offsety čtených polí se nemění;
- moduly přepnout z přímého `Wire` na ovladače, knihovny RobTillaart
  z `lib_deps` pryč; watchdogy kolem I2C zjednodušit (zaseknutou sběrnici
  řeší timeout);
- výstup beze změny (hodnoty `$ENV` ze stejných surových dat stejné).
- jednoduchý testovací firmware pro HW (samostatný PlatformIO projekt
  v tomto repu, deska BATDATUNIT01): sken I2C, přečte všechny obvody přes
  ovladače a vypisuje hodnoty a kódy výsledků na `Serial1` — ověření
  ovladačů na kusu bez měřicího firmwaru.

### 05 — Výstup

- Pozůstatky ze stage 03: blok měření na `Serial` bez karty končí bajtem 0
  (přeneseno ze `String`), dvojí výpis bloku na `Serial1` bez karty,
  `SD.begin()` při každém zápisu — rozhodnout a upravit.
- Změřit dobu zápisu bloku na SD (mrtvá doba mezi bloky) proti stavu před
  stage 03 a pro `SD_BUFFER_SIZE` 64 / 128 / 512 B; podle toho velikost
  bufferu. Potřebuje HW.
- `Out` a správa souborů na SD (číslování, střídání, hlavička v souboru)
  do `xDOS-lib`, pokud nevyjdou specifické pro AIRDOS.

### 06 — Deska a stavový automat

Vrstva desky BATDATUNIT01 (piny, napájecí větve, multiplexer SPI,
vypínání, vybití C21, tlačítko, LED, bzučák) a režimy jako stavový automat
— návrh v [ARCHITEKTURA.md](ARCHITEKTURA.md#návrh-režimy-jako-stavový-automat),
před stage ho rozebrat pečlivěji. Úklid zbylého sdíleného stavu.

### 07 — Testy v simavr

Harness pro simavr, modely obvodů v `xDOS-lib/drivers-avrsim/`, celý
firmware v simavr; porovnání výstupu na sériových linkách a na SD (také
jako náhrada ověření „výstup beze změny“ bez HW). simavr je nainstalovaný
(`simavr`, `libsimavr-dev`, `libelf-dev` z Debianu).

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

### 09 — Záznam EEPROM z `xDOS-lib`

Čtení a kontrola obou záznamů (0x50 digitální, 0x53 analogový) a stáří
synchronizace RTC z knihovny (stage 08) místo `record.cpp`; záznam vyšší
verze se neodmítá. Submoduly jsou napojené od stage 04. Výstup zatím 2.0
(hlavička se skládá jako dnes, jen z nových dat).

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

Hlavička z knihovny (stage 08) s digitální deskou; `$TIME` a `$RTCCHK`
v každém souboru, `$ENV` s `NaN` i za osazený senzor, jehož čtení selže (viz
[HW_VARIANTY.md](HW_VARIANTY.md#selhání-za-běhu)), maska `hw_caps`
v hlavičce, `$ERROR` při chybách,
pole `$START`/`$E`/`$STOP` podle spec. `MAJOR`/`MINOR` = 2.1.
`OUTPUT_FORMAT.md` přepsat na v2.1 (rozdíly proti spec, např. `$FSEQ`,
vyznačit). Ověřit parser `$STOP` v `AIRDOS05/fw_rp` a načtení v dosview.

### 13 — CI a dokumentace

`build_matrix.yaml` i pro `airdos05`, `TYPE`/`DIGTYPE`/`ADCTYPE` podle
env nebo ze záznamu. Opravit `README.md` a `PLATFORMIO.md`.

## Otevřené otázky

- **Soubor otevřený mezi bloky** místo `SD.begin()` a `open()` při každé
  skupině řádků — v SPACEDOS04 (stage 23 tam) zkrátil zápis bloku
  čtyřikrát. Pozor na výměnu a vytažení karty (`flush()` místo `close()`,
  detekce výměny podle CID). Možná pozdější optimalizace, rozhodne se po
  měření ve stage 05. Zarovnání zápisů na sektory 512 B se nevyplácí
  (zbytek v RAM = ztráta při výpadku, nebo výplň).
- Varianty hardwaru — viz [HW_VARIANTY.md, otevřené](HW_VARIANTY.md#otevřené).
- Doplnit AIRDOS05 do `known_devices` v `xDOS-versions`.
- Při vysokém toku částic může textový přenos bloku do RP2040 prodloužit
  mrtvou dobu; SPACEDOS04 kvůli tomu přešel na binární rámce. Zatím se
  neřeší.
