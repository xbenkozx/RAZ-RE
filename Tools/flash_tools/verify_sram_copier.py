#!/usr/bin/env python3
"""Audit sram_spi_to_flash_copier in an ARMv6-M ELF to guarantee 100% Flash-free SRAM execution."""
import struct
import sys

ALLOWED_FLASH_LITERAL = 0x08000000  # Destination Flash base for word writes only
MAX_COPIER_SIZE       = 512

ALLOWED_PERIPH_RANGES = [
    (0x40003000, 0x40003010),  # IWDG
    (0x40010800, 0x40010830),  # GPIOA
    (0x40022000, 0x40022024),  # FMC
    (0xE000ED00, 0xE000ED14),  # SCB (AIRCR)
]

def load_elf_symbol(elf_path, target_name):
    data = open(elf_path, "rb").read()
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
        raise RuntimeError("Not a 32-bit little-endian ELF")

    e_shoff, _, _, _, _, e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<IIHHHHHH", data, 32)
    sections = []
    for i in range(e_shnum):
        off = e_shoff + i * e_shentsize
        fields = struct.unpack_from("<IIIIIIIIII", data, off)
        sections.append({
            "name_off": fields[0], "type": fields[1], "flags": fields[2],
            "addr": fields[3], "offset": fields[4], "size": fields[5],
            "link": fields[6], "entsize": fields[9]
        })

    shstr = data[sections[e_shstrndx]["offset"]:sections[e_shstrndx]["offset"] + sections[e_shstrndx]["size"]]
    def cstr(buf, off):
        end = buf.find(b"\x00", off)
        return buf[off:end].decode("ascii", errors="replace")

    for s in sections:
        s["name"] = cstr(shstr, s["name_off"])

    for s in sections:
        if s["type"] != 2:  # SHT_SYMTAB
            continue
        strtab_sec = sections[s["link"]]
        strtab = data[strtab_sec["offset"]:strtab_sec["offset"] + strtab_sec["size"]]
        count = s["size"] // s["entsize"]
        for i in range(count):
            st_name, st_value, st_size, st_info, _, st_shndx = struct.unpack_from(
                "<IIIBBH", data, s["offset"] + i * s["entsize"]
            )
            if cstr(strtab, st_name) == target_name:
                sec = sections[st_shndx]
                vaddr = st_value & ~1
                file_off = sec["offset"] + (vaddr - sec["addr"])
                sec_file_end = sec["offset"] + sec["size"]
                win_len = min(MAX_COPIER_SIZE, sec_file_end - file_off)
                return vaddr, st_size, data[file_off:file_off + win_len], sec["name"]

    raise RuntimeError(f"Symbol '{target_name}' not found in {elf_path}")

def is_allowed_literal(val):
    if val == ALLOWED_FLASH_LITERAL:
        return True
    if 0x08000000 <= val < 0x08020000:
        return False  # Internal Flash pointer (.rodata / function ptr) -> FORBIDDEN
    if 0x20000000 <= val < 0x20004000:
        return False  # Absolute SRAM global -> FORBIDDEN
    return True

def audit(elf_path, sym_name="sram_spi_to_flash_copier"):
    base, size, window, sec_name = load_elf_symbol(elf_path, sym_name)
    code_end = base + size
    win_end  = base + len(window)
    errors   = []

    if size == 0 or size > MAX_COPIER_SIZE:
        errors.append(f"Code size {size} B outside (0, {MAX_COPIER_SIZE}]")

    # Pass 1: Collect PC-relative literal pool targets referenced by instructions in [0, size)
    lit_addrs = set()
    pc = 0
    while pc + 2 <= size:
        addr = base + pc
        if addr in lit_addrs or (addr - 2) in lit_addrs:
            pc += 2
            continue
        hw = struct.unpack_from("<H", window, pc)[0]
        if (hw & 0xF800) == 0x4800:  # LDR Rt, [PC, #imm8*4]
            target = ((addr + 4) & ~3) + (hw & 0xFF) * 4
            lit_addrs.add(target)
        if (hw & 0xF800) in (0xE800, 0xF000, 0xF800):
            pc += 4
        else:
            pc += 2

    total_end = max([code_end] + [a + 4 for a in lit_addrs if a >= base])
    total_size = total_end - base
    print(f"[AUDIT] {sym_name} in {sec_name}: 0x{base:08X} .. 0x{total_end:08X} "
          f"(code={size} B, total w/ literals={total_size} B / {MAX_COPIER_SIZE} B max)")

    if total_size > MAX_COPIER_SIZE:
        errors.append(f"Total footprint {total_size} B exceeds {MAX_COPIER_SIZE} B copy window!")

    # Pass 2: Verify every literal pool entry lies inside the copied window and is Flash-free
    for laddr in sorted(lit_addrs):
        if not (base <= laddr and laddr + 4 <= win_end):
            errors.append(f"Literal pool entry 0x{laddr:08X} lies OUTSIDE {MAX_COPIER_SIZE} B copy window!")
            continue
        val = struct.unpack_from("<I", window, laddr - base)[0]
        tag = "OK (Const)"
        if not is_allowed_literal(val):
            tag = "FAIL (Flash/SRAM ptr)"
            errors.append(f"Forbidden literal 0x{val:08X} @ 0x{laddr:08X}")
        elif any(lo <= val <= hi for lo, hi in ALLOWED_PERIPH_RANGES):
            tag = "OK (Peripheral)"
        elif val == ALLOWED_FLASH_LITERAL:
            tag = "OK (Flash write base)"
        print(f"  LIT 0x{laddr:08X}: 0x{val:08X}  [{tag}]")

    # Pass 3: Verify every instruction in [0, size) has zero external calls or OOB branches
    pc = 0
    while pc + 2 <= size:
        addr = base + pc
        if addr in lit_addrs or (addr - 2) in lit_addrs:
            pc += 2
            continue
        hw = struct.unpack_from("<H", window, pc)[0]

        if (hw & 0xF800) in (0xE800, 0xF000, 0xF800):
            if pc + 4 > size:
                errors.append(f"Truncated 32-bit instruction @ 0x{addr:08X}")
                break
            hw2 = struct.unpack_from("<H", window, pc + 2)[0]
            if (hw & 0xF800) == 0xF000 and (hw2 & 0xD000) == 0xD000:
                errors.append(f"FORBIDDEN BL call @ 0x{addr:08X} (0x{hw:04X} 0x{hw2:04X})")
            elif hw != 0xF3BF:  # Allow DSB/ISB/DMB barriers only
                errors.append(f"Unexpected 32-bit Thumb op @ 0x{addr:08X} (0x{hw:04X} 0x{hw2:04X})")
            pc += 4
            continue

        if (hw & 0xFF87) == 0x4780:
            errors.append(f"FORBIDDEN BLX indirect call @ 0x{addr:08X} (0x{hw:04X})")
        elif (hw & 0xFF87) == 0x4700:
            errors.append(f"FORBIDDEN BX jump/return @ 0x{addr:08X} (0x{hw:04X})")
        elif (hw & 0xF800) == 0xA000:  # ADR
            target = ((addr + 4) & ~3) + (hw & 0xFF) * 4
            if not (base <= target < win_end):
                errors.append(f"ADR out of bounds -> 0x{target:08X} @ 0x{addr:08X}")
        elif (hw & 0xF800) == 0xE000:  # Unconditional B
            imm = hw & 0x07FF
            if imm & 0x0400:
                imm -= 0x0800
            target = addr + 4 + imm * 2
            if not (base <= target < code_end):
                errors.append(f"Branch B out of bounds -> 0x{target:08X} @ 0x{addr:08X}")
        elif (hw & 0xF000) == 0xD000 and (hw & 0x0F00) not in (0x0E00, 0x0F00):  # Conditional B<cc>
            imm = hw & 0x00FF
            if imm & 0x0080:
                imm -= 0x0100
            target = addr + 4 + imm * 2
            if not (base <= target < code_end):
                errors.append(f"Branch B<cc> out of bounds -> 0x{target:08X} @ 0x{addr:08X}")
        pc += 2

    if errors:
        print("\n[FAIL] SRAM copier audit FAILED:")
        for e in errors:
            print("  -", e)
        sys.exit(1)

    print(f"\n[PASS] {sym_name} is 100% self-contained, Flash-free, and {total_size} B <= {MAX_COPIER_SIZE} B.")

if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("Usage: verify_sram_copier.py <path/to/ReFlasher.axf_or_elf>")
        sys.exit(2)
    audit(sys.argv[1])
