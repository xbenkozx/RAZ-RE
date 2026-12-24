# Legacy External Flash Assets & ReFlasher (`XD0007` — 1 MB Flash)

This folder preserves the upstream **1 MB (`GT25Q80A`, 8 Mbit)** external SPI Flash dumps, extracted `80×160` BMP assets, and the original `XD0007` ReFlasher utility.

> **Using an `XD0011` (`128×160`, 4 MB Flash) board?** Do **not** use `Flash/reflasher/reflasher.py` or `reflasher.org.bin` on `XD0011` hardware. Instead use:
> * **ESP32-C6 Web Studio & Flasher:** [Tools/esp32/README.md](../Tools/esp32/README.md) (`/` and `/studio`)
> * **Offline Asset Extractor/Injector:** [Tools/gemini_image_tool/README.md](../Tools/gemini_image_tool/README.md) (`flash_asset_tool.py`)
> * **`XD0011` Stock Flash Dumps:** [Variants/XD0011/README.md](../Variants/XD0011/README.md)

## Contents

* **`images/`** — Stock 1 MB `XD0007` SPI Flash binaries and extracted BMP frames (`blue_gray_rain/`, `blue_pink_fire/`, `diamond_blue/`).
* **`reflasher/`** — Original `XD0007` SWD-assisted flash dump/upload/extract/compile script (`reflasher.py`), original `reflasher.org.bin` helper binary, and usage notes ([reflasher/reflasher.md](reflasher/reflasher.md)).

### Extracting/Compiling `XD0007` 1 MB Flash Images

```bash
python3 Flash/reflasher/reflasher.py -e Flash/images/blue_gray_rain/blue_gray_rain.bin out_bmps/
python3 Flash/reflasher/reflasher.py -c patched.bin out_bmps/
```
