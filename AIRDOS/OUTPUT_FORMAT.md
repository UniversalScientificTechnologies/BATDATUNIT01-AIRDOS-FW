# AIRDOS output format

The AIRDOS firmware (AIRDOS04, AIRDOS05 on BATDATUNIT01) writes the
**xDOS data format VERSION_2.1** — the messages are defined in
`xDOS_doc/record_format.md` ("Version 2.1"); this file describes only what
is specific to AIRDOS. Before ROADMAP stage 12 the firmware wrote version
2.0 (see the git history of this file).

## Where the data goes

| Target | What |
|---|---|
| SD card, files `DD/NNNN.TXT` | everything below |
| `Serial1` (115200 Bd; FTDI in the jig, RP2040 in AIRDOS05) | the header at start-up, `$TIME`/`$RTCCHK` of every file, `$ENV`, `$BATT`, `$ERROR`, `#` lines; the measurement block as a debug copy (`DEBUG`), with an RP2040 only in its hand-over window |
| `Serial` (FT260, with the RTS handshake) | the measurement block, only when there is no SD card |

Files are numbered `0001.TXT` … `9999.TXT` in folders of a hundred named
by the number / 100: `00/0001.TXT` … `00/0099.TXT`, `01/0100.TXT` …
`99/9999.TXT`. A measurement session starts after the highest number on
the card (files in the root from older firmware are not counted) and
continues in the next number after `MAX_MEASUREMENTS` (11000) blocks;
every file starts with its own header. The files carry the FAT date of creation and last write
(UTC from the RTC; 2000-01-01 00:00 without a valid synchronization).
Lines end with `\r\n`.

A card that fails (no card at the start, `SD.begin()`, opening or a write
fails) or is full (all names up to 9999 used, or a write that wrote less -
no space) is signalled by three deep tones, repeated every 5 min (30 blocks) with a
new try, and by the red LED on; when it works again (`#SD ok`, the power-on tone) the session
continues in a new file with its header (`$FSEQ` + 1; the blocks in
between are missing on the card).

## Constants

| | Value |
|---|---|
| Integration block | 10 s (two Timer 1 periods of 5 s), `$ITIME,10` |
| Timer tick | 128 µs (8 MHz / 1024), `$TICK,0.000128` |
| ADC channels | 65536 (16-bit ADC), `$CHAN,65536,<noise channels from the record>` |
| Histogram in `$STOP` | channels 0–3 (`CHANNELS`), events from channel 4 on are `$E` lines |
| `$E` lines per block | at most 299 (`MAX_EVENTS`); `<events_count>` in `$STOP` counts all |
| `$ENV` | every 5 min (30 blocks), after the `$STOP` of the block |
| `$BATT` | every 30 min (180 blocks), after `$ENV`; without USB and below 2800 mV (gauge) in every block; on USB plugged in or out with `$CHG` |
| `$CHG` | at the start of the measurement (after `$RTCCHK`, count 0) and after a block when the charger state changed |

## Start of every file

```
$DATAFORMAT,VERSION_2.1
$DOS,AIRDOS04C,3.0.1-User,0,<git hash>,<build type>,<analog board serial>
$DIG,BATDATUNIT01C,<digital board serial>,<first two bytes of its record>
$DIG_NAME,<device_identifier of the digital board>
$ADC,AIRDOS04C,<analog board serial>,<first two bytes of its record>
$ADC_NAME,<device_identifier of the analog board>
$BATP,<0|1>,<mV>
$CHAN,65536,<n>          (record version 2+)
$DIODE,<cm2>,<cm>        (record version 2+)
$ERNG,<min>,<max>        (record version 2+)
$CALIB,<c0>,<c1>,<c2>[,<calibration_version>]
$ITIME,10
$TICK,0.000128
$ERROR,...               (a record that cannot be used fully)
$FSEQ,<file_seq>,<session start Unix time>
#HW_CAPS,0x<mask>,<eeprom|default>,<capabilities>
$TIME,<rtc_seconds>,<epoch>,<unix_time>,<sync_age>,<YYYY-MM-DD HH:MM:SS>
$RTCCHK,<tm>.<tm_s100>,<OK|INIT>,reg07=0x..,reg28=0x..
```

- The header up to `$TICK`/`$ERROR` is written by xDOS-lib
  (`writeHeader()`) from the two board records, read from the EEPROMs for every file. The
  analog board defines the device: `$DOS` `<TYPE>` and `$ADC` `<ADC_NAME>`
  are both the name from the analog record (`device_type`,
  `device_version`, `hardware_revision`, e.g. `AIRDOS05A`), `TYPE` of the
  firmware when it cannot be used (`AIRDOS04C`, env `airdos05`
  `AIRDOS05A`). **Deviation:** the specification has the analog board type
  in `$ADC` (example `USTSIPIN03A`); the record has no field for it and
  dosportal reads the device there. `$DIG` `<DIGTYPE>` is the name from the
  digital record (e.g. `BATDATUNIT01C`), `NOTSET` when it cannot be used
  or has no device type (0).
  The serial numbers come from the serial number area of the EEPROMs and
  are written also without a record.
  `<FWversion>` is the firmware version `MAJOR.MINOR.RELEASE-<type>`, not
  the format version; `<git hash>` and `<build type>` (`User`, `CIBuild`,
  `Beta`, `Release`) as in README.md, "Versions and CI".
- **`$FSEQ`** (AIRDOS extension, readers ignore it): the index of the file
  within the session (0 for the first) and the Unix time of the session
  start — the same in all files of a session.
- **`#HW_CAPS`**: what the firmware assumes about the unit (HW_VARIANTY.md);
  a `#` line, not part of the data stream.
- **`$TIME`**: the RTC runs as a stop-watch. `<epoch>` is the Unix time at
  which the counter was 0 (`reference_timestamp` of the digital board
  record, see "RTC history semantics" in the xDOS-versions README),
  `<unix_time>` = `<epoch>` + `<rtc_seconds>`, `<sync_age>` =
  `<rtc_seconds>` − `rtc_value_at_reference_timestamp`.
  Without a valid synchronization (no record, RTC reset at start-up, counter
  below the one at the synchronization) `<epoch>` is 0, `<sync_age>` empty.
- **`$RTCCHK`**: `INIT` when the RTC was not in the stop-watch mode at
  start-up and was reset to it — all times of the session are relative then;
  the registers as read at that check.

## Measurement block

```
$START,<count>,<system time at the block start>
$E,<ticks from the block start>,<ADC value>
...
$STOP,<count>,<tm>.<tm_s100>,<systime>,<events_count>,<h0>,<h1>,<h2>,<h3>
```

`<tm_s100>` is the hundredths of the RTC written as an integer (as the
spec). `<systime>` in `$STOP` is read before the block is written. Both
system times are 32-bit ticks of Timer 3 from the start-up (wrap after
6.4 days), `$STOP` − `$START` is the length of the block. Up to 3.0.1 only
the 16-bit timer was written, which wraps in 8.39 s: add 65536 to a block
length there (78 146 ticks = 10.0 s).

## Status messages

- `$CHG,<count>,<tm>.<tm_s100>,<vbus>,<chg_stat>,0x<fault>` (AIRDOS
  extension, readers ignore it): the charger BQ25628E. `<vbus>` 1 = USB
  (any 5 V source) present; `<chg_stat>` 0 not charging or done, 1 trickle,
  pre-charge (150 mA below 3.0 V) or fast charge (440 mA), 2 taper (CV),
  3 top-off; `<fault>` FAULT_STATUS_0 (0x00 none, 0x01 TS cold, 0x40
  battery over-current or over-voltage, 0x80 VBUS over-voltage, ...).
  Written when any of them changes (checked at the end of every block)
  and at the start; with a USB change a `$BATT` follows.

- `$ENV,<count>,<tm>.<tm_s100>,<T1>,<H1>,<T2>,<H2>,<T_MS5611>,<P_MS5611>`:
  SHT31 on 0x44, SHT31 on 0x45, MS5611 (pressure in hPa). All three pairs
  are always written; a sensor that is not fitted (`#HW_CAPS`) or fails
  (no answer, CRC) gives `NaN`.
- `$BATT,<count>,<tm>.<tm_s100>,<mV>,<mA>,<remaining mAh>,<full mAh>,<°C>`:
  the gauge BQ34Z100; omitted when any value cannot be read (its integer
  fields cannot be `NaN`), `#BATT not readable` on `Serial1` instead.
- `$ERROR`: a record that cannot be used (in the header), the RP2040 that
  stops responding (AIRDOS05, once per change), `$ERROR,battery low <mV> mV
  without USB - powering off` (running from the cell, gauge voltage below
  `VBAT_LOW_MV` = 2500 mV at `$BATT`, at the start of the measurement
  and, below 2800 mV, in every block (with `$BATT`); the unit switches off at the end of
  the next block).
- `$BATP,<present>,<mV>`: from the battery detection at start-up; without
  USB the cell is always present and, when the charger cannot measure it
  (its ADC does not run below 2.8 V without USB), `<mV>` is the gauge
  voltage, read at least 2 s after the start (the gauge starts with the
  unit and reads 3600 mV before its first measurement).

## AIRDOS05: hand-over to the RP2040

With an RP2040 (`#HW_CAPS` … `RP2040`) every block goes to `Serial1` only in
the hand-over window: the RP2040 sends `R`, the firmware sends the block
`$START` … `$STOP`, the RP2040 answers `D`. `fw_rp` reads only `$E` and
`$STOP` lines. See STATE.md, "Linka do RP2040".

## Debug and service lines (`#`, `Serial1`)

| Line | Meaning |
|---|---|
| `#Cvak...` | firmware started |
| `#Reset bits: ...` | `MCUSR` of the reset |
| `#I2C bus stuck (SDA or SCL low)` | I2C bus still held low after the recovery |
| `#I2C: Own Bus:`, `#I2C Force Bus Owner:` | PCA9541 at start-up |
| `#BATTERY,<mV>,<present>,<result>,chg_stat=<n>,vbus_stat=<n>,fault=0x<hh>` | battery detection at start-up (also in the USB service mode): VBAT, present (without USB always 1 - the unit runs from the cell and the charger ADC may not run; with USB ≥ 1500 mV; charging switched on), `I2cResult` of the measurement (0 OK, 5 the ADC did not finish), then the charger's `CHG_STAT` (0 not charging, 1 trickle/pre/fast, 2 taper, 3 top-off), `VBUS_STAT` (0 no VBUS) and `FAULT_STATUS_0` 20 ms after the set-up; `0xFF` = not readable |
| `#Hmmm...` | the measurement starts |
| `#RTC_TIME,<s>` | RTC counter at start-up |
| `#EEPROM read failed,<status>`, `#EEPROM analog read failed,<status>` | a board record cannot be used: `Blank` (erased), `BadCrc`, `NotRead` (no answer on I2C) |
| `#HW_CAPS,...` | capabilities (also in every file) |
| `#Analog part off`, `#Analog part on` | AIRDOS05: analog power cycled at start-up |
| `#Filename,DD/NNNN.TXT` | the log file in use |
| `#SD init false`, `#SD false`, `#SD write failed` | the card failed (write failed: also a card without space): error tone, tried again every 5 min |
| `#SD ok` | the card works again: a new file |
| `#FILES,<ms>` | in the header of the first file of a session (on the card): how long the search of the next file number took |
| `#ALLOC,<ms>` | the search for free space on the card took long (100 ms and more): a new file on a nearly full FAT32 card, nothing is measured meanwhile (also in the file) |
| `#No available File, MAXFILES reached` | all names up to 9999 used: an error like a failed card (tone, tried again every 5 min) |
| `#BATT not readable` | gauge not readable, no `$BATT` |
| `#BATWATCH,<mV>,<vbus>,<vbus read result>,<watch>,<low>` | diagnostics of the low battery check (also on the card): after the header of the first file and after every `$BATT`; `<watch>` 1 = `$BATT` in every block (no USB, below 2800 mV), `<low>` 1 = below 2500 mV; `#BATWATCH,gauge not read,<result>`; `#BATWATCH,off,usb` (`Serial1` only) when USB ends the check in every block. Temporary, kept until the low battery check is trusted. |
| `#RP2040_OK` | AIRDOS05: the RP2040 answers again |
| `#PowerOff by button`, `#PowerOff refused (external power present)` (long press with USB: no power-off), `#PowerOff aborted: button held too long`, `#PowerOff ignored (external power present), resuming`, `#PowerOff by usb disconected`, `#PowerOff low battery` | power-off |
| a number alone | USB service mode: the upper byte of the VBUS ADC |
