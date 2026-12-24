# Flash Tools

Host-side scripts for flashing, auditing, and patching N32G031K8 firmware and external 4 MB SPI Flash binaries.

## Active Tools

### `serial_flash.py` — SPI-Staged UART Firmware Uploader
Uploads a compiled `ReFlasher.bin` (`15 KB – 64 KB`) to an `XD0011` board running custom firmware over a standard 3.3 V USB-TTL adapter (`PA13` RX / `PA14` TX).

1. Enter **Serial Flash Mode** on the board via **10× clicks on the Settings page** or by sending `!BOOT` over Serial RPC.
2. Run:
   ```bash
   python3 Tools/flash_tools/serial_flash.py /dev/ttyACM0 \
     Firmware/keil-mdk/MDK-ARM/out/ReFlasher/RAZ/ReFlasher.bin --baud 57600
   ```

### `verify_sram_copier.py` — Build-Time SRAM Copier ELF Auditor
Invoked automatically by `Firmware/build.sh` on `ReFlasher.axf`. Disassembles and checks `sram_spi_to_flash_copier` to guarantee:
* Total code + literal pool fits inside the `512 B` SRAM copy window (currently `336 B`).
* Zero external branch/call instructions (`BL` / `BLX` / `BX`).
* Zero internal Flash `.rodata` or SRAM global pointers (only peripheral registers and destination `0x08000000`).

```bash
python3 Tools/flash_tools/verify_sram_copier.py \
  Firmware/keil-mdk/MDK-ARM/out/ReFlasher/RAZ/ReFlasher.axf
```

### `myFlasherC6.py` — ESP32-C6 Wi-Fi SWD Binary RPC Client (Port `3336`)
Talks to the ESP32-C6 bridge's binary TCP RPC server (`3336`) for automated MCU Flash/SRAM reads, mass erase, and internal flash programming (`ESP32SWDLink` class).

> **Note:** For 4 MB external SPI Flash dumps and uploads, prefer the ESP32-C6 Web UI (`http://<esp-ip>:8080/` or `/studio`), which uses the zero-mod 156-byte SRAM SPI loader rather than legacy ReFlasher SRAM mailbox addresses.

### `patch_flash_image.py` — Raw RGB565 Binary Patcher
Overwrites an offset inside a `.bin` / `.binF` SPI Flash dump with raw `.rgb565` pixel data (creates a `.backup` first and preserves file size):

```bash
python3 Tools/flash_tools/patch_flash_image.py image.rgb565 flash_dump.bin 0x0A000
```

## Legacy Tools (Superseded)

* `myFlasher.py` — Older USB J-Link (`pylink`) script targeting the legacy ReFlasher SRAM mailbox (`STATUS_REG_ADDR`, `CONTINUE_FLAG_ADDR`).
* `update_addresses.py` — Legacy `.map` parser that synced old ReFlasher C globals into `myFlasher.py`.
* `flash_dump.bin` — Historical sample flash dump.
