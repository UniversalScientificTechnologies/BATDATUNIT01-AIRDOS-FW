# Changelog

Hotové stages z [ROADMAP.md](ROADMAP.md), nejnovější nahoře.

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
