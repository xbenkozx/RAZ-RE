# `XD0011` Variant Archive

Stock firmware dumps, 4 MB external SPI Flash images, PCB photos, LCD initialization tables, and reverse-engineering captures for the **`XD0011` (`XD0011V5` / `XD0011V9` / `NTMB_V1.2`)** PCB—the primary hardware target for the custom firmware in [Firmware/README.md](../../Firmware/README.md).

## Contents

| Subfolder / File | Description |
| :--- | :--- |
| **`Flavors/`** | Complete 3-file dumps (`*_flash_08000000.bin`, `*_sram_20000000.bin`, `*_spiflash_*_4096KB.bin`) across 10 retail flavors (`Black_cherry_peach`, `blueberry_punch`, `clear diamond`, `frozen_dragonfruit_lemon`, `frozen_raspberry_watermelon`, `georgia_peach`, `miami mint`, `new york mint`, `strawberry_peach_gush`, `triple berry punch`) |
| **`flash_binaries/`** | Standalone SPI Flash dumps (`onboard_flash_dump.binE`, `.binF`, `F2.binF`, `_MM.binF`, and patched `ReneePatched.binF`) |
| **`mcu_binaries/`** | Stock 64 KB internal MCU Flash dumps (`XD0011_E*`, `F`, `F2`, `MM*`) and J-Link `download.sh`/`upload.sh` scripts |
| **`sram_binaries/`** | Live 8 KB SRAM snapshots across states (`sramon`, `sramnormal`, `sramboost`, `XD0011_F`, `XD0011_MM_F`) |
| **`lcd/`** | `ST7735R_V0.2.pdf` & `JD-T1800.pdf` datasheets, sample RGB565 emoji, and `LCD_INIT/` parsed init sequences (`parse_lcd_init.py`, `XD0011_E/F/F2.C`) |
| **`photos/`** | Front/back PCB trace photos (`front_traces.jpeg`, `back_traces.jpeg`, `XD0011FRONT.pdf`, `XD0011BACK.pdf`, `mic.png`) |
| **`TRACES/`** | J-Link single-step instruction traces (`trace.log`, `trace21k.log`, `trace108k.log`, `STEPS_cmd.jlink`) |
| **`XD0011_NTMB_V1.2.md`** | **Historical peripheral register dump & early pinout notes** captured during initial reverse engineering. Some early pin guesses in its top table (`PA5`/`PB4`/`PB8`/`PB2`/`PA12` and swapped `SWDIO`/`SWCLK` labels) were later corrected—always use the **Verified Pinout** in [Firmware/README.md](../../Firmware/README.md#verified-pinout-xd0011) as the authoritative reference. |
