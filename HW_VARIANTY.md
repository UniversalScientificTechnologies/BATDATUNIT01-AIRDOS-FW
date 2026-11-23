# Varianty hardwaru

Stav: **realizováno** (stage 10, [STATE.md](STATE.md#varianty-hardwaru)).
Odchylky od návrhu: `hwDetect()` běží ve vstupní akci měření (po načtení
záznamů, s externím I2C), ne na začátku `setup()` — USB režim masku
nepotřebuje; `HW_BATTERY` bere výsledek `batteryDetect()`; `POWER3V3`
drží počítadlo (`analogPowerAcquire()` / `analogPowerRelease()`).
Jak firmware rozliší varianty hardwaru, na kterých běží, a jak podle nich
upraví chování.

## Varianty

| Osa | Varianty | Kde je identita |
|---|---|---|
| Zařízení | AIRDOS04, AIRDOS05 (navíc RP2040 a vysílání) | záznam v **analogové** EEPROM (0x53): `device_type` = AIRDOS, `hardware_version.device_version` = 4 / 5. RP2040 sedí na analogové desce. |
| Revize „šuplíku“ BATDATUNIT01 | A, B, C | záznam v **digitální** EEPROM (0x50), `hardware_revision` |
| Napájení | bateriová / bezbateriová | v EEPROM není; detekce za běhu (viz níže) |

Rozdíly mezi revizemi A, B, C, které by ovlivnily firmware, zatím nejsou
známé (dohledat v KiCadu, `mlab-modules/BATDATUNIT01`).

## Princip: bitová maska schopností

Kód se neptá *jaká je to verze*, ale *co kus má*. Žádné porovnávání
řetězců ani revizí v logice.

- **Jediné místo, které zjišťuje hardware:** `hwDetect()` v `setup()`.
  Projde všechny zdroje (záznamy EEPROM, default z buildu, detekce
  osazení) a naplní masku `hw_caps`. Po něm se maska už nemění.
- **Za běhu jen dotaz:** `if (hw(HW_…)) …`. Nikde jinde se hardware
  nedetekuje ani se nečte typ zařízení či revize.
- Maska se vypíše jako `#` řádek při startu (a od stage 12 do
  hlavičky), aby z dat bylo vidět, co si firmware o kusu myslí.

```cpp
enum HwCap : uint16_t {
  // from the device type in the analog record, or HW_CAPS_DEFAULT
  HW_RP2040           = 1 << 0,   // RP2040 on the analog board (AIRDOS05)
  // detected at start-up
  HW_BATTERY          = 1 << 1,   // main battery present (detectBatteryPresence())
  HW_SHT31_A          = 1 << 2,   // SHT31 answers on 0x44
  HW_SHT31_B          = 1 << 3,   // SHT31 answers on 0x45
  HW_MS5611           = 1 << 4,   // MS5611 answers on 0x77
  // source flag
  HW_CAPS_FROM_EEPROM = 1 << 15,  // HW_RP2040 comes from a valid record, not the build default
};
extern uint16_t hw_caps;          // written only by hwDetect()
void hwDetect();                  // once in setup()
inline bool hw(uint16_t cap) { return hw_caps & cap; }
```

Názvy bitů se mohou při realizaci upřesnit. Další bit se přidá, až se
objeví skutečný rozdíl v chování firmwaru (např. z revizí A/B/C), ne
preventivně.

### Zdroje bitů (`hwDetect()`)

| Bit | Zdroj |
|---|---|
| `HW_RP2040` | 1. **platný analogový záznam** (`format_version` a CRC v pořádku; záznam vyšší verze se neodmítá): odvodí se z typu zařízení (`device_type` = AIRDOS, `hardware_version.device_version` = 5) — bit na to v záznamu není. Nastaví i `HW_CAPS_FROM_EEPROM`. Převod je jedna tabulka (`switch`), jediné místo, které ví, co které zařízení má. 2. **bez platného záznamu** `HW_CAPS_DEFAULT` z buildu. |
| `HW_BATTERY` | podle napětí (`detectBatteryPresence()`, `VBAT_PRESENT_THRESHOLD_MV`); dnešní proměnná `batteryPresent` se nahradí bitem. Řídí `configCharger()` a `$BATP`. |
| `HW_SHT31_A`, `HW_SHT31_B`, `HW_MS5611` | ACK na I2C při startu. Senzory jsou za `EXT_I2C_EN` / `POWER3V3`, `hwDetect()` je musí na dobu zjišťování zapnout. Neosazený senzor → v `$ENV` `NaN`, nečte se. |

Záložní baterie RTC (rev. C, `rtc_flags.has_rtc_backup_battery`) bitem
není: žádný kód se na ni neptá, platnost času se bere z registrů RTC čipu
(`writeRtcCheck()` → `$RTCCHK` `OK` / `INIT`) stejně s baterií i bez ní.

### Selhání za běhu

Maska říká, co kus **má**, ne zda to právě funguje. Selhání za běhu se
řeší jako dnes, na místě použití, a masku nemění:

- RP2040, který neodpoví na handshake (timeout), měření nezastaví — blok
  pro RP2040 se zahodí, měří se dál, do výstupu jde hlášení; další blok
  to zkusí znovu. Čekání bez timeoutu (`WATI_FOR_RP` ve FW AIRDOS05) zmizí.
- Osazený senzor, který při čtení selže → `NaN` (od stage 12).
- Zaseknutá I2C sběrnice a chybový stav zařízení zůstávají jako dnes
  (watchdog); obecný chybový stav I2C ze SPACEDOS04 (`i2c_bus.h`) se
  zatím nepřebírá.

### `HW_RP2040` a napájení `POWER3V3`

Bit neřídí jen odesílání bloku, ale i napájení `POWER3V3`:

- AIRDOS04: `POWER3V3` napájí analogovou část; zapíná se při startu
  a `writeEnv()` ho po čtení senzorů vypíná.
- AIRDOS05: na `POWER3V3` visí RP2040. FW AIRDOS05 ho při startu vypne
  (analogovou část odpojí na 1 s, nejspíš kvůli resetu RP2040) a zapíná ho
  jen na přenos bloku (`R` → blok → `D`).
- Spínání `POWER3V3` v `writeEnv()` a v `hwDetect()` se nesmí potkat
  s přenosem do RP2040 — řeší počítadlo uživatelů (`analogPowerAcquire()`
  / `Release()` v `board`): konec bloku drží napájení od začátku předání až
  po `$ENV`/`$BATT`.

### Default podle buildu

Různé buildy mají různé defaulty, uplatní se **jen** pro `HW_RP2040` při
chybějícím nebo neplatném analogovém záznamu. Platný záznam má vždy
přednost; bity detekované při startu default neovlivňuje.

```cpp
// config.h
#ifdef AIRDOS05               // env airdos05: build_flags -DAIRDOS05
#define HW_CAPS_DEFAULT HW_RP2040
#endif

// board.h
#ifndef HW_CAPS_DEFAULT
#define HW_CAPS_DEFAULT 0     // AIRDOS04
#endif
```

Hlavička dat přizná, zda se použil default (bit `HW_CAPS_FROM_EEPROM`;
od stage 12 `#HW_CAPS,…` v hlavičce každého souboru, `eeprom` / `default`).

`HW_CAPS_BUILD` (vyřazení kódu schopnosti z buildu) se zatím nezavádí —
kód pro RP2040 je malý. Přidá se, kdyby flash nebo RAM nestačily.

## Otevřené

- Rozdíly revizí A, B, C z KiCadu.
- Obecný chybový stav I2C zařízení podle SPACEDOS04 (`i2c_bus.h`:
  stav per zařízení, `$ERROR` jen při změně, jistič zaseknuté sběrnice) —
  zatím ne.
- Doplnění AIRDOS05 do `known_devices` v `xDOS-versions` — do té doby
  analogový záznam s `device_version` 5 neodpovídá známému zařízení.
