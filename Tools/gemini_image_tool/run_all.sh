#!/usr/bin/env bash


#run from /RAZ-REfor d in Variants/XD0011/Favors/*/; do name="$(basename "$d")"; echo "=== $name ==="; python3 Tools/gemini_image_tool/flash_asset_tool.py scan-fw "${d}"*_flash_08000000.bin "${d}"*_spiflash_*.bin -o "Tools/gemini_image_tool/$name"; done
for d in Variants/XD0011/Flavors/*/; do name="$(basename "$d")"; echo "=== $name ==="; rm -rf "Tools/gemini_image_tool/$name"; python3 Tools/gemini_image_tool/flash_asset_tool.py scan-fw "${d}"*_flash_08000000.bin "${d}"*_spiflash_*.bin -o "Tools/gemini_image_tool/$name" -v; done