#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

VCPKG_ROOT="${VCPKG_ROOT:-$HOME/.vcpkg/artifacts/2139c4c6}"

export AC6_TOOLCHAIN_6_24_0="$VCPKG_ROOT/compilers.arm.armclang/6.24.0/bin/"
export GCC_TOOLCHAIN_14_3_1="$VCPKG_ROOT/compilers.arm.arm.none.eabi.gcc/14.3.1/bin"
export ninja="$VCPKG_ROOT/tools.ninja.build.ninja/1.13.2/ninja"

export PATH="$VCPKG_ROOT/tools.open.cmsis.pack.cmsis.toolbox/2.12.0/bin:$VCPKG_ROOT/compilers.arm.armclang/6.24.0/bin:$VCPKG_ROOT/tools.arm.mdk.toolbox/1.1.0/bin:$VCPKG_ROOT/tools.ninja.build.ninja/1.13.2:$VCPKG_ROOT/compilers.arm.arm.none.eabi.gcc/14.3.1/bin:$PATH"

SOLUTION="$REPO_ROOT/Firmware/keil-mdk/MDK-ARM/ReFlasher.csolution.yml"
OUT_BIN="$REPO_ROOT/Firmware/keil-mdk/MDK-ARM/out/ReFlasher/RAZ/ReFlasher.bin"
OUT_AXF="${OUT_BIN%.bin}.axf"

cbuild "$SOLUTION" --active RAZ --packs "$@"

if [[ -f "$OUT_BIN" ]]; then
    ls -lh "$OUT_BIN"
fi

python3 "$REPO_ROOT/Tools/flash_tools/verify_sram_copier.py" "$OUT_AXF"
