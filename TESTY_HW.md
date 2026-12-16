# Testy na HW

Seznam ověření na kusu, která se nahromadila a čekají na hardware.
Postup a automatizace se upřesní, až bude HW k dispozici. Výsledek se
zapisuje do sloupce **Stav**: `—` neověřeno, `OK (kus, datum)`, nebo
`chyba (kus, datum)` s odkazem na popis. Stres testy SD karty a napájení
běží zvlášť a sem nepatří.

Firmware: `AIRDOS` = měřicí firmware (`AIRDOS/`), `HWTEST` = test ovladačů
(`HWTEST/`), `starý` = stav před stage 01 (`51bd620`).

## Postup

Od nejmenšího celku k celku, aby šlo poznat, jestli chyba je v ovladači,
nebo v logice firmwaru:

1. **`HWTEST` v samotném šuplíku** (bez analogové desky): I2C-01 jen
   s interními adresami, I2C-02, I2C-07, příkazy CMD-xx.
2. **`HWTEST` v AIRDOS04:** I2C-01 až I2C-04, příkazy CMD-xx s článkem
   (nabíjení).
3. **`AIRDOS` proti `starý`** na stejném kusu a kartě (OUT-02, ručně), pak
   OUT-xx, SD-xx.
4. **Režimy a napájení:** PWR-xx.

Nahrávat vždy přes `/dev/serial/by-id/…` toho kusu (CLAUDE.md, lokální
prostředí). `HWTEST` vypisuje na `Serial1` (115200 Bd) každé 2 s celý
přehled; příkazy jsou jeden znak na `Serial1` (`?` nápověda), popis
v hlavičce `HWTEST/src/main.cpp`.

## Ovladače a I2C (stage 04)

| ID | Co ověřuje | Firmware | Očekává se | Stav |
|---|---|---|---|---|
| I2C-01 | sken I2C | `HWTEST` | nalezené všechny obvody: 0x44, 0x45, 0x50, 0x51, 0x53, 0x55, 0x58, 0x5B, 0x6A, 0x70, 0x71, 0x77 | — |
| I2C-02 | každý obvod přes svůj ovladač | `HWTEST` | `OK` a rozumné hodnoty (čas RTC běží, napětí, teploty, jména a výrobní čísla z EEPROM) | — |
| I2C-03 | CRC PROM MS5611 | `HWTEST` | `prom_crc=OK`; pak CRC ve firmwaru vynucovat | — |
| I2C-04 | CRC SHT31 | `HWTEST` | `OK`, ne `CRC` | — |
| I2C-05 | zaseknutá sběrnice za běhu (SDA na GND) | `AIRDOS` | timeout místo zamrznutí, po uvolnění se měří dál | — |
| I2C-06 | start se zaseknutou sběrnicí | `AIRDOS` | `#I2C bus stuck` nebo obnova a normální start | — |
| I2C-07 | odpojená analogová deska (externí I2C za TCA4307) | `HWTEST` | interní obvody `OK`, externí `NACK_ADDR`, nic nezamrzne | — |
| I2C-08 | umístění TCA4307 | — (schéma) | potvrdit, že odděluje externí I2C s `EXT_I2C_EN` na EN | — |

## Příkazy `HWTEST` (stage 14)

Stejné operace ovladačů a hodnoty jako firmware `AIRDOS`, bez stavového
automatu.

| ID | Co ověřuje | Příkaz | Očekává se | Stav |
|---|---|---|---|---|
| CMD-01 | nastavení nabíječky s nabíjením | `c` | `#CMD_SETUP_CHARGING,OK`; v `#CHG_REGS` `ichg_ma=440`, `0x02=0x160`, `iprechg_ma=150`, `0x10=0x78`, `0x14=0x26`, `0x15=0x19`, `0x16=0xA0`, `0x17=0x56`, `0x18=0x00`, `0x19=0x01`, `0x1A=0xBF`, `0x26=0x8C` | OK (šuplík, 5 článků, 2026-11-25): vše podle očekávání; pack na 2,64 V nabíjí předběžně 144 mA (`ibat_ma`), bez chyb |
| CMD-02 | nastavení nabíječky bez nabíjení | `d` | totéž s `0x15=0x99`, `0x16=0x00` | — |
| CMD-03 | detekce baterie | `v` | s článkem `vbat_mv` jako napětí článku a `battery=1`; bez článku pod 1500 mV a `battery=0`; `external_power` podle USB | — |
| CMD-04 | nabíjení | `c`, pak `n` | s USB a nevybitým článkem `chg_stat=1` nebo `2`, `ibat_ma` kladný a nejvýš ~440, `fault=0x00`; gauge proud se stejným znaménkem; po `d` `chg_stat=0`, `ibat_ma=0` | — |
| CMD-05 | nastavení RTC | `t` | `#CMD_RTC_INIT,OK`, `mode=OK`; čas v přehledu běží dál (bez resetu); varování o synchronizaci jen když RTC předtím neběželo jako stopky | — |
| CMD-06 | ship mode | `s` | na baterii se kus vypne; s USB napájením `,still running` | — |
| CMD-07 | konfigurace gauge | `g` | `#CMD_GAUGE_CFG,OK,device=0x100,…,was_sealed=<0|1>,sealed_again`; šuplík 24. 11.: 8700 mAh, 32000 mWh, chem 0x2059, qmax 1000, terminate 3000, 10,123 mΩ (někdo nastavoval) | OK (šuplík, 2026-11-24) |
| CMD-08 | zápis konfigurace gauge (jednou na kus, článek nad 2,9 V) | `W`, `Y` | `#CMD_GAUGE_WRITE,OK,done`, pak `g`: 17500 mAh, energy 32767, qmax 17500, terminate 2500, ~10 mΩ, divider 5000, VOLTSEL=0, TEMPS=1, 1 článek, chem beze změny, zamčený; pod 2,9 V nic nezapsáno | OK (šuplík s jedním článkem 3,93 V, 2026-11-25): 17500/32767/qmax 17500/2500 mV/10,000 mΩ, chem 0x2059, `was_sealed=1`; v `#GAUGE` plná kapacita 17106 mAh |
| CMD-09 | Impedance Track | `i` | `OK`; update status 0x04 v `g` | — |
| GAUGE-01 | gauge po nastavení ve firmwaru | `AIRDOS` | `$BATT` plná kapacita kolem 17500 mAh (před `W` kolem 940) | — |

## Výstup (stages 02–04)

| ID | Co ověřuje | Firmware | Očekává se | Stav |
|---|---|---|---|---|
| OUT-01 | start, hlavička, bloky, `$ENV`, `$BATT` | `AIRDOS` | běží jako dřív, soubory na kartě | — |
| OUT-02 | výstup proti dřívějšímu firmwaru (stejný kus a karta) | `AIRDOS`, `starý` | bloky, `$ENV`, `$BATT`, `$TIME`, `$RTCCHK` shodné až na časové hodnoty; hlavička ve v2.1 (od stage 09) | — |
| OUT-03 | střídání souborů (`count > MAX_MEASUREMENTS`) | `AIRDOS` | nový soubor s hlavičkou, `$FSEQ` +1 | — |
| OUT-05 | hlavička dalších souborů čtená z EEPROM (stage 27) | `AIRDOS` s dočasně malým `MAX_MEASUREMENTS` | druhý a další soubor jednoho sezení má stejnou hlavičku jako první (`$DOS`, `$DIG`, `$ADC`, jména, `$CALIB`), žádné nové `$ERROR`; na AIRDOS04 i AIRDOS05, tam předávání bloků dál funguje | — |
| OUT-04 | bez karty | `AIRDOS` | blok na FT260 (čte se HID knihovnou, bez bajtu 0) a na `Serial1` jednou | — |

## Zápis na SD

| ID | Co ověřuje | Firmware | Očekává se | Stav |
|---|---|---|---|---|
| SD-01 | doba zápisu bloku (mrtvá doba mezi bloky) pro `SD_BUFFER_SIZE` 64 / 128 / 512 B a pro `starý` | `AIRDOS` | podklad pro volbu bufferu a pro soubor otevřený mezi bloky | — |
| SD-02 | vytažení a vrácení karty za běhu | `AIRDOS` | po vytažení `#SD false`, tři hluboké tóny, opakování po 5 min; po vrácení do 5 min `#SD ok`, tón a nový soubor s hlavičkou (stage 22) | — |
| SD-03 | skutečné vypínání karty a jedno zapnutí na konci bloku (stage 19) | `AIRDOS` | bloky, `$ENV`, `$BATT` na kartě jako dřív, žádné `#SD … false`; perioda bloků (rozdíl časů v `$STOP`) jako dřív, ~10,72 s; karta mezi bloky bez napětí (měření na kartě, cíl 0 V místo ~1,8 V) | — |
| SD-04 | soubory ve složkách, datum (stage 22) | `AIRDOS` | prázdná karta: `00/0001.TXT`; další start pokračuje za nejvyšším číslem; přechod `00/0099.TXT` → `01/0100.TXT` (např. zkopírovat na kartu `00/0099.TXT`); v PC datum vytvoření a změny = čas UTC z RTC (bez synchronizace 2000-01-01) | soubory s datem na kartě (2026-12-04, uživatel); přechod 0099 → 0100 a `#FILES` neověřeny |
| SD-05 | start bez karty (stage 22) | `AIRDOS` | po zapínacím tónu tři hluboké tóny, `#SD init false`, měří dál; po 5 min tóny znovu; vložená karta → `#SD ok`, nový soubor | tóny při startu bez karty OK (2026-12-04, uživatel); obnova po vložení karty neověřena |
| SD-06 | plná karta (stage 22) | `AIRDOS` | malá karta zaplněná soubory, nebo `99/9999.TXT` na kartě: `#SD write failed` nebo `#No available File`, tři hluboké tóny po 5 min, měří dál | — |
| SD-07 | LED (stage 24) | `AIRDOS` | měření s kartou: zelená při zápisu, oranžová ne, červená ne; bez karty: červená trvale; cvakání bliká zelenou; USB režim: oranžová trvale, zelená v režimu čtečky, červená při I2C z PC | — |
| SD-08 | skoro plná karta FAT32 s mnoha soubory: založení souboru a zápis bloku | `AIRDOS` | karta 908 MB s klastry 4 kB, `00`–`98` po 100 souborech, výplň, volno až na konci FAT (za 1773 sektory): nový soubor, žádný restart watchdogem, perioda bloků ~10,72 s | **CHYBA** (2026-12-16, 3.0.1-Beta3, FIK-9 v AIRDOS05): po `#Filename,99/9900.TXT` restart watchdogem po ~8 s, pořád dokola, neměří; hledání čísla souboru je v pořádku (< 1 s). **OK se stage 29** (2026-12-16, FIK-9 v AIRDOS05): `#ALLOC,13361`, složka `99` i soubor založeny, 4 bloky po 10,7 s, bez restartu; založení dalšího souboru za měření neověřeno |
| SD-09 | jméno složky obsazené souborem (stage 29) | `AIRDOS` | nejvyšší soubor `NN/NN99.TXT` a místo další složky prázdný soubor toho jména: po `#Filename` druhé `#Filename` s další složkou, měří; totéž pro `99` = plná karta (`#SD false`, tóny) | — |
| PWR-20 | z USB režimu do měření (stage 24) | `AIRDOS` | USB servisní režim, zasunout do analogové části, odpojit USB: `#USB gone, analog part in: restart …`, restart a měření **se zápisem na kartu** (nový soubor s bloky, žádné `#SD … false`; stage 25); bez analogové části vypnutí jako dřív | ze čtečky do měření OK (2026-12-16, šuplík FIK-9 v AIRDOS05, `e0b4081`): `#USB gone …`, restart watchdogem, nový soubor `00/0014.TXT`, dva bloky bez chyby karty (linka; obsah karty nekontrolován); vypnutí bez analogové části neověřeno |
| PWR-21 | zasunutí během vypínání (stage 25) | `AIRDOS` | USB servisní režim, odpojit USB a zasunout do analogové části hned, po 1, 2, 3 a 5 s; totéž vytažením za měření bez USB: buď `#PowerOff cancelled …` a restart, nebo vypnutí a zapnutí zasunutím — vždy měří a píše nový soubor; nechat nezasunutý: vypne se (bez falešného `cancelled`) | — |

## Napájení a režimy

| ID | Co ověřuje | Firmware | Očekává se | Stav |
|---|---|---|---|---|
| PWR-01 | vypnutí tlačítkem (podržet 3 s a pustit) | `AIRDOS` | ship mode, kus vypnutý | — |
| PWR-02 | vypnutí tlačítkem při externím napájení | `AIRDOS` | `#PowerOff ignored …`, měří se dál | — |
| PWR-03 | zaseknuté tlačítko (přes 15 s) | `AIRDOS` | `#PowerOff aborted …`, nevypne se | — |
| PWR-19 | tlačítko (stage 21): tiknutí, dlouhý stisk s USB, s baterií a bez | `AIRDOS` | po zachycení stisku tiknutí a LED; krátký stisk (pustit po tiknutí) přepne cvakání s tónem; dlouhý s USB: při 3 s dvě pípnutí a `#PowerOff refused (external power present)`, měří dál i za držení, s baterií nabíjí dál (`$CHG` beze změny); dlouhý bez USB: odpočet a vypnutí | — |
| PWR-04 | odpojení analogové části za měření bez USB | `AIRDOS` | vybití C21 a vypnutí | — |
| PWR-17 | vytažení z analogové části za měření s USB (stage 18) | `AIRDOS` | tón USB režimu, karta jako disk (čtečka SD), žádné pípání a vybíjení v každém bloku; po odpojení USB vybití C21 a vypnutí (na baterii) | přechod a karta jako disk OK (šuplík v AIRDOS05, 2026-12-04; karta viditelná až po skutečném vypnutí karty s CS do 0); vypnutí po odpojení USB neověřeno |
| PWR-18 | logování nabíjení `$CHG` (stage 20) | `AIRDOS` | na začátku `$CHG,0,…`; připojení USB za měření → `$CHG,…,1,1,0x00` a `$BATT` s kladným proudem; odpojení → `$CHG,…,0,0,0x00` a `$BATT`; při nabíjení přechod `chg_stat` 1 → 2 → 0 | připojení a odpojení OK (šuplík FIK-9, BATDATUNIT01B v AIRDOS05, 2026-12-04): `$CHG,9,…,1,1,0x00` + `$BATT`, `$CHG,21,…,0,0,0x00` + `$BATT`; pak bez USB `$BATT` v každém bloku 2651 → 2499 mV, `$ERROR,battery low 2499 mV`, vypnutí; průběh nabíjení 1 → 2 → 0 a `$CHG,0` na kartě neověřeny |
| PWR-05 | USB režim: čtečka SD a přepnutí na USB-I2C tlačítkem | `AIRDOS` | karta jako disk / I2C přes FT260 | — |
| PWR-06 | USB režim: odpojení VBUS | `AIRDOS` | vypnutí po 10 kontrolách | — |
| PWR-07 | kus s baterií a bez baterie | `AIRDOS` | `$BATP` podle detekce, nabíječka podle toho | — |
| PWR-08 | nabíječka, nabíjecí proud ICHG | `HWTEST` (CMD-01, CMD-04) / `AIRDOS` | ICHG po nastavení = 440 mA (`0x02=0x160`) | dřív chyba (šuplík, 2026-11-25): zápis jen dolního bajtu 0x60 čip ignoroval, ICHG zůstal 320 mA; po opravě (16bitový zápis) OK: `ichg_ma=440`, `0x02=0x160` |
| PWR-09 | watchdogy kolem I2C po zavedení timeoutu Wire | `AIRDOS` | podklad pro zjednodušení (stage 06) | — |
| PWR-10 | bezbateriový kus: gauge osazený? co vrací `$BATT` | `HWTEST`, `AIRDOS` | rozhodnout, zda `$BATT` zapisovat | — |
| PWR-12 | start z článku bez USB (i hluboce vybitého, pod 2,8 V), USB připojit později | `AIRDOS` | `#BATTERY,…,1,…` a `$BATP,1` i bez změřeného napětí; po připojení USB nabíjí (`CHG_STAT` v HWTEST `n` po restartu, nebo proud v `$BATT`) | OK (šuplík v AIRDOS05, 2026-11-24): `#BATTERY,0,1,5,…,vbus_stat=0`, po připojení USB nabíjí |
| PWR-13 | start s USB: s článkem a bez článku | `AIRDOS` | s článkem `#BATTERY,<mV>,1,0,…`, nabíjí; bez článku `…,0,0,…`, nenabíjí | — |
| PWR-14 | vypnutí při vybitém článku (stage 15; tehdy mez 2,7 V, dnes 2,5 V) | `AIRDOS` | bez USB s článkem pod mezí (gauge): po startu `$ERROR,battery low …` na kartě, `#PowerOff low battery`, po 1. bloku vypnuto; s USB se nevypne; dočasně vyšší `VBAT_LOW_MV` pro test s nabitým článkem | OK (šuplík v AIRDOS05, 2026-11-24): článek 2439 mV, soubor s hlavičkou a `$ERROR,battery low 2439 mV …`, bez bloku, kus vypnutý; s USB neověřeno |
| PWR-15 | mez 2,5 V a kontrola v každém bloku pod 2,8 V; `$BATP` z gauge bez USB | `AIRDOS` | bez USB s článkem 2,5–2,8 V: `$BATP,1,<mV gauge>`, měří, vypne se při poklesu pod 2,5 V do ~10 s; po vypnutí naběhne znovu z článku (nad 2,4 V) | OK (šuplík v AIRDOS05, 2026-11-24): `#BATTERY,2537,1,5,…`, `$BATP,1,2537`, 28 bloků, `$ERROR,battery low 2499 mV …`, vypnuto; nový start z článku po vypnutí neověřen |
| PWR-16 | `$BATT` v každém bloku bez USB pod 2,8 V | `AIRDOS` | bez USB s článkem 2,5–2,8 V: `$BATT` za každým blokem (napětí klesá), s USB zpět po 30 min | OK (šuplík v AIRDOS05, 2026-11-24): 30× `$BATT` 2548 → 2499 mV, −51 až −57 mA, pak `$ERROR` a vypnutí; návrat na 30 min s USB neověřen |
| PWR-11 | sběrnice u FT260 (USB-I2C z PC) za měření | `AIRDOS` | jak se chová konec bloku (RTC, senzory, vstupy) | — |

## Později

| ID | Co ověřuje | Firmware | Očekává se | Stav |
|---|---|---|---|---|
| HW-01 | `hw_caps` na AIRDOS04 a AIRDOS05, s platným i prázdným záznamem (stage 10) | `AIRDOS` | bity podle [HW_VARIANTY.md](HW_VARIANTY.md) | — |
| RP-01 | linka do RP2040: R → blok → D, s `fw_rp` | `AIRDOS` (env `airdos05`), `AIRDOS05/fw_rp` | BLE advertising s počtem z bloku; blok na `Serial1` jednou v okně; doba startu RP2040 do `R` a do `D` (podklad pro `RP_READY_TIMEOUT_MS`, `RP_DONE_TIMEOUT_MS`); mrtvá doba mezi bloky s RP2040 a bez něj | — |
| RP-02 | RP2040 neodpovídá (odpojený, bez `fw_rp`) | `AIRDOS` (env `airdos05`) | měření běží, `$ERROR,RP2040 not responding …` jednou, pokus po 6 blocích, po připojení `#RP2040_OK` | — |
| RP-03 | `$ENV` v bloku s RP2040 | `AIRDOS` (env `airdos05`) | RP2040 se nespustí dvakrát, senzory čtené, `fw_rp` ignoruje `$ENV` a `#` řádky | — |
| V21-01 | formát v2.1 v dosview a parser `$E`/`$STOP` v `fw_rp` | `AIRDOS` | soubor se načte, dávka v `fw_rp` jako dřív; `$TIME` (epocha) a `$RTCCHK` v každém souboru, `NaN` v `$ENV` | — |
