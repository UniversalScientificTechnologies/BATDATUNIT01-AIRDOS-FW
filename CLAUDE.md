# CLAUDE.md

Pokyny pro práci v tomto repozitáři. Dokumentace pro agenty (`CLAUDE.md`,
`STATE.md`, `CHANGELOG.md`, `ROADMAP.md`) je česky, `README.md` anglicky,
kód a komentáře v kódu anglicky.

## Co to je

Společný firmware dozimetrů **AIRDOS** postavených na desce **BATDATUNIT01**
(ATmega1284P, napájení a ukládání dat na SD kartu). Cílově jeden zdroják pro:

- **AIRDOS04** – samostatný dozimetr, data na SD kartu;
- **AIRDOS05** – totéž plus předávání dat do RP2040, který je dál zpracovává
  a vysílá.

Repo bude **submodulem** v repozitářích zařízení (`AIRDOS04`, `AIRDOS05`).
Tamní vlastní kopie firmwaru tím zaniknou.

### Odkud firmware pochází

Kód vznikl z `AIRDOS04/fw/AIRDOS04` a je **rozpracovaný refaktor**. Typy
v hlavičce se berou ze záznamů EEPROM (analogová deska definuje zařízení:
`$DOS` i `$ADC`); bez použitelného záznamu se kód hlásí jako `AIRDOS04C`
(env `airdos05`: `AIRDOS05A`), `$DIG` jako `NOTSET`. Data ve formátu xDOS
v2.1.

Související repozitáře (GitHub `UniversalScientificTechnologies`, pokud není
uvedeno jinak):

| Repo | Role pro nás |
|---|---|
| `AIRDOS04` – `fw/AIRDOS04/src/main.cpp` | Výchozí monolitický firmware, ze kterého refaktor vychází |
| `AIRDOS05` – `fw/AIRDOS05/src/main.cpp` | Kopie FW AIRDOS04 upravená pro předávání dat do RP2040 (`AIRDOS05A` / `BATDATUNIT01C` / `USTSIPIN03C`); zdroj změn pro AIRDOS05. Tamní `fw/CLAUDE.md` je zastaralý. |
| `AIRDOS05` – `fw_rp/` | Firmware RP2040 (protistrana předávání dat) |
| `xDOS-lib` | Sdílený kód xDOS dozimetrů (čistá logika testovaná na PC, výstup přes `Print`). Bude submodulem tohoto repa. Měníme ji přímo. Dnes (`9da4684`) obsahuje konfigurační most, unixový čas z RTC a záznam EEPROM s hlavičkou v2.1 — ty dva poslední ale nikdo v produkci nepoužívá a nahradí je přístup ze SPACEDOS04 (viz `ROADMAP.md`). |
| `xDOS-versions` | Layout záznamu EEPROM (`eeprom_layout.yaml`), seznam zařízení (`xDOS_devices.yaml`), generované hlavičky. Submodul tohoto repa. |
| `xDOS_doc` – `record_format.md` | Specifikace datového formátu (verze 2 a 2.1) |
| `SPACEDOS04` – `fw/` | Jiný dozimetr, ale zdroj poznatků (z `xDOS-lib` používá jen konfigurační most, záznam EEPROM a hlavičku má vlastní v `atmega/main/src/record.cpp`, linku do nRF v `nrf_link.cpp`): přechod na v2.1, hlavička z EEPROM, výstupní třída nad `Print`, rozdělení do modulů, I2C s chybovým stavem, nabíječka, SD. Aktuální stav je na větvi `SPACEDOS04_EM3_nordic_link`. Jeho ROADMAP pro nás **není** závazný. |
| `mlab-modules/BATDATUNIT01` | Hardware desky (schéma, revize) |

Plán pro AIRDOSy na BATDATUNIT01 je vlastní, v `ROADMAP.md` tohoto repa.

## Cíle (nejbližší)

1. Dokončit refaktor firmwaru.
2. Napojit `xDOS-lib` jako submodul a převzít z ní, co už je hotové.
3. Pokrýt AIRDOS05 (předávání dat do RP2040).
4. Přejít na datový formát **xDOS v2.1**.
5. Přejít na záznam EEPROM **verze 3** z `xDOS-versions` (verze 2 přidává
   metadata pro hlavičku v2.1 `$CHAN`, `$DIODE`, `$ERNG`; verze 3 typ kalibrace,
   řez pro neutrony a `detector_id`, které AIRDOS zatím nevyužívá).

Rozpad do stages je v `ROADMAP.md`, aktuální stav ve `STATE.md`.

## Struktura repa

```
AIRDOS/                 PlatformIO projekt firmwaru
  platformio.ini        prostředí airdos04, airdos05 (-DAIRDOS05),
                        bootloader_stk500v2, native (testy)
  version               verze firmwaru: MAJOR/MINOR programátor, čítače CI
  scripts/version.py    předá verzi, typ buildu a git hash do buildu
  src/config.h          typy zařízení podle env, piny, I2C adresy
  src/main.cpp          setup(): start, detekce, hlavička, spuštění měření
  src/*.h, src/*.cpp    moduly, přehled ve STATE.md
  OUTPUT_FORMAT.md      výstup AIRDOS ve formátu xDOS v2.1 (co je specifické)
boards/batdatunit01c.json   definice desky pro PlatformIO
scripts/upload_bootloader.py  vypálení bootloaderu a fuses (STK500v2)
HWTEST/                 testovací firmware ovladačů pro HW (samostatný PlatformIO
                        projekt, piny z AIRDOS/src/config.h)
xDOS-lib/               submodul: ovladače obvodů (src/drivers/), později
                        záznam EEPROM a hlavička v2.1
xDOS-versions/          submodul: layout záznamu EEPROM (eeprom_layout.h)
build/                  .hex z CI, <name>.hex (commituje bot)
build_matrix.yaml       co CI staví (projekt, env, jméno hexu)
.github/workflows/      build, prerelease (Beta), release
```

## Hardware a toolchain

- MCU ATmega1284P, externí krystal 8 MHz (128 kB flash, 16 kB RAM).
- Core MightyCore 3.0.2 (`framework-arduino-avr-mightycore`), platforma
  `atmelavr` 5.1.0 (verze napevno v `platformio.ini`).
- Bootloader Urboot na UART1, upload 57600 Bd. Debug výstup na Serial1 115200 Bd.
- Sériové linky:
  - **UART1 (`Serial1`)** — jedna linka pro tři věci: programování
    (bootloader), výpis přes USB převodník FTDI (FT231X) a u AIRDOS05
    linka do RP2040. RP2040 tedy slyší všechno, co jde na `Serial1`.
    Šuplík BATDATUNIT01 je buď v analogové části AIRDOS05 (na `Serial1`
    je RP2040, ten může data poslat dál na své USB), nebo v přípravku
    (na `Serial1` je sériová linka přes FTDI) — nikdy obojí, o RX1 se
    nepřetahují.
  - **UART0 (`Serial`)** — do FT260 (USB-HID most, umí i USB-I2C pro
    servisní režim), handshake přes RTS (PA5). Z PC se čte jen přes
    knihovnu pro FT260 (HID), ne jako běžný sériový port. Ve firmwaru cíl
    `TO_HID`.
- Knihovny: `xDOS-lib` a `xDOS-versions` (submoduly, `lib_deps =
  symlink://…`) a kopie knihovny SD z MightyCore v `AIRDOS/lib/SD`
  (přidané `SD.listDir()`, popis v `README.airdos`; PlatformIO ji bere
  místo knihovny frameworku); I2C výhradně přes ovladače `xDOS-lib`, build s
  `-DWIRE_TIMEOUT`. Dřívější SHT31 a MS5611 (RobTillaart) nahradily vlastní
  ovladače se stejnými výpočty.
- Na I2C: gauge BQ34Z100, digitální EEPROM (záznam 0x50, SN 0x58),
  analogová EEPROM (záznam 0x53, SN 0x5B), SHT31, MS5611, SD čtečka (0x71).

## Build a nahrání

```bash
git submodule update --init       # xDOS-lib, xDOS-versions; bez nich build neprojde
cd AIRDOS
pio run                                               # build (env airdos04)
pio run -t upload --upload-port /dev/ttyUSB0          # nahrání přes bootloader
pio run -e bootloader_stk500v2 -t upload --upload-port /dev/ttyUSB0  # bootloader + fuses
```

Testy: `cd AIRDOS && pio test -e native` (čistá logika tohoto repa,
dnes pravidla režimů `modes.cpp`) a čistý překlad `airdos04`, `airdos05`,
`bootloader_stk500v2` a `HWTEST`; workflow lint `actionlint`
(`pip3 install actionlint-py`). Čistá logika a ovladače v `xDOS-lib` se
testují tam (`pio test -e native`, ovladače nad falešným I2C). Ovladače na kusu:
`cd HWTEST && pio run -t upload --upload-port /dev/serial/by-id/…`, výpis
na `Serial1`. Build `airdos04` je čistý, bez varování
(ověřeno lokálně s PlatformIO Core 6.1.19); varování překladu se nenechávají.

## CI a verze

- Verze firmwaru `MAJOR.MINOR.RELEASE-{User,CIBuild,Beta<n>,Release}`
  (od 3.0) **nesouvisí** s verzí datového formátu (v2.1). Vše
  v `AIRDOS/version`: `MAJOR`/`MINOR` mění programátor, `RELEASE` (číslo
  příštího releasu), `BETA` a `COUNTED_FOR` vede CI. Popis v `README.md`
  („Versions and CI“) a ve `scripts/version.py`.
- Git hash v `$DOS` je poslední commit, který měnil firmware (ne
  dokumentace, skripty, `version`), `-dirty`, bez gitu `nogit`. Lokální
  build nepotřebuje tagy.
- Workflow: `build_fw.yml` (push, PR; na výchozí větvi commitne hexy, jen
  když se změnily), ručně `create_prerelease.yml` (Beta) a
  `create_release.yml` (Release) — čítače, tag, GitHub release. Commity
  `ustbot` „…, extended build“ jsou od CI.
- Submoduly mají **relativní URL** (`../xDOS-versions`, plánovaně
  `../xDOS-lib`), řídí se tedy tím, odkud je naklonované toto repo.

## Konvence

- Kód cílí na malou RAM: žádná dynamická alokace v nových částech, žádný
  `String`. Text jde přes `Print&` (třída `Out` v `output.h` s cíli
  `TO_SD`/`TO_USB`/`TO_HID`, stejně jako `xDOS-lib`), řádky se nesestavují
  v paměti; konstantní texty přes `F()`.
- Layout EEPROM se bere jen z `xDOS-versions`, nikdy se nedefinuje znovu.
  Pole se v layoutu jen přidávají a CRC pokrývá délku danou `format_version`.
  Firmware proto musí počítat se záznamem vyšší verze, než zná.
- Logika, která nepotřebuje hardware, patří spíš do `xDOS-lib` než sem.
  Čistá logika specifická pro AIRDOS (např. `modes.cpp`) je bez Arduino
  hlaviček a testuje se v prostředí `native` (`build_src_filter` jen na ni).
- Stav patří modulu (`static`), ven jen funkce; žádné `extern` mezi
  moduly. Měřicí smyčka a ISR se nesmí zpomalit — po změně v
  `measurement.cpp` porovnat disassembler cesty signál → ADC → histogram.
- Režimy: každý má funkci, která vrací další režim; pravidla přechodů jen
  v `nextMode()` (ARCHITEKTURA.md).

## Otevřené otázky

- **Testy na HW**: seznam a stav v [TESTY_HW.md](TESTY_HW.md).
- **Architektura** (vrstvy, ovladače v `xDOS-lib`, I2C): rozpracovaný návrh
  v [ARCHITEKTURA.md](ARCHITEKTURA.md).
- **Varianty hardwaru** (AIRDOS04/05, revize BATDATUNIT01 A/B/C,
  bateriová/bezbateriová): dohodnutá maska schopností (zatím jen
  `HW_RP2040`, default podle buildu) a otevřené body (revize A/B/C)
  v [HW_VARIANTY.md](HW_VARIANTY.md).

## Lokální prostředí (jen tento počítač)

Platí pro vývojový virtuální PC, ne pro repo jako takové.

- Repa jsou naklonovaná vedle sebe v `~/TF/` (`../AIRDOS04`, `../AIRDOS05`,
  `../SPACEDOS04`, `../xDOS-lib`, `../xDOS-versions`, `../xDOS_doc`,
  `../BATDATUNIT01`, …).
- Vše se posílá přes **vetrak** (hostitel tohoto virtuálního PC). Na něm je
  nastavené spojení na GitHub a probíhají tam kontroly před pushem na GitHub.
  `origin` = `slimon@vetrak:/home/slimon/TF/<repo>`, takže se submoduly berou
  z vetraku. Stav na vetraku a na GitHubu se může lišit.
- Výjimka: pracovní kopie `BATDATUNIT01-AIRDOS-FW-2` je klon sousedního
  `../BATDATUNIT01-AIRDOS-FW` (jeho `origin` je vetrak). Relativní URL
  submodulů tu proto vedou na lokální `~/TF/xDOS-versions` (a `~/TF/xDOS-lib`)
  — co v nich není, submodul nenajde.
- Z virtuálního PC nejde SSH na vetrak bez hesla; fetch a push dělá uživatel.
- `xDOS-versions`: verze 3 záznamu EEPROM je zatím jen na větvi
  `eeprom-format-v3` (`9593cf5`), `master` se neposouvá; sloučení do
  `master` proběhne PR přes kolegu. Submodul je na špičce této větve
  (nad `9593cf5` AIRDOS05A v `known_devices` a kalendářové RTC v README;
  push dělá uživatel). V lokálním `~/TF/xDOS-versions` je
  `eeprom-format-v3` lokální větev, stažená ze submodulu
  `../SPACEDOS04/fw/lib/xDOS-versions` (z vetraku nejde bez hesla). Od
  stage 08 je `~/TF/xDOS-versions` přepnutý na ni (dřív `spacedos04-revision-z`, ta je jejím předkem) —
  nativní testy `~/TF/xDOS-lib` berou layout odtud a knihovna cílí na
  verzi 3.
- `xDOS-lib`: ovladače jsou na lokální větvi `drivers` v `~/TF/xDOS-lib`
  (submodul na ní ukazuje); na vetrak a GitHub ji pushuje uživatel — bez
  ní se submodul jinde (CI) nenaklonuje.
- Lokální checkouty nemusí být na relevantní větvi: `../SPACEDOS04` je na
  `SPACEDOS04A`, ne na `SPACEDOS04_EM3_nordic_link`; `../AIRDOS04` na
  `AIRDOS04C-pio`, `../AIRDOS05` na `AIRDOS05A`.
