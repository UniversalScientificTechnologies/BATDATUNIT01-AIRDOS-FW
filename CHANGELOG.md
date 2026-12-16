# Changelog

Hotové stages z [ROADMAP.md](ROADMAP.md), nejnovější nahoře.

## Stage 29 — Skoro plná karta bez restartů (2026-12-16)

Hledání volného klastru v knihovně SD obsluhuje watchdog a jeho doba se
vypisuje jako `#ALLOC,<ms>` (na skoro plné kartě 13,4 s, dřív restart
pořád dokola; ověřeno na kusu). Složka se na kartu zapíše až po nalezení
místa a jméno obsazené souborem se přeskočí (první ověřeno simulací výpadku
napájení na PC, druhé jen překladem; na HW ne). Flash 39 686 → 40 746 B.

## Stage 27 — Záznamy EEPROM mimo RAM (2026-12-15)

`xDOS-lib` (`9c561c1`) kontroluje CRC po kusech a hlavička čte pole přímo
z EEPROM, selhané čtení opakuje; firmware pro hlavičku každého souboru
zapne analogovou část. Statická RAM 3624 → 3278 B, flash 38 766 →
39 686 B, hlavička i měřicí smyčka beze změny (nativní testy,
disassembler). Neověřeno na HW.

## Stage 26 — Čas z RTC jednou funkcí v `xDOS-lib` (2026-12-15)

`RtcSync` s `rtcUnixTime()` a `rtcSyncAge()` v knihovně (`35ebfa4`), stejné pro
stopky i kalendář, s nativními testy; AIRDOS je používá místo vlastního
výpočtu, výstup beze změny. README `xDOS-versions` (`3c753ee`) popisuje
i kalendářové RTC a platnost synchronizace. HWTEST `t` stopky nenuluje
(plán se mýlil), varuje proto, jen když RTC předtím neběželo jako stopky.

## Stage 25 — Ze čtečky SD spolehlivě zpět do měření (2026-12-15)

`setup()` vždy vypne režim čtečky MAX14502 a kartu skutečně vypne a zapne
(`sdPowerCycle()`) — po restartu watchdogem z USB režimu zůstávala karta
odpojená od procesoru. Zasunutí do analogové části během vypínání
(`DischargeOff`) vypnutí zruší a kus se restartuje do měření; `Halt` si
zapíná watchdog sám. Neověřeno na HW.

## Stage 24 — Nové rozdělení LED, z USB režimu do měření (2026-12-04)

Zelená = práce s kartou a cvakání (v USB režimu čtečka), oranžová = USB
servisní režim, červená = chyba trvale (karta, analogová část; v USB
režimu I2C z PC); dvojité bliknutí ze stage 23 zrušeno. Zmizí-li v USB
režimu USB se zasunutou analogovou částí, kus se restartuje do měření.
Neověřeno na HW.

## Stage 23 — Chybová signalizace LED: chyba karty (2026-12-04)

Dokud karta chybí, selhala nebo je plná, na konci každého bloku všechny
tři LED dvakrát krátce bliknou (k tónům po 5 min). Ostatní chyby později.
Měřicí smyčka beze změny. Neověřeno na HW.

## Stage 22 — Soubory ve složkách, datum souborů, chyba karty (2026-12-04)

Soubory `0001.TXT` … `9999.TXT` ve složkách po stovkách (`00/`, `01/`, …),
sezení pokračuje za nejvyšším číslem na kartě; datum vytvoření a úpravy
souborů z RTC (bez synchronizace 2000-01-01). Selhání karty (i při startu)
a plná karta (jména do 9999, zápis zapsal méně) ohlásí tři hluboké tóny, opakované s novým pokusem každých 5 min; po
obnovení nový soubor. Neověřeno na HW.

## Stage 21 — Dlouhý stisk s USB nevypíná, cvakání jen krátkým stiskem (2026-12-04)

Dlouhý stisk s externím napájením (USB, v USB režimu i hostitel) vypnutí
odmítne (`#PowerOff refused`, dvě pípnutí) místo ship mode, který by
s baterií odpojil baterii a bez ní jen přerušil měření. Cvakání jen
krátkým stiskem, zaseknuté tlačítko v USB režimu nepřepíná. Po zachycení
stisku tiknutí; s USB dlouhý stisk odmítnut hned při 3 s bez čekání na
puštění; vyhodnocení se stisknutým tlačítkem na konci se počítají (puštění
jedno odečte), při třech se tlačítko ignoruje. Neověřeno na HW.

## Stage 20 — Logování nabíjení (2026-12-04)

Na začátku měření a při každé změně USB, fáze nabíjení nebo chyby
nabíječky (kontrola na konci bloku) zapíše firmware
`$CHG,<count>,<čas>,<vbus>,<chg_stat>,0x<fault>` na kartu a `Serial1`, při
připojení a odpojení USB i `$BATT`. Měřicí smyčka beze změny. Neověřeno na
HW.

## Stage 19 — Skutečné vypínání SD karty (2026-12-04)

`disableSD()` po vypnutí napájení stáhne CS do 0 (CS v 1 kartu přes
MAX14502 napájel na ~1,8 V), `enableSD()` zvedne CS před napájením
a nejdřív 100 ms po vypnutí; počítadlo uživatelů — konec bloku kartu zapne
jen jednou. Pořadí CS a napájení i v `setup()`. Měřicí smyčka beze změny.
Neověřeno na HW.

## Stage 18 — Vytažení analogové části s USB: USB servisní režim (2026-12-04)

Vytažení šuplíku z analogové části za měření s USB přepne do USB
servisního režimu (čtečka SD) místo vybíjení C21 a marného pokusu
o vypnutí v každém bloku; bez USB vybití a vypnutí jako dřív. VBUS se na
konci bloku čte jen při odpojené analogové části. Neověřeno na HW.

## Stage 17 — Nastavení gauge v HWTEST a jeho kontrola (2026-11-24)

Ovladač `bq34z100` v `xDOS-lib` umí data flash a nastavení pro jeden
článek (podle BMS_TOOL ze SPACEDOS04, nativní test nad simulovaným
gauge); HWTEST ho zapíše pro pack 5 × INR18650MJ1 (`g`, `k`, `W`+`Y`, `i`),
přehled po 5 s s připomínkou příkazů, odpovědi mezi podtržítky; po zápisu
se gauge zamkne. Kontrola ve firmwaru (`$ERROR`) nakonec vypuštěná —
nenastavený gauge je vidět na plné kapacitě v `$BATT`. Zápis zatím
neověřen na HW.

## Stage 16 — Typy v hlavičce ze záznamů EEPROM (2026-11-24)

`$DOS` i `$ADC` nesou jméno ze záznamu analogové desky, `$DIG` ze záznamu
digitální desky (`xDOS-lib` `writeHeader()`); náhrady `TYPE` z buildu,
resp. `NOTSET`. `DIGTYPE`/`ADCTYPE` z `config.h` zmizely. Odchylka od
příkladu specifikace v `$ADC` zapsaná v `OUTPUT_FORMAT.md`. Neověřeno na HW.

## Stage 15 — Vypnutí při vybitém článku (2026-11-24)

Bez USB a s napětím gauge pod `VBAT_LOW_MV` (2,7 V) při `$BATT` nebo na
začátku měření zapíše firmware `$ERROR,battery low …` a na konci dalšího
bloku se vypne (pravidlo `batteryLow` v `nextMode()`). Kontrola na začátku
měření místo před ním: vypnutí jde přes režim `Measure`. Neověřeno na HW.

## Stage 14 — Příkazy v HWTEST (2026-11-23)

`HWTEST` umí na povel nastavit nabíječku (s nabíjením i bez), změřit
baterii, sledovat nabíjení, nastavit RTC a vypnout kus; ovladač nabíječky
v `xDOS-lib` (`19a7fdd`) má stavové registry a převod IBAT a ICHG. Postup
testování na HW a testy CMD-xx v `TESTY_HW.md`. Neověřeno na HW.

## Stage 13 — Verze, CI a dokumentace (2026-11-23)

Verze firmwaru 3.0 (`MAJOR.MINOR.RELEASE-{User,CIBuild,Beta<n>,Release}`)
z jednoho souboru `AIRDOS/version` přes build skript `version.py` s git
hashem posledního commitu firmwaru; `githash.h`, `nextversion` a `BUILD`
zanikly. Tři workflow (CI build, Beta, Release) s hexy `airdos04`,
`airdos05`, `hwtest`, typy podle env, napevno verze platforem, nový
`README.md` (sloučený `PLATFORMIO.md`). Workflow zatím neběžely na GitHubu.

## Stage 12 — Formát xDOS v2.1 (2026-11-21)

Celý výstup ve v2.1 (verze 2.1): `$TIME` a `$RTCCHK` v každém souboru,
`$TIME` s epochou a prázdným stářím bez platné synchronizace (reset RTC
synchronizaci zneplatní), `NaN` v `$ENV` za selhavší senzor, `$BATT`
vynechaný při chybě gauge, `#HW_CAPS` v hlavičce. Kontrola RTC před prvním
časem. Nový `OUTPUT_FORMAT.md`. Neověřeno na HW ani v dosview.

## Stage 11 — AIRDOS05: předávání dat do RP2040 (2026-11-21)

Blok jde do RP2040 jako ve FW AIRDOS05 (start RP2040 souběžně se zápisem
na SD, `R` → blok → `D`), ale s timeouty, bez ladicích znaků na lince
a s odkladem pokusů po neúspěchu; `POWER3V3` drží i pro `$ENV`. Místo
samostatného modulu `rp_link` čtyři funkce v `output.cpp`. Neověřeno na HW.

## Stage 10 — Varianty hardwaru `hw_caps` (2026-11-21)

Maska schopností (`hwDetect()`, `hw()`): RP2040 z typu zařízení nebo
z defaultu buildu (nové env `airdos05`), baterie, senzory podle ACK —
neosazený senzor se nečte a v `$ENV` dá `NaN`. `POWER3V3` s počítadlem,
s RP2040 vypnutí analogové části při startu jako FW AIRDOS05.

## Stage 09 — Přeuspořádání firmwaru (2026-11-21)

13 souborů místo 21 (`bms_env`, `record`, `rtc`, `power` zanikly):
`setup()` celý v `main.cpp`, ovladače volané přímo s operacemi ze stage 07,
záznamy EEPROM a hlavička v2.1 z `xDOS-lib`; zbytek výstupu ve formátu 2.0.
Vadný záznam (CRC) se už nepoužije. Chování režimů a cesta signálu beze
změny (disassembler), neověřeno na HW.

## Stage 08 — `xDOS-lib`: záznam EEPROM a hlavička v2.1 (2026-11-21)

V knihovně (`b54d415`) záznam desky `BoardRecord` přes ovladač AT24CS
(CRC, verze — vyšší verze se použije, neodmítá se) a hlavička v2.1 do
`Print` podle SPACEDOS04 s volitelnou digitální deskou a čísly DEC bez
exponentu; nativní testy. Záznam se čte celý najednou (ne po polích) a
drží v RAM — analogová EEPROM je za měření bez napájení. Firmware zatím
beze změny (stage 09).

## Stage 07 — Ovladače s funkcemi s účelem (2026-11-20)

V `xDOS-lib` operace nabíječky (nastavení, měření VBAT, VBUS, ship mode) a
RTC (inicializace a reset stop-watch, hodiny na INTA, kontrola režimu)
s hodnotami firmwaru rozluštěnými podle datasheetu a nativními testy, že
zapíší stejné bajty. Firmware beze změny (použije je stage 09).

## Stage 06 — Deska a stavový automat (2026-11-20)

Režimy jako stavový automat 1:1 s dosavadním chováním: funkce na režim,
dispečer v `loop()`, pravidla v čisté `nextMode()` s prvními nativními
testy v tomto repu (`pio test -e native`); vrstva desky `board` (piny,
vstupy, tlačítko). Žádné `extern` mezi moduly, pin `ENUM_FT260_USB`.
Cesta signálu v měřicí smyčce beze změny (disassembler), neověřeno na HW.

## Stage 05 — Výstup (2026-11-20)

Bez karty jde blok na FT260 bez koncového bajtu 0 a na `Serial1` jen
jednou; stav souborů (jméno, číslo, `$FSEQ`, karta) vlastní `output.cpp`
(`logStart()`, `logNextFile()`, `sdCardPresent()`). `Out` a správa souborů
zůstávají v AIRDOS, `SD.begin()` při každém zápisu zatím zůstává; měření
zápisu na SD čeká na HW (SD-01).

## Stage 04 — I2C a ovladače obvodů (2026-11-20)

Ovladače PCF85263A, BQ25628E, BQ34Z100, AT24CS64, PCA9541, SHT31 a MS5611
v `xDOS-lib` nad malým rozhraním I2C (nativní testy nad falešným I2C),
firmware je používá místo přímého `Wire` a knihoven RobTillaart; timeout
Wire a obnova sběrnice při startu, `xDOS-versions` na v3, testovací
firmware `HWTEST/`. Měřicí smyčka beze změny (disassembler), neověřeno na HW.

## Stage 03 — Výstup přes `Print` místo `String` (2026-11-20)

Veškerý text jde přes třídu `Out : Print` (SD, `Serial1`, `Serial`), bez
`String` a bez skládání řádků v paměti; formát 2.0 beze změny bajtů
(hexa a desetinná čísla stejně jako dřív `String`); na SD přes buffer 64 B.
RAM 3436 → 3334 B statické a bez haldy pro výstup, flash 31 252 → 28 740 B. Timer 3 pro
`$STOP` se čte před výpisem bloku, ne po jeho sestavení. Neověřeno na HW.

## Stage 02 — Refaktor: rozdělení do modulů (2026-11-20)

`main.cpp` a `*_impl.h` rozdělené na moduly `.h/.cpp` podle částí systému
jako v SPACEDOS04 (`measurement`, `output`, `record`, `bms_env`, `rtc`,
`power`, `usb_mode`), konstanty a piny v `config.h`. Beze změny chování, RAM i flash
na bajt stejné; jen počítadlo period `store` měněné v ISR je nově `volatile`.

## Stage 01 — Lokální build a výchozí stav (2026-11-20)

Build `airdos04` lokálně ověřený: SHT31 0.5.0 a MS5611 0.4.0 z git tagů
(v registru PlatformIO chybí), odstraněna varování překladu včetně
zdvojené definice `CHANNELS` (platila hodnota 4 z `main.cpp`). Výchozí
RAM a flash ve `STATE.md`.
