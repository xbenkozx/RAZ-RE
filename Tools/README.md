# Tools

Host-side utilities, wireless programmer firmware, binary parsers, and image/asset scripts for **RAZ-RE** (`XD0011` and related N32G031 boards).

## Directory Index

| Folder | Status | Description |
| :--- | :--- | :--- |
| [`esp32/`](esp32/README.md) | **Active** | ESPHome firmware for a XIAO ESP32-C6 Wi-Fi SWD programmer, 4 MB SPI Flasher, UART bridge, and Web UIs (`/`, `/studio`, `/optics`, `/settings`) |
| [`flash_tools/`](flash_tools/README.md) | **Active** | SPI-staged UART firmware uploader (`serial_flash.py`), SRAM copier ELF auditor (`verify_sram_copier.py`), ESP32-C6 binary RPC client (`myFlasherC6.py`), and RGB565 binary patcher (`patch_flash_image.py`) |
| [`gemini_image_tool/`](gemini_image_tool/README.md) | **Active** | Firmware-guided RGB565 SPI Flash asset extractor/injector (`flash_asset_tool.py`), CGH hologram generator (`make_hologram.py`), and extracted `XD0011` flavor manifests |
| `image_tools/` | **Active** | `image_to_rgb565.py` — converts PNG/JPG images to raw 128×160 RGB565 files |
| [`bfv.parser/`](bfv.parser/README.md) | **Active** | VS Code Binary File Viewer JS parsers for `.binE`, `.binF`, `.bin`, and `.rgb565` dumps |
| [`jlink_cmds/`](jlink_cmds/README.md) | **Active / Reference** | J-Link Commander & GDB Server wrapper commands and N32G031 flash unlock/dump templates |
| `hex/` | **Active** | `search_hex.sh` — hex byte-pattern scanner over binary dumps using `xxd` |
| `FFT/` | **Analysis** | `binaryFFT.py` — FFT frequency/heatmap/spectrogram visualizer for locating periodic image strides in raw flash dumps |
| [`image_extraction/`](image_extraction/README.md) | **Legacy / Experimental** | Earlier blind heuristic image-extraction scripts (superseded by `gemini_image_tool/flash_asset_tool.py`) |
| `gdb/` | **Legacy** | Older `dump_script.gdb` / `load_script.gdb` scripts for the original ReFlasher SRAM mailbox workflow |

## Common Python Dependencies

```bash
pip install pyserial pillow numpy matplotlib
# Optional (only for legacy USB J-Link myFlasher.py):
pip install pylink-square swd
```
