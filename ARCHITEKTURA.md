# Architektura firmwaru

Stav: **rozpracovaný návrh** — dohodnuté body jsou označené, zbytek je
otevřený (viz [Otevřené](#otevřené)). Vrstvy 1 a 2 (ovladače, I2C) jsou
realizované (stage 04, [STATE.md](STATE.md#i2c-a-ovladače)) kromě modelů
pro simavr (stage 07). Podklad pro stages 04–07
v [ROADMAP.md](ROADMAP.md).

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
| 6 | Výstup — formát | zprávy xDOS v2.1, hlavička ze záznamu EEPROM | `xDOS-lib` (stage 08) |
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

## Ovladače obvodů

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

- **Režimy jako explicitní stavový automat** — návrh níže, rozebere se
  pečlivě před stage 06.
- **TCA4307** (I2C buffer od TI s vlastní obnovou zaseknuté sběrnice:
  drží-li obvod SDA/SCL dole přes ~40 ms, odpojí ho a pošle hodinové
  pulzy) — podle KiCadu nejspíš mezi interní sběrnicí a konektorem
  analogové desky (`SDA_OUT`/`SCL_OUT`, `EXT_I2C_EN` na jeho EN). Pak
  externí I2C obnovuje sám a ruční obnova při startu je potřeba hlavně
  pro interní sběrnici. Ověřit ve schématu.

## Návrh: režimy jako stavový automat

Neodsouhlaseno, rozebere se před stage 06. Dnes jsou režimy rozházené mezi `setup()`,
`PostIntegration()`, `usbServiceMode()` a `powerOffByButton()`. Dnešní
chování jako automat:

```
                 ┌──────────── start ────────────┐
                 │ analog. část odpojená         │ jinak
                 │ nebo tlačítko držené          │
                 ▼                               ▼
        ┌─────────────────┐              ┌──────────────┐
        │ USB: čtečka SD  │              │   MĚŘENÍ     │ (bloky 10 s;
        │ USB: USB-I2C    │ (tlačítko    │              │  tlačítko
        └────────┬────────┘  je střídá)  └──────┬───────┘  = cvakání)
     VBUS chybí  │  tlačítko 3 s       tlačítko │ 3 s    analog. část
     10× po sobě │                              │        odpojená
                 ▼                              ▼            │
        ┌─────────────────┐              ┌──────────────┐    │
        │ VYBITÍ C21      │─────────────▶│  VYPNUTÍ     │◀───┘ (přes vybití C21)
        │ (1024 Hz, INTA) │              │ (ship mode)  │
        └─────────────────┘              └──────┬───────┘
                                                │ po 5 s stále běží
                                                ▼ (externí napájení)
                                         návrat do předchozího režimu
```

```cpp
enum class Mode : uint8_t { Measure, UsbSdReader, UsbI2c, Discharge, PowerOff };

struct Inputs {            // read in one place (board layer)
  bool analogConnected;    // ACONNECT
  bool usbConnected;       // ENUM_FTDI_USB
  bool vbusPresent;        // charger ADC
  ButtonEvent button;      // none / short / long (3 s)
};

// Pure function: all decisions about modes in one place, native tests.
Mode nextMode(Mode current, const Inputs &in);

void loop()
{
  Inputs in = boardReadInputs();
  mode = nextMode(mode, in);
  switch (mode)
  {
    case Mode::Measure:     measureBlock(); break;   // returns after one block
    case Mode::UsbSdReader: usbSdReaderStep(); break;
    ...
  }
}
```

- Měřicí smyčka se nemění: `measureBlock()` se vrací až na konci bloku,
  automat se vyhodnocuje jen mezi bloky (tam, kde dnes `PostIntegration()`).
- `nextMode()` je čistá funkce — pravidla (VBUS 10× po sobě, ignorované
  vypnutí, odpojená analogová část) jdou testovat nativně.
- Proti: víc rozhraní (`Inputs`, `ButtonEvent`, `Mode`). Lehčí varianta je
  nechat strukturu a automat jen nakreslit (jako `TOK.md` v SPACEDOS04).
  Pro explicitní automat mluví pravidla, která přibydou s AIRDOS05.
