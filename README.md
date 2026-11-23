# AIRDOS firmware for BATDATUNIT01

Common firmware of the **AIRDOS04** and **AIRDOS05** dosimeters built on the
**BATDATUNIT01** board (ATmega1284P, battery management, SD card). AIRDOS05
additionally hands every measurement block over to its RP2040.

The output is the xDOS data format **VERSION_2.1**; what is specific to
AIRDOS is in [AIRDOS/OUTPUT_FORMAT.md](AIRDOS/OUTPUT_FORMAT.md).

| Directory | |
|---|---|
| `AIRDOS/` | the firmware (PlatformIO project) |
| `HWTEST/` | test firmware of the chip drivers for a unit (no measurement) |
| `xDOS-lib/`, `xDOS-versions/` | git submodules: shared xDOS code and chip drivers, EEPROM record layout |
| `boards/` | PlatformIO board definition |
| `build/` | hexes built by the CI (committed by the bot) |

## Hardware and toolchain

- MCU ATmega1284P, external 8 MHz crystal
- Core MightyCore 3.0.2, platform `atmelavr` 5.1.0 (fixed in `platformio.ini`)
- Bootloader **Urboot** on UART1, autobaud, upload at 57600 Bd
- Debug output on UART1 (`Serial1`), 115200 Bd

## Build

[PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html)
(tested with 6.1.19) and the submodules:

```bash
git submodule update --init
cd AIRDOS
pio run -e airdos04        # AIRDOS04 (default env)
pio run -e airdos05        # AIRDOS05
pio test -e native         # tests of the pure logic on the PC
```

The hex is `AIRDOS/.pio/build/<env>/firmware.hex`.

| Env | |
|---|---|
| `airdos04` | AIRDOS04 |
| `airdos05` | AIRDOS05: header types `AIRDOS05A` / `BATDATUNIT01C` / `USTSIPIN03C`; without a valid analog board record the unit is taken as one with the RP2040 |
| `bootloader_stk500v2` | the same firmware as `airdos04`; its upload burns the bootloader and the fuses |
| `native` | tests (`pio test -e native`) |

Both units run the same code: what a unit has (RP2040, battery, sensors) is
detected at start-up, the env only gives the defaults for a unit without a
valid record.

## Upload

Through the bootloader (UART1):

```bash
cd AIRDOS
pio run -e airdos04 -t upload --upload-port /dev/ttyUSB0
```

or with avrdude and a hex from `build/` or from a release:

```bash
avrdude -v -patmega1284p -carduino -P/dev/ttyUSB0 -b57600 -D -Uflash:w:build/airdos04.hex:i
```

Bootloader and fuses with an STK500v2 programmer (the SD card must be out
of the reader):

```bash
pio run -e bootloader_stk500v2 -t upload --upload-port /dev/ttyUSB0
```

Driver test on a unit (output on UART1):

```bash
cd HWTEST
pio run -t upload --upload-port /dev/ttyUSB0
pio device monitor --port /dev/ttyUSB0
```

## Versions and CI

The firmware version is `MAJOR.MINOR.RELEASE-<type>`, e.g. `3.0.2-Beta1`,
in the `$DOS` line of every file. It is not the version of the data format.

| `<type>` | Built by |
|---|---|
| `User` | a local build |
| `CIBuild` | the CI on a push or a pull request |
| `Beta<n>` | the workflow *Create AIRDOS FW Pre-Release (Beta)*, the n-th beta of the release |
| `Release` | the workflow *Create AIRDOS FW Release* |

`RELEASE` is the number of the **next** release: after release 3.0.2
everything is built as 3.0.3 until 3.0.3 is released.

All numbers are in [AIRDOS/version](AIRDOS/version):

```
MAJOR        3     # programmer
MINOR        0     # programmer
RELEASE      2     # CI: number of the next release
BETA         1     # CI: betas of the next release so far
COUNTED_FOR  3.0   # CI: MAJOR.MINOR the counters belong to
```

- **MAJOR, MINOR** are changed by the programmer, in this file only.
- **RELEASE, BETA** are moved on by the Beta and Release workflows. When
  MAJOR.MINOR differs from `COUNTED_FOR`, the counters start again
  (`RELEASE` 1, `BETA` 0); a local build already counts so, the CI writes it
  into the file.

`AIRDOS/scripts/version.py` (PlatformIO extra script) reads the file and
passes the version, the build type (environment variable
`AIRDOS_BUILD_TYPE`, `User` without it) and the git hash to the build. The
hash is the last commit that changed the firmware (the project, the
submodules, the board definition; not the documentation, the scripts or
the version file), with `-dirty` for uncommitted changes and `nogit`
without git. A local build needs nothing but the checkout.

GitHub Actions (`.github/workflows/`, what is built: `build_matrix.yaml`):

| Workflow | When | Result |
|---|---|---|
| `build_fw.yml` | push, pull request, by hand | native tests, hexes of `airdos04`, `airdos05`, `hwtest`; on the default branch a bot commit of `build/<name>.hex` when they changed (and of `AIRDOS/version` after a new MAJOR.MINOR) |
| `create_prerelease.yml` | by hand, default branch | Beta build, `BETA` + 1, tag `AIRDOS-3.0.2-BETA1`, GitHub prerelease with the hexes |
| `create_release.yml` | by hand, default branch | Release build, `RELEASE` + 1, `BETA` 0, tag `AIRDOS-3.0.2`, GitHub release with the hexes |

The tag is on the commit that was built; the hexes of the release are
those of that build. If the branch moves on during a Beta or Release run,
the push is refused and nothing is tagged - run it again.
