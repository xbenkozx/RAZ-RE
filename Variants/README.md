# Board Variants & Stock Binary Archive

Stock internal MCU Flash dumps (`0x08000000`, 64 KB), SRAM dumps (`0x20000000`, 8 KB), external SPI Flash dumps, PCB photos, LCD initialization sequences, and reverse-engineering notes organized by PCB silkscreen revision.

> **Warning:** Pinouts and display controllers vary across PCB revisions. Never flash a binary or custom firmware built for one variant onto a different revision without verifying the hardware pinout first.

---

## Variant Matrix

| Variant | MCU | Display | Ext. SPI Flash | Contents in Repo |
| :--- | :--- | :--- | :--- | :--- |
| **[`XD0011/`](XD0011/README.md)** | N32G031K8 | 128×160 NV3029 / ST7735S | **4 MB (32 Mbit)** | **Primary custom FW target.** 10+ flavor full dumps (`Flavors/`), MCU/SRAM/SPI bins, LCD init parsers, PCB photos, J-Link traces, register dump notes |
| **`XD0007/`** | N32G031K8 | 80×160 ST7735 | **1 MB (8 Mbit) `GT25Q80A`** | Legacy upstream target. Stock MCU binaries (`XD0007_MB_V0.6B.bin`, `XD0007_MB_V0.6G1.bin`); 1 MB flash dumps & legacy reflasher in [`Flash/`](../Flash/README.md) |
| **`XD0022/`** | N32G031K8 | TFT (custom init) | SPI NOR | Stock MCU binaries (`V0.5A1`, `V0.6`, `V0.6S`, `0.6V`), SRAM dump, LCD init parser |
| **`BD0027/`** | N32G031K8 | — | — | Stock MCU binary dump (`MCU_BINARY/`) |
| **`BD0053/`** | N32G031K8 | — | — | Stock MCU binary dump (`MCU_BINARY/`) |
| **`XL947/`** | — | — | — | SRAM binary dump (`sram_binaries/XL947.SRAM.bin`) |

---

## Dumping & Restoring N32G031K8 Flash

### Option 1 — ESP32-C6 Wi-Fi SWD Bridge (Recommended)
Open `http://<esp-ip>:8080/` to download 64 KB internal Flash (`/dump_flash.bin`), 8 KB SRAM (`/dump_sram.bin`), and 4 MB external SPI Flash (`/dump_spiflash.bin`) without modifying MCU firmware. See [Tools/esp32/README.md](../Tools/esp32/README.md).

### Option 2 — Segger J-Link Commander

**Dump 64 KB Internal MCU Flash:**
```text
Connect
SaveBin mcu_flash_dump.bin 08000000 10000
Exit
```

**Unlock, Mass Erase & Restore Internal MCU Flash:**
```text
Connect
WRITE4 40022004 45670123
WRITE4 40022004 CDEF89AB
MEM32 40022010 1
WRITE4 40022010 4
WRITE4 40022010 44
MEM32 40022010 1
loadfile stock_firmware.bin 08000000
Exit
```

```bash
JLinkExe -device N32G031K8 -if swd -speed 4000 -CommandFile cmd.jlink
```

**Start J-Link GDB Server:**
```bash
JLinkGDBServer -device N32G031K8 -if swd -speed 4000 -port 3333
```
