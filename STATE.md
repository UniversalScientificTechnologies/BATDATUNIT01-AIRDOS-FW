# Firmware AIRDOS na BATDATUNIT01 — stav

Skutečný stav firmwaru v `AIRDOS/`. Plán v [ROADMAP.md](ROADMAP.md),
fakta a konvence v [CLAUDE.md](CLAUDE.md). Změny se sem promítají na místo.

## Zařízení

- **Typy v hlavičce ze záznamů:** `$DOS` i `$ADC` jméno ze záznamu
  analogové desky (ta definuje zařízení, např. `AIRDOS05A`), `$DIG` ze
  záznamu digitální desky (např. `BATDATUNIT01C`). Bez použitelného
  záznamu `TYPE` z buildu pro `$DOS` i `$ADC`, `NOTSET` pro `$DIG`
  (`config.h`); výrobní čísla vždy.
- **AIRDOS04:** podporovaný (env `airdos04`, náhradní typ `AIRDOS04C`).
- **AIRDOS05:** podporovaný (env `airdos05`, `-DAIRDOS05`: náhradní typ
  `AIRDOS05A`, `hw(HW_RP2040)`), předávání
  bloku do RP2040 viz [Linka do RP2040](#linka-do-rp2040); na HW
  neověřené.
- Varianty hardwaru: maska `hw_caps` (`hwDetect()`, `hw()` v `board`),
  viz [Varianty hardwaru](#varianty-hardwaru).

## Varianty hardwaru

Maska schopností podle [HW_VARIANTY.md](HW_VARIANTY.md), plní ji
`hwDetect()` jednou ve vstupní akci měření (po načtení záznamů, externí
I2C zapnuté), za běhu jen `hw(HW_…)`; při startu `#HW_CAPS,0x…` na
`Serial1`:

- `HW_RP2040` z analogového záznamu (AIRDOS, `device_version` 5), bez
  použitelného záznamu z `HW_CAPS_DEFAULT` buildu (`config.h`: env
  `airdos04` 0, `airdos05` `HW_RP2040`); `HW_CAPS_FROM_EEPROM` podle toho;
- `HW_BATTERY` z `batteryDetect()` (hlavička `$BATP`): start bez USB
  (`VBUS_STAT` = 0) = článek je (kus běží z něj; ADC nabíječky bez USB
  pod 2,8 V neměří — napětí pro `$BATP` a `#BATTERY` pak z gauge, čtené
  v detekci nejdřív 2 s po startu: gauge je v ship mode bez napájení a v první
  sekundě vrací 3600 mV), se USB podle napětí po krátkém vybití (≥ 1500 mV);
  nabíjení podle toho. Na konci každého bloku `chargerTrackVbus()`: po
  připojení USB se nabíječka nastaví znovu (s článkem pod ~2,4 V se při
  připojení USB sama resetuje do výchozího stavu); zároveň čte fázi
  nabíjení a chyby a při změně (a na začátku měření) zapíše
  `$CHG,<count>,<čas>,<vbus>,<chg_stat>,0x<fault>` na kartu a `Serial1`,
  při změně USB i `$BATT` (stage 20). Při startu `#BATTERY,…` na `Serial1`;
- `HW_SHT31_A`, `HW_SHT31_B`, `HW_MS5611` podle ACK — neosazený senzor
  se nečte, v `$ENV` `NaN`.

Napájení analogové části `POWER3V3` s počítadlem uživatelů
(`analogPowerAcquire()` / `Release()`): start, `writeEnv()`. S RP2040 se
při `hwDetect()` analogová část na 1 s vypne (5 V zpět, 3,3 V zůstane
vypnuté) jako ve FW AIRDOS05.

## Linka do RP2040

Jen při `hw(HW_RP2040)`, v `output.cpp` (`rpLinkBegin()`, `rpLinkReady()`,
`rpLinkDone()`, `rpLinkEnd()`), pořadí podle FW AIRDOS05: na začátku
konce bloku vyprázdnit příjem `Serial1` a zapnout `POWER3V3` — RP2040
startuje, zatímco se blok píše na kartu; pak `R` (do `RP_READY_TIMEOUT_MS`
= 5 s od zapnutí) → blok `$START`…`$STOP` na `Serial1` → `D` (do
`RP_DONE_TIMEOUT_MS` = 2 s). Napájení drží i pro `$ENV` téhož bloku
(RP2040 se nespouští dvakrát), vypne se po `$ENV`/`$BATT`. Ladicí kopie
bloku se s RP2040 na `Serial1` neposílá (blok jde na linku jen jednou), na
`Serial1` během okna nic jiného. Po timeoutu `RP_RETRY_BLOCKS` = 6 bloků
bez předání; změna stavu: `$ERROR,RP2040 not responding …` na kartu
a `Serial1`, zotavení `#RP2040_OK`. `fw_rp` z dat čte jen `$E` a `$STOP`.

## Výstup

Formát **xDOS v2.1**, co je specifické pro AIRDOS
v [AIRDOS/OUTPUT_FORMAT.md](AIRDOS/OUTPUT_FORMAT.md). Začátek každého
souboru: hlavička z `xDOS-lib` (`writeHeader()`: `$DATAFORMAT`, `$DOS`,
`$DIG`/`$DIG_NAME`, `$ADC`/`$ADC_NAME`, `$BATP`, `$CHAN`/`$DIODE`/`$ERNG`
ze záznamu verze 2+, `$CALIB`, `$ITIME,10`, `$TICK,0.000128`, `$ERROR`),
`$FSEQ` (rozšíření AIRDOS), `#HW_CAPS`, `$TIME` a `$RTCCHK` (obojí i na
`Serial1`). `$TIME`: epocha = Unix čas při nule stop-watch, bez platné
synchronizace 0 a prázdné stáří; `$RTCCHK` `INIT`, když se RTC při startu
resetovalo. Bloky po 10 s (`$START`/`$E`/`$STOP`), `$ENV` po 5 min s `NaN`
za neosazený nebo selhavší senzor, `$BATT` po 30 min (bez USB pod 2,8 V v každém bloku) — vynechaný, když
gauge nejde přečíst. Text jde přes `Print` (třída `Out` v `output.h`), řádky se
nesestavují v paměti. Napájení karty: `enableSD()`/`disableSD()`
s počítadlem uživatelů — konec bloku kartu zapne jednou pro blok, `$ENV`,
`$BATT` i `$ERROR`; vypnutí je skutečné (napájení, pak CS do 0 — CS v 1 by
kartu přes MAX14502 napájel), zapnutí CS do 1 před napájením a nejdřív
`SD_MIN_OFF_MS` (100 ms) po vypnutí. Zápis na SD: `sdOpen()` (`SD.begin()` a otevření
souboru pro každou skupinu řádků), výpis přes buffer `SD_BUFFER_SIZE` (64 B,
`config.h`; každé `File::write()` má pevnou režii, bez bufferu by ji platilo
každé číslo), `sdClose()` zapíše zbytek a zavře soubor. Karta, která
selže (`SD.begin()`, otevření, zápis zapsal méně = i plná kapacita; i
chybějící při startu) nebo je plná (všechna jména do 9999), se ohlásí
chybovým tónem (tři hluboké tóny), trvale svítící červenou LED (stav
se nastavuje na konci každého bloku) a `sdMaintenance()` ji každých 30 bloků
(5 min) zkusí znovu s tónem; když funguje, `#SD ok` a nový soubor
s hlavičkou (`$FSEQ` + 1) (`sdCardPresent()`). Bez karty jde blok měření na FT260 (`Serial`, po
bajtech s handshake RTS) a na `Serial1` — tam jen jednou (s `DEBUG` už jako
ladicí kopie). Soubory `0001.TXT` … `9999.TXT` ve složkách po stovkách
(`00/0001.TXT`, `01/0100.TXT`, …): sezení začne za nejvyšším číslem na
kartě (jeden průchod kořenem a nejvyšší složkou přes `SD.listDir()` —
kopie knihovny SD v `AIRDOS/lib/SD`, `README.airdos`; doba hledání
`#FILES,<ms>` v hlavičce souboru), po
`MAX_MEASUREMENTS` blocích pokračuje dalším číslem s vlastní hlavičkou
a `$FSEQ` +1; složka se založí s prvním souborem (`makeFolder()`; má-li
její jméno soubor, vezme se další složka). Volné místo pro nový soubor
nebo složku hledá knihovna od začátku FAT: na skoro plné kartě FAT32 přes
10 s, watchdog se přitom obsluhuje a doba nad 100 ms se vypíše jako
`#ALLOC,<ms>`. Datum vytvoření
a poslední úpravy (FAT) z RTC přes `SdFile::dateTimeCallback()`, bez
platné synchronizace 2000-01-01. Stav souborů drží jen `output.cpp`
(`logStart()`, `logNextFile()`).

## Záznam EEPROM

Záznamy (digitální 0x50, analogový 0x53) se v RAM nedrží. Při startu
a před hlavičkou každého souboru je zkontroluje `xdos::checkBoardRecord()`
(CRC po kusech, nepoužitelný záznam čte až 3×) a hlavička si pole přečte
přímo z EEPROM (`readRecordField()`). Analogová EEPROM je za měření bez
napájení: `printLogHeader()` zapne `POWER3V3` a `EXT_I2C_EN` a vrátí je,
jak byly (s RP2040 se krátce rozběhne i ten). Když EEPROM při hlavičce
nejde přečíst nebo přestane odpovídat (i když sběrnici drží FT260),
zapíše se `$ERROR`, v hlavičce chybí údaje ze záznamu a měří se dál.
V RAM zůstává jen synchronizace RTC a `HW_CAPS`. Kontrola verze a CRC:
záznam vyšší verze se použije (známá pole), vadné CRC nebo nečitelný
záznam se nepoužije (hlavička s náhradním typem `TYPE` a `$ERROR`). Layout
z `xDOS-versions` `3c753ee` (verze 3, 150 B). Synchronizace RTC
z `rtc_history[0]` digitálního záznamu (`recordRtcSync()`), jen je-li
použitelný; Unix čas a stáří synchronizace počítá `xDOS-lib`
(`rtcUnixTime()`, `rtcSyncAge()` v `xdos_time.h`, společné pro stopky
i kalendářové RTC), v `board` `rtcUnixNow()` a `rtcSyncAgeNow()`.

## Kód

Moduly v `AIRDOS/src` (`.h` + `.cpp`) podle částí systému jako ve firmwaru
SPACEDOS04 (stage 22 tamtéž), konstanty a piny v `config.h`:

| modul | obsah |
|---|---|
| `main` | `setup()` celý: sériové linky, I2C, piny a napájecí větve, baterie, první rozhodnutí, vstupní akce měření (RTC, záznamy EEPROM, hlavička, první soubor); dispečer režimů v `loop()` včetně vypnutí |
| `measurement` | časovače 1 a 3, ISR (`store`), smyčka měření a rozhodnutí na konci bloku, `$START`/`$E`/`$STOP`, plánování `$ENV`/`$BATT` |
| `usb_mode` | USB servisní režim (čtečka SD / USB-I2C) |
| `output` | `Out`, SD karta a soubory, `$FSEQ`, hlavička z `xDOS-lib`, `$TIME`, `$RTCCHK`, `$ENV`, `$BATT` |
| `board` | detekce baterie a nabíječka, vstupy pro režimy, tlačítko s odpočtem, tóny a LED, vypnutí (ship mode, vybití C21), čas RTC a jeho synchronizace |
| `modes` | režimy a pravidla přechodů (`nextMode()`, `classifyPress()`, počítadlo VBUS, pokračování po neprovedeném vypnutí) — čistá logika, nativní testy |

Ovladače `xDOS-lib` se volají přímo (žádné obaly), včetně operací
`bq25628::setup()`, `measureVbatMv()`, `enterShipMode()`,
`pcf85263a::initStopwatch()`, `resetStopwatch()`, `clockOutOnInta()`.
Stav vlastní moduly (`static`), mezi moduly žádné `extern`.

## Režimy

Stavový automat podle [ARCHITEKTURA.md](ARCHITEKTURA.md#režimy-a-stavový-automat)
(1:1 s chováním před stage 06): `Start` → `Measure` nebo `UsbSdReader`;
`Measure` rozhoduje na konci bloku (tlačítko, analogová část, vybitý
článek; vytažení analogové části s USB → `UsbSdReader`, bez USB →
`DischargeOff`), USB režimy
v každém průchodu smyčkou (tlačítko, VBUS); `PowerOff` / `DischargeOff`
po neprovedeném vypnutí (externí napájení) pokračují podle
`afterIgnoredPowerOff()`, z konce USB režimu `Halt` (restart watchdogem).
Zmizí-li v USB režimu USB a analogová část je zasunutá, `Halt` hned (bez
vybití): restart a start do měření (`#USB gone, analog part in: restart
to the measurement`, stage 24). Zasunutí během `DischargeOff` (kontrola
`ACONNECT` po každé 0,5 s vybíjení, s vypnutými hodinami na INTA, a těsně
před ship mode) vypnutí zruší (`#PowerOff cancelled, …`) a také vede do
`Halt`. Zasunutí s připojeným USB nic nemění — čtečka běží a neměří se,
dokud se USB neodpojí. Po restartu `setup()` vždy vypne režim čtečky
MAX14502 (registr 0x00 = 0x18, výchozí hodnota; bity 4 a 3 spojují kartu
s procesorem, s 0x10 karta neodpovídá; restart procesoru registr nezmění) a kartu skutečně vypne a zapne (`sdPowerCycle()`).

LED (stage 24, `LED_CARD`/`LED_ERROR`/`LED_USB` v `config.h`):

| LED | Měření | USB servisní režim |
|---|---|---|
| zelená (LED1) | práce s kartou (otevřený soubor); se zapnutým cvakáním mění stav s každou částicí | režim čtečky SD |
| oranžová (LED3) | — | svítí trvale |
| červená (LED2) | chyba: karta chybí, selhala nebo je plná, nebo chybí analogová část (trvale, nastavuje se na konci bloku) | I2C drží FT260 z PC |

Start: postupné blikání (zelená, červená, oranžová) jako dřív; odpočet
tlačítka všemi třemi.

Tlačítko: po zachycení stisku rozsvícené LED, v měření (zachyceno až na
konci bloku) i tiknutí; pod 3 s krátký (v měření cvakání, v USB režimu čtečka ⇄
USB-I2C), 3–15 s dlouhý (vypnutí; s USB odmítnuto hned při 3 s —
`#PowerOff refused`, dvě pípnutí, bez ship mode a bez čekání na puštění),
přes 15 s zaseknuté (nic). Vyhodnocení, po kterých tlačítko zůstalo
stisknuté, se počítají, každé zaznamenané puštění jedno odečte; při třech
se tlačítko ignoruje (zaseknuté). V měření se čte jen na konci bloku,
puštění mezi nimi firmware nevidí. Zvláštnosti
dnešního chování k rozhodnutí jsou v ARCHITEKTURA.md.

Vypnutí při vybitém článku: jen bez USB, napětí z gauge pod `VBAT_LOW_MV`
(2500 mV, `config.h`; vybíjecí mez článků a nad mezí 2,3–2,5 V, odkud
nabíječka z článku znovu nastartuje — článek se po vypnutí zotaví) při
`$BATT` (1× za 30 min) a po hlavičce prvního souboru (diagnostika
`#BATWATCH` po hlavičce a za každým `$BATT`, na kartu i `Serial1`;
dočasná, kvůli `57.TXT`, kdy se kontrola v každém bloku nezapnula); pod `VBAT_WATCH_MV`
(2800 mV) `$BATT` v každém bloku — na kartě vybíjecí křivka.
Zjištění: `$ERROR,battery low …` na kartu a `Serial1`, `#PowerOff low
battery`; vypnutí (ship mode) na konci dalšího bloku přes `PowerOff`.
USB připojené mezitím vypnutí zruší, nečitelný gauge nevypíná.

## I2C a ovladače

Všechny obvody přes ovladače `xDOS-lib` (`src/drivers/`, submodul na větvi
`drivers`), žádné přímé `Wire`. Start sběrnice `xdos::i2cBegin()`: obnova
zaseknuté sběrnice (až 9 hodin na SCL a STOP; když zůstane dole,
`#I2C bus stuck` na `Serial1`), 100 kHz, timeout Wire 30 ms s resetem TWI
(build s `-DWIRE_TIMEOUT`). Watchdogy kolem I2C zůstaly beze změny.

| obvod | ovladač | v AIRDOS |
|---|---|---|
| RTC PCF85263A | `pcf85263a` | `board.cpp` (čas, vybití C21), `main.cpp` (`initStopwatch()`), `output.cpp` (`$RTCCHK`, reset do stop-watch) |
| nabíječka BQ25628E | `bq25628` | `board.cpp` (`setup()`, `measureVbatMv()` s čekáním na konec převodu, VBUS z `VBUS_STAT` přes `readVbusPresent()`, ship mode), `usb_mode.cpp` |
| gauge BQ34Z100 | `bq34z100` | `$BATT` (`output.cpp`); slovo se čte jedním přenosem 2 B (dřív dva přenosy po 1 B) |
| EEPROM AT24CS64 | `at24cs` | přes `xdos::checkBoardRecord()`, `readRecordField()` a hlavičku (záznam, výrobní číslo; nečitelné výrobní číslo = `ff…`) |
| PCA9541 | `pca9541` | `main.cpp`, `board.cpp`, `usb_mode.cpp` |
| SHT31 ×2 | `sht31` | `$ENV`: soft reset, měření s nízkou opakovatelností, nově s kontrolou CRC |
| MS5611 | `ms5611` | `$ENV`: OSR 256, CRC PROM se zatím nevynucuje |
| čtečka SD (0x71) | — | `usb_mode.cpp`, `i2cWriteReg()` |

Hodnoty z obvodů jsou ze stejných surových dat stejné jako dřív (výpočty
SHT31 a MS5611 jako RobTillaart). Při chybě čtení: RTC drží poslední čas,
registr RTC 0xFF, nabíječka 0, VBUS jako přítomné (žádné vypnutí), gauge −1,
SHT31 −45.0 / 0.0 a MS5611 −9.99 (jako dřívější knihovny); `NaN` přijde
s formátem v2.1.

Testovací firmware `HWTEST/` přečte každé 5 s všechny obvody přes ovladače
a vypíše kódy výsledků a hodnoty (I2C sken, CRC PROM MS5611). Jednoznakové
příkazy na `Serial1` volají stejné operace jako firmware: nastavení
nabíječky s nabíjením a bez (`c`, `d`, registry zpět včetně ICHG;
nabíjecí proud 440 mA a předběžné nabíjení pod 3,0 V 150 mA (5 × 30 mA)
zapsané 16bitově, bezpečnostní časovače vypnuté),
detekce baterie (`v`), řádek nabíjení místo přehledu (`n`: `CHG_STAT`,
proud IBAT, chyby, gauge), nastavení RTC (`t`), ship mode (`s`), gauge:
konfigurace (`g`, odemkne ho), kapacita (`k<mAh>`), zápis konfigurace pro
pack 5 × INR18650MJ1 (`W` a potvrzení `Y`; `bq34z100::configureOneCell()`:
17 500 mAh, 2500 mV, 10 mΩ, NTC, interní dělič; jen nad 2,9 V; chemie
zůstává; gauge pak zamčený) a Impedance Track (`i`). `g` a `i` gauge
odemknou továrním klíčem a zase zamknou. Odpověď příkazu mezi řádky podtržítek, na konci přehledu
připomínka příkazů. Postup
a očekávané výsledky v [TESTY_HW.md](TESTY_HW.md); na HW zatím neověřený.

Firmware gauge nenastavuje ani nekontroluje: nenastavený gauge je vidět
na plné kapacitě v `$BATT` (tovární Qmax 1000 mAh → kolem 940 mAh); kusy
bez baterie nebo s jiným počtem článků nemají `$ERROR`.

## Verze a CI

Verze firmwaru **3.0** (`MAJOR.MINOR.RELEASE-<typ>`, v `$DOS`
`3.0.1-User,0,<hash>,User`), čísla v `AIRDOS/version`, do buildu je předá
`AIRDOS/scripts/version.py` (`FW_VERSION`, `FW_BUILD`, `FW_GIT_HASH`); bez
nich se `output.cpp` nepřeloží. Tři workflow (CI build, Beta, Release),
matice `build_matrix.yaml` (`airdos04`, `airdos05`, `hwtest`), hexy
`build/<name>.hex`. Popis v [README.md](README.md#versions-and-ci).
Workflow prošly `actionlint`, na GitHubu ještě neběžely (potřebují
pushnutou větev `drivers` v `xDOS-lib`, secrets `pat` a `SIGNING_KEY`).

## Build a testy

Ověření na kusu, která čekají na HW: [TESTY_HW.md](TESTY_HW.md).

Nativní testy pravidel režimů (`pio test -e native` v `AIRDOS/`, 7 testů);
ovladače mají nativní testy v `xDOS-lib`. `pio run` (`airdos04`, `airdos05`,
`bootloader_stk500v2`, `HWTEST`) projde bez varování. Statická RAM
3288 B z 16 384 (z toho buffery událostí
`event_time`/`event_channel`/`event_time2` 1500 B), flash 40 880 B
ze 129 024. Halda už nedrží výstup (dřív `String` bloku měření až ~5 kB
a hlavička), používá ji jen knihovna SD pro otevřený soubor.
