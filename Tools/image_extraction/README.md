# Image Extraction (Legacy / Experimental)

Earlier heuristic scripts developed to blind-scan raw 4 MB SPI Flash dumps for RGB565 images and animations before MCU binary table parsing was available.

> **Recommended Replacement:** Use [Tools/gemini_image_tool/flash_asset_tool.py](../gemini_image_tool/README.md) (`scan-fw` or `scan-blind`) or the ESP32-C6 Web Studio (`/studio`) for accurate extraction and patching.

## Contents

* `extract_images.py` / `extract_images_fast.py` — Heuristic RGB565 image/animation extractors.
* `analyze_known_images.py`, `find_best_image.py`, `fix_skewed_images.py` — Stride/alignment analysis helpers.
* `test_known_good.py`, `test_signatures.py` — Signature/scoring test harnesses.
* `onboard_flash_dump_MM_extracted/` — Historical extracted GIFs and `report.md` from `Variants/XD0011/flash_binaries/onboard_flash_dump_MM.binF`.
