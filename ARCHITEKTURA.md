# Architektura firmwaru

Stav: **rozpracovaný návrh** — dohodnuté body jsou označené, zbytek je
otevřený (viz [Otevřené](#otevřené)). Realizováno: vrstvy 1 a 2 (ovladače,
I2C; stage 04, [STATE.md](STATE.md#i2c-a-ovladače)) kromě modelů pro simavr
(stage 14), vrstva 3 a 4 (deska, režimy; stage 06). Cílový tvar souborů
(stage 09) v [Soubory firmwaru](#soubory-firmwaru).

Cíl: čitelný firmware rozdělený na vrstvy, ovladače obvodů použitelné
i v jiných zařízeních (SPACEDOS04 a další) a testovatelné v simavr.
Abstrakce jen tam, kde čitelnost neklesne.

## Vrstvy

| # | Vrstva | Obsah | Kam |
|---|---|---|---|
| 1 | Ovladače obvodů | jeden modul na obvod (tabulka níže), modely pro simavr | `xDOS-lib` (dohodnuto, [Umístění](#umístění-v-xdos-lib)) |
| 2 | Přístup na I2C | rozhraní pro ovladače (I2C a čekání), implementace nad `Wire` s timeoutem a obnovou sběrnice | `xDOS-lib` (dohodnuto, [I2C](#přístup-na-i2c)) |
| 3 | Deska BATDATUNIT01 | piny, napájecí větve (`POWER3V3`, `POWER5V`, `SDpower`, `EXT_I2C_EN`), detekce (`ACONNECT`, `ENUM_FTDI_USB`, VBUS, baterie), vypínání (ship mode, vybití C21 přes INTA RTC), SPI a jeho multiplexer ADC/SD (TMUX1574, `SPI_MUX_SEL`), PCA9541 v USB režimu, tlačítko, LED, bzučák | toto repo; SPI je specialita desky (dohodnuto) |
| 4 | Režimy a hlavní smyčka | start → měření / USB servisní režim (čtečka SD, USB-I2C); vypnutí tlačítkem, odpojením analogové části, ztrátou VBUS; pokračování, když vypnutí ignoruje externí napájení | toto repo |
| 5 | Měření | časovače, ISR, smyčka nad ADC, histogram, buffer událostí, bloky; určuje, co smí běžet mezi bloky | toto repo |
| 6 | Výstup — formát | zprávy xDOS v2.1, hlavička ze záznamu EEPROM | `xDOS-lib` (stage 08, ve firmwaru od stage 09) |
| 7 | Výstup — cíle | `Out : Print`, soubory na SD (číslování, střídání, hlavička v souboru), `Serial1` (FTDI nebo RP2040), FT260 (`TO_HID`), protokol R/D s RP2040 | toto repo (stage 05: `Out` a správa souborů jsou specifické pro AIRDOS — cíle `Serial1`/FT260, číslování souborů; do `xDOS-lib` až s druhým firmwarem, který je použije) |

Průřezově:

- **Čas** — RTC + záznam synchronizace v EEPROM → unixový čas, `$TIME`,
  `$RTCCHK`; převod času v `xDOS-lib`.
- **Identita a varianty** — záznamy EEPROM, `hwDetect()` a `hw_caps`
  ([HW_VARIANTY.md](HW_VARIANTY.md)), build env `airdos04` / `airdos05`.
- **Chybová politika** — watchdog (dnes 2 s a 8 s na různých místech),
  selhání karty, chybějící senzor, `$ERROR`; zatím nikde popsaná celkově.
- **Konfigurační most** z `xDOS-lib` (dosview čte a zapisuje EEPROM a RTC
  po sériové lince) — u AIRDOSu na `Serial1` v přípravku; zatím
  neplánovaný.
- **Testy** — nativní testy čisté logiky a ovladačů nad falešným I2C
  (`xDOS-lib`), modely obvodů pro simavr, celý firmware v simavr.

## Umístění v `xDOS-lib`

Dohodnuto:

```
xDOS-lib/
  src/                  pure logic (format, record, time) – native tests
  src/drivers/          chip drivers, only on the platform interface
                        (xdos_i2c.h) – native tests with a fake I2C
  src/arduino/          Arduino implementations: platform interface over
                        Wire, config bridge, EEPROM I/O
  drivers-avrsim/       simavr models of the chips (host C, outside src/,
                        never in the firmware)
  docs/datasheets/      datasheets of the chips that have a driver
```

- **Datasheety** se stahují jako PDF (dohodnuto).
- **Základ ovladačů** BQ25628 a BQ34Z100 a I2C přístupu je ze SPACEDOS04
  (`fw/atmega/lib/bms_bq`, `i2c_bus`; dohodnuto). SPACEDOS04 knihovnu
  zatím nepoužije.
- **Ovladač nezávisí na Arduinu**, jen na rozhraní platformy: I2C
  (níže) a `delayMs()` (SHT31 čeká na měření ~15 ms, MS5611 na převod až
  9 ms). Jde proto použít i s jinou implementací I2C a testovat nativně
  s falešným I2C (mapa registrů v paměti).
- **Implementace rozhraní** se vybírá linkerem: funkce deklarované
  v hlavičce, ve firmwaru implementace z `src/arduino/`, v testech
  falešná. Bez virtuálních metod — na AVR bez ceny navíc, kód zůstává
  přímočarý.
- Nativní build knihovny dnes vynechává `src/arduino/`
  (`build_src_filter = +<*> -<arduino/>`); `src/drivers/` se v něm
  překládá a testuje.

## Soubory firmwaru

Dohodnuto, realizováno ve stage 09. Méně souborů, `setup()` čitelný shora
dolů, funkce volané z jednoho místa jsou na místě volání, žádné obaly
ovladačů.

| soubor | obsah |
|---|---|
| `main.cpp` | `setup()` celý: sériové linky, I2C, piny a napájecí větve, detekce baterie, první rozhodnutí o režimu, vstupní akce měření (RTC, záznamy EEPROM z `xDOS-lib`, data hlavičky, první soubor); `loop()` s dispečerem; malé režimy vypnutí |
| `measurement.cpp/.h` | velký blok měření: časovače, ISR, smyčka, rozhodnutí na konci bloku, plánování `$ENV`/`$BATT`, výpis `$START`/`$E`/`$STOP` (buffery jsou jeho) |
| `usb_mode.cpp/.h` | velký blok USB servisního režimu: vstupní akce, smyčka, podrežimy čtečka SD / USB-I2C |
| `output.cpp/.h` | `Out`, SD karta a soubory, hlavička souboru (z `xDOS-lib`), `$TIME`, `$RTCCHK`, `$ENV`, `$BATT` |
| `board.cpp/.h` | chování desky: `batteryDetect()` a nabíječka, VBUS, vstupy pro režimy, tlačítko s odpočtem, tóny a LED, vypnutí (ship mode, vybití C21), RTC (stop-watch na sekundy, inicializace, synchronizace a unixový čas) |
| `modes.cpp/.h` | čistá pravidla přechodů (nativní testy) |
| `config.h` | piny a konstanty, typy zařízení podle env (verzi předá `scripts/version.py`) |

## Ovladače obvodů

Dohodnuto: **ovladač nabízí operace obvodu s pojmenovanými hodnotami**
(např. nastavení nabíjení, inicializace stop-watch RTC, výstup hodin na
INTA), firmware nepíše čísla registrů ani magické bajty a ovladače
neobaluje — volá je přímo a chybu ošetří tam, kde hodnotu použije.
Funkce, které nahrazují dosavadní sekvence registrů, mají nativní test,
že zapíší stejné bajty (stage 07).

| Obvod | Adresa | Poznámka |
|---|---|---|
| RTC PCF85263A | 0x51 | AIRDOS stop-watch režim, SPACEDOS04 kalendář |
| nabíječka BQ25628 | 0x6A | SPACEDOS04 má ovladač v `fw/atmega/lib/bms_bq` |
| gauge BQ34Z100 | 0x55 | totéž |
| EEPROM AT24CS64 ×2 | 0x50 / 0x58, 0x53 / 0x5B | záznam a výrobní číslo; záznam samotný (layout, CRC) je v `xDOS-lib` |
| SHT31 ×2 | 0x44, 0x45 | dnes knihovna RobTillaart → vlastní ovladač (dohodnuto) |
| MS5611 | 0x77 | dnes knihovna RobTillaart → vlastní ovladač (dohodnuto) |
| PCA9541 | 0x70 | přepínač I2C mezi ATmegou a FT260 |
| čtečka SD karty | 0x71 | typ dohledat ve schématu |

**SHT31 a MS5611 se přepíšou** nad rozhraním platformy (jednotný kód
výsledku, timeout, CRC — dnešní čtení je „optimistické“, model pro
simavr). Výpočty (vzorce z datasheetu, CRC-8 SHT31, CRC-4 PROM MS5611,
kompenzace 2. řádu MS5611) jsou čistá logika: nativní testy proti
hodnotám z datasheetu a proti výstupu knihoven RobTillaart pro stejná
surová data.

ADC a špičkový detektor na analogové desce (SPI, `CONV` / `DSET` /
`DRESET`) do knihovny nepatří — jsou jádrem měření (vrstva 5).

## Přístup na I2C

Dohodnuto: **varianta B** — ovladače nad tenkými pomocnými funkcemi bez
stavu, s podpisy, které později dovolí chybový stav jako v SPACEDOS04
(varianta C) bez změny ovladačů.

- Build flag `-DWIRE_TIMEOUT` a při startu `Wire.setWireTimeout(…, true)`
  (po timeoutu se TWI resetuje). Bez flagu MightyCore Wire timeout
  nepřekládá a zaseknutá sběrnice dnes čeká na watchdog. Flag platí pro
  celé `Wire`, chrání tedy i cizí knihovny.
- Obnova sběrnice při startu: drží-li obvod SDA dole, až 9 hodin na SCL
  a STOP (`i2cBusStart()` v SPACEDOS04).
- Rozhraní (`src/drivers/xdos_i2c.h`, implementace nad `Wire`
  v `src/arduino/`): `i2cReadReg(addr, reg, buf, n)`,
  `i2cWriteReg(addr, reg, value)`, `i2cWrite(addr, buf, n)`,
  `i2cProbe(addr)`, `delayMs(ms)`.

Pravidla, aby varianta C byla jen jiná implementace týchž funkcí:

1. Ovladače nevolají `Wire` přímo, jen pomocné funkce.
2. Funkce dostávají **I2C adresu**, ne výčet obvodů — stav ve variantě C
   se povede podle adresy (malá tabulka; EEPROM 0x50 a 0x58 jsou dva
   záznamy).
3. Funkce vrací **kód výsledku** (OK, NACK adresy, NACK dat, timeout,
   krátké čtení, chyba sběrnice), ne jen `bool`; ovladač ho porovná s OK.

Chybovou politiku ve variantě B dělá místo, které hodnotu použije:
ovladač vrátí neúspěch, `$ENV` napíše `NaN`, stavová zpráva rozhodne
o `$ERROR`. Varianta C později přidá stav podle adresy, jistič (po
timeoutu přeskočit do konce bloku) a funkce pro aplikaci
(`i2cNewBlock()`, `i2cPrintChanges(Print&)`, `i2cBusStuck()`) — ovladačů
se netýkají.

## Otevřené

- **TCA4307** (I2C buffer od TI s vlastní obnovou zaseknuté sběrnice:
  drží-li obvod SDA/SCL dole přes ~40 ms, odpojí ho a pošle hodinové
  pulzy) — podle KiCadu nejspíš mezi interní sběrnicí a konektorem
  analogové desky (`SDA_OUT`/`SCL_OUT`, `EXT_I2C_EN` na jeho EN). Pak
  externí I2C obnovuje sám a ruční obnova při startu je potřeba hlavně
  pro interní sběrnici. Ověřit ve schématu.

## Režimy a stavový automat

Realizováno ve stage 06 (`modes.*`, `board.*`, dispečer v `main.cpp`,
[STATE.md](STATE.md#režimy)). Odchylky od 1:1, všechny jen v okrajových
případech: LED po odpočtu tlačítka se obnoví už před vypnutím (dřív až po
neprovedeném vypnutí); dlouhý stisk a odpojená analogová část na konci
téhož bloku s externím napájením — vybití C21 proběhne až o blok později
(po neprovedeném vypnutí se rozpracovaný konec bloku jen dokončí); v USB
režimu proběhne vstupní akce před první kontrolou VBUS.

Dohodnuto pro stage 06: **refaktor 1:1** (dnešní chování včetně
zvláštností, změny chování až jako samostatná rozhodnutí) a **hybridní
tvar**:

- **jedna funkce na režim** `runX()`: běží, dokud se režim nemá změnit,
  a vrátí další režim; nad nimi dispečer v `loop()` (níže);
- funkce režimu ve svých rozhodovacích bodech (konec bloku, průchod USB
  smyčkou, po pokusu o vypnutí) **přečte vstupy** přes vrstvu desky,
  **sama na ně zareaguje** (vnitřní přechody, např. cvakání) a teprve pak
  zavolá **`nextMode(mode, inputs)`** — čistou funkci bez hardwaru se
  všemi pravidly přechodů (nativní testy). `nextMode()` vstupy nečte;
- **měřicí smyčka se nemění:** z `measurementRun()` se vrací jen ve větvi
  konce bloku při opuštění měření, cesta signál → ADC → histogram zůstává
  (ověřit disassemblerem).

Odpovídá běžnému členění stavového automatu (UML statecharts):
činnost ve stavu (*do activity*) = tělo `runX()`; vstupní akce (*entry
action*) = začátek `runX()` (např. tón a nastavení čtečky SD v USB
režimu); vnitřní přechod (*internal transition*) = reakce bez změny
režimu ve funkci režimu (cvakání); přechod se strážní podmínkou = 
`nextMode()`. Rozhodování odděleně od akcí s hardwarem (*functional core,
imperative shell*). Proti automatu řízenému tabulkou nejsou akce
navázané na přechody, ale ve funkcích režimů.

### Stavy

| stav | dnes |
|---|---|
| `Start` | `setup()` až po rozhodnutí měření / USB režim |
| `Measure` | `measurementRun()`; rozhoduje se na konci bloku |
| `UsbSdReader`, `UsbI2c` | `usbServiceMode()`, tlačítko je střídá |
| `PowerOff` | `powerOff()`: ship mode, 5 s čekání |
| `DischargeOff` | `powerOffWithDischarge()`: vybití C21 (1024 Hz na INTA, 3 s), pak `PowerOff` |

AIRDOS05 nový stav nepřidá — přenos do RP2040 je akce na konci bloku.

### Vstupy

Čte je vrstva desky na jednom místě:

| vstup | zdroj | čtení |
|---|---|---|
| `analogConnected` | `ACONNECT` (PA3, `EXT_DETECTION_MCU`) | GPIO |
| `usbHost` | `#ENUM_FTDI_USB` (PC5) — podle netlistu z **FT260** (DIO7), ne z FTDI: LOW = FT260 enumerovaný hostitelem; nabíječku či powerbanku nepozná. Ve firmwaru `ENUM_FT260_USB`. | GPIO |
| `button` | `BTN_USER_A` (PA6) → událost `Short` / `Long` / `Stuck` (níže) | GPIO |
| `busMine` | PCA9541 (`isBusMine()`) | I2C (strana ATmegy, dostupná vždy) |
| `externalPower` | VBUS ze stavu nabíječky (`VBUS_STAT`; ADC bez USB a s článkem pod 2,8 V neběží): **ano / ne / neznámo**; neznámo, když sběrnice není naše (drží ji FT260) — pravidla s ním zacházejí jako s „ano“ (jako dnes) | I2C |
| `batteryPresent` | detekce při startu | jednou |
| `batteryLow` | bez USB napětí z gauge pod `VBAT_LOW_MV` — při `$BATT` (30 min), na začátku měření a pod `VBAT_WATCH_MV` s `$BATT` v každém bloku (`batteryCheckLow()`); USB ho smaže | I2C, s `$BATT` |

Čtení přes I2C na konci bloku nevadí — konec bloku trvá kvůli SD desítky
až stovky ms, transakce ~0,4 ms. Je ale potřeba vědět, jestli je
sběrnice naše (`busMine`): když ji drží FT260, I2C vstupy jsou neznámo
(a v tom bloku selžou i RTC a senzory — dnes se neřeší, 1:1 zůstává).

### Tlačítko

Dnes v `powerOffByButton()` (blokuje, odpočet na LED); v automatu:

- vrstva desky: `waitButtonRelease()` blokuje s dnešním odpočtem na LED
  a vrátí událost;
- čistá funkce `classifyPress(heldMs)`: pod 3 s `Short`, 3–15 s `Long`
  (akce po puštění), přes 15 s `Stuck` (žádná akce, `#PowerOff aborted`)
  — nativní testy hranic.

V měření se tlačítko dál čte jen na konci bloku (dohodnuto, zatím).

### Přechody (1:1 podle dnešního kódu)

| ze stavu | podmínka | akce / do stavu |
|---|---|---|
| `Start` | `!analogConnected` nebo tlačítko držené | → `UsbSdReader` |
| `Start` | jinak | → `Measure` |
| `Measure` (konec bloku) | tlačítko stisknuté | `Short` → přepnout cvakání; `Long` a `externalPower != ano` → `PowerOff`, s USB odmítnuto (od stage 21); `Stuck` → nic |
| `Measure` (konec bloku) | `!analogConnected`, `externalPower == ano` (VBUS se čte jen při odpojené analogové části) | → `UsbSdReader` (od stage 18; rozpracovaný blok se nezapíše) |
| `Measure` (konec bloku) | `!analogConnected`, jinak | → `DischargeOff` |
| `Measure` (konec bloku) | `batteryLow` | → `PowerOff` (od stage 15; `$ERROR` a `#PowerOff low battery` už při zjištění) |
| `UsbSdReader` / `UsbI2c` | tlačítko | `Short` → přepnout režim; `Long` → `PowerOff` jen bez USB (`externalPower == ne`, bez hostitele), jinak odmítnuto; `Stuck` → nic (od stage 21) |
| `UsbSdReader` / `UsbI2c` | `externalPower == ne` 10× po sobě (jen když `!usbHost` a `busMine`) | analogová část zasunutá → `Halt` (restart do měření, stage 24), jinak → `DischargeOff` |
| `PowerOff` | kus po 5 s stále běží (externí napájení) | → zpět do stavu, odkud přišel |
| `DischargeOff` | analogová část zasunutá zpět (při vybíjení a těsně před ship mode) | → `Halt` (restart do měření, stage 25) |
| `DischargeOff` z USB režimu | vypnutí se neprovedlo | čeká na watchdog (2 s) → restart |

### Zvláštnosti k pozdějšímu rozhodnutí

Zůstávají v refaktoru 1:1, rozhodnou se samostatně:

1. Tlačítko se v měření čte jen na konci bloku — držet až 10 s.
2. ~~Dlouhý stisk v měření přepne i cvakání.~~ Vyřešeno ve stage 21:
   cvakání jen krátkým stiskem.
3. ~~Při externím napájení vypnutí tlačítkem nikdy nefunguje.~~ Vyřešeno ve
   stage 21: s USB se dlouhý stisk odmítne (`#PowerOff refused`, dvě
   pípnutí), bez ship mode — ten by s baterií odpojil baterii
   (`BATFET_CTRL_WVBUS`).
4. Po konci USB režimu s neprovedeným vypnutím se spoléhá na watchdog.
5. ~~Odpojená analogová část při externím napájení: vybití C21 (3 s) na
   konci každého bloku a měří se dál bez analogové části.~~ Vyřešeno ve
   stage 18: s externím napájením přechod do USB servisního režimu.
6. Připojení USB za měření nic neudělá; do USB režimu jen restartem.
7. Baterie se detekuje jen při startu.
8. Bezbateriový kus dál zapisuje `$BATT` — zda je na něm gauge osazený
   a co vrací, se ukáže na kusu (PWR-10 v [TESTY_HW.md](TESTY_HW.md)).

### Tvar v kódu (náčrt)

```cpp
enum class Mode : uint8_t { Start, Measure, UsbSdReader, UsbI2c, PowerOff, DischargeOff };
enum class Button : uint8_t { None, Short, Long, Stuck };
enum class Tristate : uint8_t { No, Yes, Unknown };

struct Inputs {
  bool analogConnected;
  bool usbHost;
  bool busMine;
  Tristate externalPower;
  bool batteryPresent;
  Button button;
};

Button classifyPress(uint32_t heldMs);           // pure
Mode nextMode(Mode current, const Inputs &in);   // pure, all rules

void loop()                                      // dispatcher
{
  static Mode mode = startMode();
  static Mode previous = mode;
  Mode next = mode;
  switch (mode)
  {
    case Mode::Measure:      next = runMeasure(); break;           // returns only when leaving
    case Mode::UsbSdReader:
    case Mode::UsbI2c:       next = runUsb(mode); break;           // entry action: tone, reader
    case Mode::DischargeOff: next = runDischargeOff(previous); break;
    case Mode::PowerOff:     next = runPowerOff(previous); break;  // previous if ignored
    default: break;
  }
  previous = mode;
  mode = next;
}

// in runMeasure(), at the end of a block (1:1 with today):
Inputs in = boardReadPins();               // GPIO: analog board, USB host, button down?
if (in.buttonDown)
{
  playClickChangeTone();                   // internal transition: clicks
  clicks = !clicks;
  in.button = waitButtonRelease();         // blocks, LED countdown -> Short / Long / Stuck
}
Mode next = nextMode(Mode::Measure, in);
if (next != Mode::Measure) return next;    // leaves the measurement
```

Přepnutí čtečka SD ↔ USB-I2C je přechod mezi dvěma stavy: `runUsb()`
se vrátí a dispečer ji zavolá s druhým režimem (vstupní akce nahradí
dnešní `UsbModeChanged`).
