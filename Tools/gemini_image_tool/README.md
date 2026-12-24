# Gemini Image & Asset Tool (`XD0011` 4 MB SPI Flash)

Firmware-guided asset analysis, extraction, re-injection, and SLM hologram generation tools for **`XD0011`** (`128×160` big-endian RGB565, 4 MB SPI NOR Flash).

## Scripts

### `flash_asset_tool.py`
Parses `XD0011` stock MCU binaries (`n32g031_flash_08000000.bin`) + 4 MB SPI Flash dumps to locate exact icon/banner/background/animation tables, export PNGs + `manifest.json` + VS Code map files, or re-inject edited PNGs back into a flash image.

```bash
# Exact MCU-guided extraction
python3 Tools/gemini_image_tool/flash_asset_tool.py scan-fw \
  Variants/XD0011/Flavors/blueberry_punch/n32g031_flash_08000000.bin \
  Variants/XD0011/Flavors/blueberry_punch/raz_spiflash_856016_4096KB.bin \
  -o out_dir -v

# Blind autocorrelation scan on a raw SPI Flash dump
python3 Tools/gemini_image_tool/flash_asset_tool.py scan-blind flash.bin -o out_dir

# Re-pack edited PNGs into a flash image using manifest.json
python3 Tools/gemini_image_tool/flash_asset_tool.py inject flash.bin out_dir/manifest.json -o patched.bin
```

### `run_all.sh`
Batch runner (execute from repository root) that runs `flash_asset_tool.py scan-fw` across every flavor directory in `Variants/XD0011/Flavors/`:

```bash
bash Tools/gemini_image_tool/run_all.sh
```

### `make_hologram.py`
Offline Gerchberg-Saxton Computer-Generated Hologram (CGH) generator for a stripped `128×160` XD0011/NV3029 LCD used as a Spatial Light Modulator (SLM)—also available interactively in the ESP32-C6 bridge at `/optics`.

```bash
# Phase-only (1 polarizer peeled), off-axis to avoid DC spot:
python3 Tools/gemini_image_tool/make_hologram.py target.png --mode phase --channel green -o out_dir

# Amplitude grayscale (2 polarizers intact):
python3 Tools/gemini_image_tool/make_hologram.py target.png --mode amp_gray --off-axis -o out_dir
```

## Flavor Subfolders

Each flavor folder (`Black_cherry_peach/`, `blueberry_punch/`, `clear diamond/`, `frozen_dragonfruit_lemon/`, `frozen_raspberry_watermelon/`, `georgia_peach/`, `miami mint/`, `new york mint/`, `strawberry_peach_gush/`, `triple berry punch/`, `E_Var/`) holds the extracted `manifest.json`, `vscode_map.js`, and assets (note `.gitignore` excludes top-level `*.png` outputs if regenerated).
