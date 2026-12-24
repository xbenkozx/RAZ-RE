#!/usr/bin/env python3
"""
SPI Flash RGB565 (Big-Endian) Auto-Analyzer, Extractor & Injector for XD0011 / N32G031.

Subcommands:
  scan-fw    <mcu.bin> <flash.bin> -o <out_dir>     # Exact MCU tables + literal-pool BGs/banners/animations
  scan-blind <flash.bin> -o <out_dir>               # Blind autocorrelation scan on raw SPI flash
  inject     <flash.bin> <manifest.json> -o <out>   # Re-pack edited PNGs (stills & anim frames) into flash
"""

import argparse
import json
import struct
from pathlib import Path

import numpy as np
from PIL import Image


# ---------- RGB565 (Big-Endian) Codec ----------

def decode_rgb565_be(raw: bytes, w: int, h: int) -> Image.Image:
    px = np.frombuffer(raw[: w * h * 2], dtype=">u2").reshape((h, w))
    r = (((px >> 11) & 0x1F) * 255 + 15) // 31
    g = (((px >> 5) & 0x3F) * 255 + 31) // 63
    b = ((px & 0x1F) * 255 + 15) // 31
    rgb = np.stack([r, g, b], axis=-1).astype(np.uint8)
    return Image.fromarray(rgb, mode="RGB")


def encode_rgb565_be(img: Image.Image, w: int, h: int) -> bytes:
    img = img.convert("RGB")
    if img.size != (w, h):
        img = img.resize((w, h), Image.Resampling.LANCZOS)
    arr = np.asarray(img, dtype=np.uint16)
    r5 = (arr[:, :, 0] >> 3) & 0x1F
    g6 = (arr[:, :, 1] >> 2) & 0x3F
    b5 = (arr[:, :, 2] >> 3) & 0x1F
    px = (r5 << 11) | (g6 << 5) | b5
    return px.astype(">u2").tobytes()


def bytes_to_luma(raw: bytes) -> np.ndarray:
    px = np.frombuffer(raw[: (len(raw) // 2) * 2], dtype=">u2")
    r = ((px >> 11) & 0x1F).astype(np.float32) * (255.0 / 31.0)
    g = ((px >> 5) & 0x3F).astype(np.float32) * (255.0 / 63.0)
    b = (px & 0x1F).astype(np.float32) * (255.0 / 31.0)
    return 0.299 * r + 0.587 * g + 0.114 * b


def is_erased(chunk: bytes, thresh: float = 0.985) -> bool:
    if not chunk:
        return True
    arr = np.frombuffer(chunk, dtype=np.uint8)
    return float(np.mean(arr == 0xFF)) > thresh or float(np.mean((arr == 0xFF) | (arr == 0x00))) > 0.995


def detect_ascii_header(flash_bytes: bytes):
    hdr = flash_bytes[:8]
    if len(hdr) == 8 and all(0x20 <= b <= 0x7E for b in hdr):
        return hdr.decode("ascii"), 8
    return None, 0


# ---------- Pixel-Coherence & Anti-Shear Validators ----------

def row_autocorr_score(raw: bytes, w: int, h: int):
    """
    Returns (corr_at_w, best_other_w, best_other_corr).
    For a properly aligned image of width w, adjacent rows (lag = w pixels) correlate strongly.
    For a sheared/mis-width decode, a competing lag beats w cleanly.
    """
    need = w * h * 2
    if len(raw) < need or w < 6 or h < 4:
        return 0.0, w, 0.0

    y = bytes_to_luma(raw[:need])
    if float(np.std(y)) < 1.5:
        return 1.0, w, 1.0

    yc = y - float(np.mean(y))
    denom = float(np.dot(yc, yc))
    if denom < 1e-6:
        return 1.0, w, 1.0

    max_lag = min(160, len(y) // 3)
    if w > max_lag:
        return 0.0, w, 0.0

    n_fft = 1 << (len(y) * 2 - 1).bit_length()
    fft = np.fft.rfft(yc, n=n_fft)
    ac = np.fft.irfft(fft * np.conj(fft), n=n_fft)[: max_lag + 1]
    ac /= denom

    c_w = float(ac[w])
    best_other_w = w
    best_other_c = c_w
    for lag in range(8, max_lag + 1):
        if lag == w or (lag % w == 0) or (w % lag == 0):
            continue
        if float(ac[lag]) > best_other_c:
            best_other_c = float(ac[lag])
            best_other_w = lag

    return c_w, best_other_w, best_other_c


def frame_pair_corr(flash_bytes: bytes, off1: int, off2: int, frame_bytes: int) -> float:
    """Normalized correlation between two consecutive candidate animation frames."""
    if off1 < 0 or off2 + frame_bytes > len(flash_bytes):
        return -1.0
    step = 4 if frame_bytes >= 16384 else 2
    y1 = bytes_to_luma(flash_bytes[off1 : off1 + frame_bytes])[::step]
    y2 = bytes_to_luma(flash_bytes[off2 : off2 + frame_bytes])[::step]
    s1, s2 = float(np.std(y1)), float(np.std(y2))
    if s1 < 1.0 and s2 < 1.0:
        return 0.5
    if s1 < 1.0 or s2 < 1.0:
        return 0.0
    return float(np.dot(y1 - y1.mean(), y2 - y2.mean()) / (len(y1) * s1 * s2))


# ---------- Method 1: Strict MCU Descriptor Table Scanner ----------

def scan_mcu_tables(mcu_bytes: bytes, flash_bytes: bytes, screen_w: int = 128, screen_h: int = 160,
                    verbose: bool = False):
    """
    Finds 4-byte-aligned arrays of packed 8-byte {uint16 w, uint16 h, uint32 spi_addr}
    structs in ARM Cortex-M firmware, rejecting stale/wrong-layout tables via pixel-shear validation.
    """
    flash_size = len(flash_bytes)
    _, min_addr = detect_ascii_header(flash_bytes)
    n = len(mcu_bytes)
    candidate_runs = []

    i = 0
    while i + 16 <= n:
        w, h, addr = struct.unpack_from("<HHI", mcu_bytes, i)
        size = w * h * 2

        if (
            8 <= w <= screen_w
            and 8 <= h <= screen_h
            and addr >= min_addr
            and (addr & 1) == 0
            and addr + size <= flash_size
        ):
            run = [(w, h, addr, size)]
            exact_links = 0
            j = i + 8
            while j + 8 <= n:
                nw, nh, naddr = struct.unpack_from("<HHI", mcu_bytes, j)
                nsize = nw * nh * 2
                prev_w, prev_h, prev_addr, prev_size = run[-1]

                if not (
                    8 <= nw <= screen_w
                    and 8 <= nh <= screen_h
                    and naddr >= prev_addr + prev_size
                    and (naddr & 1) == 0
                    and naddr + nsize <= flash_size
                ):
                    break

                is_exact = (naddr == prev_addr + prev_size)
                same_dims_gapped = (nw == prev_w and nh == prev_h and naddr > prev_addr + prev_size)
                if is_exact or same_dims_gapped:
                    if is_exact:
                        exact_links += 1
                    run.append((nw, nh, naddr, nsize))
                    j += 8
                else:
                    break

            if len(run) >= 2:
                valid_entries = []
                shear_fails = 0
                erased_count = 0
                for rw, rh, raddr, rsize in run:
                    chunk = flash_bytes[raddr : raddr + rsize]
                    if is_erased(chunk):
                        erased_count += 1
                        continue
                    c_w, best_w, best_c = row_autocorr_score(chunk, rw, rh)
                    sheared = (best_w != rw) and (best_c > c_w + 0.14) and (c_w < 0.70)
                    if sheared:
                        shear_fails += 1
                    valid_entries.append((rw, rh, raddr, rsize, c_w, sheared))

                exact_ratio = exact_links / max(1, len(run) - 1)
                shear_ratio = shear_fails / max(1, len(valid_entries))
                # Always drop stale/wrong-layout tables with >40% sheared sprites, even if exact=1.0
                keep_run = (
                    bool(valid_entries)
                    and erased_count < len(run) * 0.5
                    and shear_ratio <= 0.40
                    and (exact_ratio >= 0.5 or shear_ratio <= 0.25)
                )
                if verbose:
                    status = "KEEP" if keep_run else "DROP"
                    print(
                        f"    [{status}] Table @ 0x{i:04X}: {len(run)} entries, "
                        f"exact={exact_ratio:.2f}, shear_fails={shear_fails}/{len(valid_entries)}, erased={erased_count}"
                    )
                if keep_run:
                    candidate_runs.append({
                        "table_base": i,
                        "exact_ratio": exact_ratio,
                        "shear_ratio": shear_ratio,
                        "entries": valid_entries,
                    })
                i = j
                continue
        i += 4

    # Prefer 0-shear tables first, then exact-packed, then larger tables
    candidate_runs.sort(
        key=lambda r: (r["shear_ratio"] == 0.0, -r["shear_ratio"], r["exact_ratio"], len(r["entries"])),
        reverse=True,
    )
    accepted = []
    occupied = []

    def overlaps_any(s, e):
        for os_, oe_ in occupied:
            if s < oe_ and e > os_:
                return True
        return False

    for r in candidate_runs:
        tbase = r["table_base"]
        for k, (rw, rh, raddr, rsize, c_w, sheared) in enumerate(r["entries"]):
            if sheared and r["exact_ratio"] < 0.5:
                continue
            if overlaps_any(raddr, raddr + rsize):
                continue
            occupied.append((raddr, raddr + rsize))
            accepted.append({
                "offset": raddr,
                "length": rsize,
                "w": rw,
                "h": rh,
                "frames": 1,
                "category": f"Icon_0x{tbase:04X}_{k:02d}",
                "kind": "icon",
            })

    accepted.sort(key=lambda e: e["offset"])
    return accepted


# ---------- Method 1B: MCU Literal-Pool + Gap Scanner (Backgrounds, Banners, Full-Screen Anims) ----------

def extract_mcu_flash_literals(mcu_bytes: bytes, min_addr: int, flash_size: int) -> list:
    """Extract all unique 4-byte-aligned 32-bit constants in MCU firmware within SPI flash range."""
    lits = set()
    n = len(mcu_bytes)
    for i in range(0, n - 3, 4):
        val = struct.unpack_from("<I", mcu_bytes, i)[0]
        if min_addr <= val < flash_size - 512 and (val & 1) == 0:
            lits.add(val)
    return sorted(lits)


def trim_erased_edges(flash_bytes: bytes, gs: int, ge: int, trim_right: bool = True) -> tuple:
    """Trim leading (and optionally trailing) erased 0xFF padding down to 8-byte precision."""
    while gs + 4096 <= ge and is_erased(flash_bytes[gs : gs + 4096]):
        gs += 4096
    while gs + 64 <= ge and is_erased(flash_bytes[gs : gs + 64]):
        gs += 64
    while gs + 8 <= ge and all(b == 0xFF for b in flash_bytes[gs : gs + 8]):
        gs += 8

    if trim_right:
        while ge - 4096 >= gs and is_erased(flash_bytes[ge - 4096 : ge]):
            ge -= 4096
        while ge - 64 >= gs and is_erased(flash_bytes[ge - 64 : ge]):
            ge -= 64
        while ge - 8 >= gs and all(b == 0xFF for b in flash_bytes[ge - 8 : ge]):
            ge -= 8
    return gs, ge


def find_unclaimed_gaps(flash_bytes: bytes, assets: list, start_off: int, end_limit: int) -> list:
    """Find contiguous unclaimed non-erased regions in [start_off, end_limit)."""
    intervals = sorted((a["offset"], a["offset"] + a["length"]) for a in assets)
    gaps = []
    cur = start_off
    for s, e in intervals:
        if s > cur:
            gaps.append((cur, min(s, end_limit), False))  # Exact next asset boundary
        cur = max(cur, e)
    if cur < end_limit:
        gaps.append((cur, end_limit, True))               # Trailing flash -> trim 0xFF

    trimmed = []
    for gs, ge, is_tail in gaps:
        gs, ge = trim_erased_edges(flash_bytes, gs, ge, trim_right=is_tail)
        if ge - gs >= 4096:
            trimmed.append((gs, ge))
    return trimmed


def find_equal_step_splits(gap_lits: list, gs: int, ge: int, min_block: int = 16384):
    """
    Find the strongest equal-step literal progression tiling [gs, ge] (ignoring voltage/timer constants).
    Returns (chain_points, step) where chain_points = [s0, s1, ..., end], or None.
    """
    pts = sorted(set([x for x in gap_lits if gs <= x < ge] + [ge]))
    pts_set = set(pts)
    best_prog = None
    best_score = -1

    for i in range(len(pts)):
        a = pts[i]
        if a >= ge:
            continue
        for j in range(i + 1, len(pts)):
            b = pts[j]
            step = b - a
            if step < min_block:
                continue
            chain = [a, b]
            cur = b
            while True:
                nxt = cur + step
                if nxt in pts_set:
                    chain.append(nxt)
                    cur = nxt
                elif abs(nxt - ge) <= 64 and nxt > cur:
                    chain.append(ge)
                    break
                else:
                    break
            if len(chain) >= 3:
                covered = chain[-1] - chain[0]
                starts_near_gs = 1 if (chain[0] - gs) <= 4096 else 0
                ends_near_ge = 1 if (ge - chain[-1]) <= 4096 else 0
                score = (starts_near_gs + ends_near_ge) * 10_000_000 + covered
                if score > best_score:
                    best_score = score
                    best_prog = (chain, step)
    return best_prog


def infer_block_geometry(flash_bytes: bytes, bs: int, blen: int, screen_w: int = 128, screen_h: int = 160):
    """
    Given a medium block [bs, bs+blen), determine whether it is a multi-frame animation
    (e.g. 32x 128x35, 32x 118x32) or a single static image, scoring all exact factorizations
    by vertical row coherence + inter-frame correlation so true dimensions beat sheared aliases.
    """
    if blen < 512 or (blen & 1) != 0:
        return None
    px_tot = blen // 2

    w_est, _ = detect_width(flash_bytes[bs : min(bs + blen, bs + 24576)], min_w=24, max_w=screen_w)

    best_anim = None
    best_anim_score = -1.0

    for cand_n in (32, 42, 30, 28, 24, 20, 18, 16, 15, 14, 12, 10, 8, 6, 4, 3, 2):
        if px_tot % cand_n != 0:
            continue
        fpx = px_tot // cand_n
        if fpx < 256 or fpx > screen_w * screen_h:
            continue

        cand_widths = set()
        for w in range(24, min(screen_w, fpx // 10) + 1):
            if fpx % w == 0:
                h = fpx // w
                if 10 <= h <= screen_h:
                    cand_widths.add(w)

        if not cand_widths:
            continue

        stride = fpx * 2
        fc = frame_pair_corr(flash_bytes, bs, bs + stride, stride)
        if fc < 0.35:
            continue

        first_frame = flash_bytes[bs : bs + stride]
        for w in cand_widths:
            h = fpx // w
            c_w, best_other_w, best_other_c = row_autocorr_score(first_frame, w, h)
            bonus = (0.08 if w == screen_w else 0.0) + (0.08 if w_est is not None and w == w_est else 0.0)
            shear_pen = -0.30 if (best_other_w != w and best_other_c > c_w + 0.14 and c_w < 0.65) else 0.0
            score = c_w + 0.55 * fc + bonus + shear_pen
            if score > best_anim_score:
                best_anim_score = score
                best_anim = (w, h, cand_n, stride)

    if best_anim is not None and best_anim_score >= 0.55:
        return best_anim

    if w_est is not None:
        h_est = detect_animation_height(flash_bytes[bs : min(bs + blen, bs + 65536)], w_est, min_h=12, max_h=screen_h)
        if h_est:
            stride = w_est * h_est * 2
            cand_n = blen // stride
            if cand_n >= 2:
                return (w_est, h_est, cand_n, stride)

    # Single static image fallback if block fits within screen dimensions
    if px_tot <= screen_w * screen_h:
        best_static = None
        best_sc = -1.0
        for w in range(24, screen_w + 1):
            if px_tot % w == 0:
                h = px_tot // w
                if 16 <= h <= screen_h:
                    c_w, _, _ = row_autocorr_score(flash_bytes[bs : bs + blen], w, h)
                    bonus = (0.05 if w == screen_w else 0.0) + (0.05 if w_est is not None and w == w_est else 0.0)
                    if c_w + bonus > best_sc:
                        best_sc = c_w + bonus
                        best_static = (w, h, 1, blen)
        if best_static is not None and best_sc >= 0.25:
            return best_static

    return None


def scan_fullscreen_and_banners(mcu_bytes: bytes, flash_bytes: bytes, icon_assets: list,
                                screen_w: int = 128, screen_h: int = 160, verbose: bool = False):
    """
    Discovers assets NOT listed in {w, h, addr} icon tables:
      1. Leading static backgrounds (128x160 = 0xA000, or custom header image like 128x100)
      2. Full-screen puff animations (e.g. 2 x 42f or 2 x 27f of 128x160, stride 0xA000)
      3. Idle banner animations (e.g. 2 x 32f of 128x35 or 118x32)
    """
    flash_size = len(flash_bytes)
    _, start_off = detect_ascii_header(flash_bytes)
    frame_bytes = screen_w * screen_h * 2  # 0xA000 for 128x160

    end_limit = flash_size - 4096 if flash_size >= 0x10000 else flash_size
    lits = extract_mcu_flash_literals(mcu_bytes, start_off, end_limit)
    lit_set = set(lits)

    extra_assets = []
    known = list(icon_assets)

    # 1. Leading static backgrounds before first icon
    first_icon = min((a["offset"] for a in icon_assets), default=end_limit)
    bg_off = start_off
    bg_idx = 0
    while bg_off + frame_bytes <= first_icon and bg_idx < 4:
        chunk = flash_bytes[bg_off : bg_off + frame_bytes]
        if is_erased(chunk):
            break
        c_w, _, _ = row_autocorr_score(chunk, screen_w, screen_h)
        if c_w >= 0.25 or bg_off in lit_set or bg_off == start_off:
            bg_name = ["Normal_BG", "Boost_BG", "Extra_BG_2", "Extra_BG_3"][bg_idx]
            a = {
                "offset": bg_off,
                "length": frame_bytes,
                "w": screen_w,
                "h": screen_h,
                "frames": 1,
                "category": bg_name,
                "kind": "background",
            }
            extra_assets.append(a)
            known.append(a)
            bg_off += frame_bytes
            bg_idx += 1
        else:
            break

    # If leading region before first_icon is smaller than 0xA000 (e.g. 25,600 B = 128x100), auto-infer it
    if bg_idx == 0 and first_icon > start_off and (first_icon - start_off) >= 4096:
        lead_len = first_icon - start_off
        geom = infer_block_geometry(flash_bytes, start_off, lead_len, screen_w, screen_h)
        if geom is not None:
            gw, gh, gn, gstride = geom
            a = {
                "offset": start_off,
                "length": gn * gstride,
                "w": gw,
                "h": gh,
                "frames": gn,
                "stride": gstride,
                "category": "Header_BG",
                "kind": "background" if gn == 1 else "animation",
            }
            extra_assets.append(a)
            known.append(a)

    # 2. Scan remaining unclaimed gaps
    gaps = find_unclaimed_gaps(flash_bytes, known, start_off, end_limit)
    anim_counter = 0
    banner_counter = 0

    idx_g = 0
    while idx_g < len(gaps):
        gs, ge = gaps[idx_g]
        idx_g += 1
        gap_len = ge - gs
        gap_lits = [x for x in lits if gs <= x < ge]
        if verbose:
            print(f"    [GAP] 0x{gs:06X}..0x{ge:06X} ({gap_len} B), MCU literals={[hex(x) for x in gap_lits]}")

        # --- Case A: Full-screen animations (stride = frame_bytes = 0xA000) ---
        fs_candidates = []
        for a1 in gap_lits:
            if a1 + 2 * frame_bytes > ge + 512:
                continue
            fc = frame_pair_corr(flash_bytes, a1, a1 + frame_bytes, frame_bytes)
            if fc < 0.35:
                continue
            c_w, _, _ = row_autocorr_score(flash_bytes[a1 : a1 + frame_bytes], screen_w, screen_h)
            if c_w < 0.20:
                continue
            fs_candidates.append(a1)

        # Keep starts aligned modulo frame_bytes to another start, a literal end-marker, or ge
        end_markers = gap_lits + [ge]
        fs_starts = []
        fs_end_limit = ge
        for a1 in fs_candidates:
            aligns_next = any((a2 - a1) >= 2 * frame_bytes and (a2 - a1) % frame_bytes == 0 for a2 in fs_candidates)
            aligns_prev = any((a1 - a0) >= 2 * frame_bytes and (a1 - a0) % frame_bytes == 0 for a0 in fs_starts)
            matching_ends = [
                em for em in end_markers
                if (em - a1) >= 2 * frame_bytes
                and (((em - a1) % frame_bytes) <= 256 or (frame_bytes - ((em - a1) % frame_bytes)) <= 256)
            ]
            if aligns_next or aligns_prev or matching_ends:
                if not fs_starts or (a1 >= fs_starts[-1] + 2 * frame_bytes and (a1 - fs_starts[-1]) % frame_bytes == 0):
                    fs_starts.append(a1)
                    if matching_ends:
                        fs_end_limit = max(matching_ends)

        if not fs_starts and gap_len >= 4 * frame_bytes:
            fc = frame_pair_corr(flash_bytes, gs, gs + frame_bytes, frame_bytes)
            c_w, _, _ = row_autocorr_score(flash_bytes[gs : gs + frame_bytes], screen_w, screen_h)
            if fc >= 0.45 and c_w >= 0.25:
                fs_starts.append(gs)

        if fs_starts:
            # Re-queue leading sub-gap before fs_starts[0] WITHOUT trimming exact right boundary fs_starts[0]
            if fs_starts[0] - gs >= 8192:
                lead_s, _ = trim_erased_edges(flash_bytes, gs, fs_starts[0], trim_right=False)
                if fs_starts[0] - lead_s >= 8192:
                    gaps.append((lead_s, fs_starts[0]))

            for k, a_start in enumerate(fs_starts):
                a_end = fs_starts[k + 1] if (k + 1 < len(fs_starts)) else fs_end_limit
                n_frames = (a_end - a_start + 256) // frame_bytes
                while n_frames > 0 and (
                    a_start + n_frames * frame_bytes > flash_size
                    or is_erased(flash_bytes[a_start + (n_frames - 1) * frame_bytes : a_start + n_frames * frame_bytes])
                ):
                    n_frames -= 1
                if n_frames < 2:
                    continue

                # If 1 literal covers a combined multi-animation block (e.g. 54f = 2x27f or 84f = 2x42f),
                # split at a strong midpoint scene-cut correlation dip
                sub_anims = [(a_start, n_frames)]
                if len(fs_starts) == 1 and n_frames >= 20 and (n_frames % 2 == 0):
                    corrs = [
                        frame_pair_corr(
                            flash_bytes,
                            a_start + f * frame_bytes,
                            a_start + (f + 1) * frame_bytes,
                            frame_bytes,
                        )
                        for f in range(n_frames - 1)
                    ]
                    mid = n_frames // 2 - 1
                    med_corr = float(np.median(corrs))
                    if corrs[mid] < med_corr - 0.20:
                        sub_anims = [
                            (a_start, n_frames // 2),
                            (a_start + (n_frames // 2) * frame_bytes, n_frames // 2),
                        ]

                for sa_off, sa_frames in sub_anims:
                    names = ["Normal_Puff_Anim", "Boost_Puff_Anim"]
                    cat = names[anim_counter] if anim_counter < len(names) else f"FullScreen_Anim_{anim_counter}"
                    anim_counter += 1
                    extra_assets.append({
                        "offset": sa_off,
                        "length": sa_frames * frame_bytes,
                        "w": screen_w,
                        "h": screen_h,
                        "frames": sa_frames,
                        "stride": frame_bytes,
                        "category": cat,
                        "kind": "animation",
                    })
            continue

        # --- Case B: Medium / Banner gap ---
        if gap_len >= 16384:
            prog = find_equal_step_splits(gap_lits, gs, ge, min_block=16384)
            if prog is not None:
                chain, step = prog
                if verbose:
                    print(f"    [BANNER-PROG] {len(chain)-1} equal blocks of 0x{step:X}: {[hex(x) for x in chain]}")
                sub_blocks = [(chain[i], chain[i + 1]) for i in range(len(chain) - 1)]
            else:
                sub_blocks = [(gs, ge)]

            for bs, be in sub_blocks:
                blen = be - bs
                geom = infer_block_geometry(flash_bytes, bs, blen, screen_w, screen_h)
                if geom is not None:
                    bw, bh, bn, bstride = geom
                    bnames = ["Normal_Idle_Banner", "Boost_Idle_Banner"]
                    cat = bnames[banner_counter] if banner_counter < len(bnames) else f"Idle_Banner_{banner_counter}"
                    banner_counter += 1
                    extra_assets.append({
                        "offset": bs,
                        "length": bn * bstride,
                        "w": bw,
                        "h": bh,
                        "frames": bn,
                        "stride": bstride,
                        "category": cat,
                        "kind": "banner" if bn > 1 else "icon",
                    })

    all_assets = sorted(icon_assets + extra_assets, key=lambda e: e["offset"])
    return all_assets


# ---------- Method 2: Blind Raw Flash Autocorrelation Scanner ----------

def detect_width(raw: bytes, min_w: int = 10, max_w: int = 160):
    """Estimate image row width W (in pixels) via horizontal-gradient autocorrelation."""
    y = bytes_to_luma(raw)
    if len(y) < max_w * 4 or np.std(y) < 2.0:
        return None, 0.0

    dx = np.diff(y)
    dx -= dx.mean()
    if np.linalg.norm(dx) < 1e-3:
        return None, 0.0

    n = 1 << (len(dx) * 2 - 1).bit_length()
    fft = np.fft.rfft(dx, n=n)
    ac = np.fft.irfft(fft * np.conj(fft), n=n)[: max_w + 2]
    ac /= ac[0] + 1e-9

    scores = ac[min_w : max_w + 1]
    best_val = float(np.max(scores))
    if best_val < 0.20:
        return None, best_val

    for w in range(min_w, max_w + 1):
        val = ac[w]
        if val >= 0.80 * best_val and val >= ac[w - 1] and val >= ac[w + 1]:
            return w, float(val)

    return int(np.argmax(scores) + min_w), best_val


def detect_animation_height(raw: bytes, w: int, min_h: int = 12, max_h: int = 160):
    """If a region contains repeated animation frames of width W, find frame height H."""
    y = bytes_to_luma(raw)
    num_rows = len(y) // w
    if num_rows < min_h * 2:
        return None

    rows = y[: num_rows * w].reshape((num_rows, w))
    max_test_h = min(max_h, num_rows // 2)

    best_h = None
    best_corr = 0.0
    for h in range(min_h, max_test_h + 1):
        a = rows[:-h].ravel()
        b = rows[h:].ravel()
        a_std = a - a.mean()
        b_std = b - b.mean()
        denom = float(np.linalg.norm(a_std) * np.linalg.norm(b_std))
        if denom < 1e-6:
            continue
        corr = float(np.dot(a_std, b_std) / denom)
        if corr > best_corr:
            best_corr = corr
            best_h = h

    if best_h is not None and best_corr >= 0.72:
        return best_h
    return None


def scan_blind(flash_bytes: bytes, chunk_size: int = 4096):
    hdr, start_off = detect_ascii_header(flash_bytes)
    if hdr:
        print(f"[+] Detected 8-byte ASCII header: {hdr!r} -> starting at 0x00008")

    segments = []
    pos = start_off
    flash_len = len(flash_bytes)

    while pos + chunk_size <= flash_len:
        chunk = flash_bytes[pos : pos + chunk_size]
        if is_erased(chunk):
            pos += chunk_size
            continue

        w, conf = detect_width(chunk)
        if w is not None:
            if segments and segments[-1]["w"] == w and segments[-1]["end"] == pos:
                segments[-1]["end"] = pos + chunk_size
            else:
                segments.append({"start": pos, "end": pos + chunk_size, "w": w, "conf": conf})
        pos += chunk_size

    assets = []
    for seg_idx, seg in enumerate(segments):
        s, e, w = seg["start"], seg["end"], seg["w"]
        region = flash_bytes[s:e]
        anim_h = detect_animation_height(region, w)

        if anim_h:
            frame_bytes = w * anim_h * 2
            n_frames = (e - s) // frame_bytes
            assets.append({
                "offset": s,
                "length": n_frames * frame_bytes,
                "w": w,
                "h": anim_h,
                "frames": n_frames,
                "stride": frame_bytes,
                "category": f"AutoAnim_{seg_idx}_{w}x{anim_h}",
                "kind": "animation",
            })
        else:
            h = min(160, (e - s) // (w * 2))
            if h >= 8:
                assets.append({
                    "offset": s,
                    "length": w * h * 2,
                    "w": w,
                    "h": h,
                    "frames": 1,
                    "category": f"AutoImg_{seg_idx}_{w}x{h}",
                    "kind": "icon",
                })

    return assets


# ---------- Export & Re-Injection ----------

def export_assets(flash_bytes: bytes, assets: list, out_dir: Path, gif_ms: int = 50):
    out_dir.mkdir(parents=True, exist_ok=True)
    manifest = []
    vscode_lines = ["const map = ["]
    static_count = 0
    anim_count = 0
    total_frames = 0

    for idx, a in enumerate(assets):
        off, w, h = a["offset"], a["w"], a["h"]
        n_frames = int(a.get("frames", 1))
        stride = int(a.get("stride", w * h * 2))

        if n_frames <= 1:
            length = w * h * 2
            if off + length > len(flash_bytes):
                continue
            fname = f"{idx:03d}_0x{off:06X}_{w}x{h}_{a['category']}.png"
            img = decode_rgb565_be(flash_bytes[off : off + length], w, h)
            img.save(out_dir / fname)
            static_count += 1
            total_frames += 1

            manifest.append({
                "idx": idx,
                "file": fname,
                "offset": f"0x{off:06X}",
                "length": f"0x{length:04X}",
                "w": w,
                "h": h,
                "frames": 1,
                "category": a["category"],
            })
            vscode_lines.append(
                f"  {{ idx:{idx}, offset:0x{off:06X}, length:0x{length:04X}, w:{w}, h:{h}, frames:1, category:'{a['category']}' }},"
            )
        else:
            anim_dir = out_dir / "animations" / f"{idx:03d}_0x{off:06X}_{a['category']}"
            anim_dir.mkdir(parents=True, exist_ok=True)
            pil_frames = []

            for f in range(n_frames):
                foff = off + f * stride
                if foff + stride > len(flash_bytes):
                    break
                img = decode_rgb565_be(flash_bytes[foff : foff + stride], w, h)
                pil_frames.append(img)
                rel_path = f"animations/{anim_dir.name}/frame_{f:02d}.png"
                img.save(out_dir / rel_path)
                total_frames += 1

                manifest.append({
                    "idx": idx,
                    "frame": f,
                    "file": rel_path,
                    "offset": f"0x{foff:06X}",
                    "length": f"0x{stride:04X}",
                    "w": w,
                    "h": h,
                    "frames": n_frames,
                    "category": f"{a['category']}_f{f:02d}",
                })

            if pil_frames:
                gif_name = f"{idx:03d}_0x{off:06X}_{w}x{h}_{a['category']}_{len(pil_frames)}f.gif"
                pil_frames[0].save(
                    out_dir / gif_name,
                    save_all=True,
                    append_images=pil_frames[1:],
                    duration=gif_ms,
                    loop=0,
                )
                anim_count += 1
                vscode_lines.append(
                    f"  {{ idx:{idx}, offset:0x{off:06X}, length:0x{len(pil_frames) * stride:06X}, w:{w}, h:{h}, frames:{len(pil_frames)}, stride:0x{stride:04X}, category:'{a['category']}' }},"
                )

    vscode_lines.append("];")
    (out_dir / "manifest.json").write_text(json.dumps(manifest, indent=2))
    (out_dir / "vscode_map.js").write_text("\n".join(vscode_lines))

    hdr, _ = detect_ascii_header(flash_bytes)
    hdr_note = f" [{hdr}]" if hdr else ""
    print(
        f"[+]{hdr_note} Exported {static_count} static PNGs + {anim_count} animations "
        f"({total_frames} total frames) + manifest.json + vscode_map.js -> {out_dir}"
    )


def inject_assets(flash_bytes: bytearray, manifest_path: Path, out_bin: Path):
    manifest = json.loads(manifest_path.read_text())
    base_dir = manifest_path.parent
    patched = 0

    for entry in manifest:
        img_path = base_dir / entry["file"]
        if not img_path.exists():
            continue
        off = int(entry["offset"], 16)
        w, h = int(entry["w"]), int(entry["h"])
        raw = encode_rgb565_be(Image.open(img_path), w, h)
        flash_bytes[off : off + len(raw)] = raw
        patched += 1

    out_bin.write_bytes(flash_bytes)
    print(f"[+] Patched {patched} images/frames into {out_bin} ({len(flash_bytes)} bytes)")


def main():
    p = argparse.ArgumentParser(description="SPI Flash RGB565 Auto-Detector, Animator & Editor")
    sub = p.add_subparsers(dest="cmd", required=True)

    p_fw = sub.add_parser("scan-fw", help="Extract exact icons, backgrounds, banners & animations from MCU + SPI flash")
    p_fw.add_argument("mcu_bin", type=Path)
    p_fw.add_argument("flash_bin", type=Path)
    p_fw.add_argument("-o", "--out", type=Path, default=Path("extracted_fw"))
    p_fw.add_argument("--screen", default="128x160", help="Target TFT dimensions WxH (default: 128x160)")
    p_fw.add_argument("--gif-ms", type=int, default=50, help="Preview GIF frame duration in ms (default: 50)")
    p_fw.add_argument("-v", "--verbose", action="store_true", help="Print table filtering & flash gap diagnostics")

    p_bl = sub.add_parser("scan-blind", help="Blindly detect RGB565 images from raw SPI flash")
    p_bl.add_argument("flash_bin", type=Path)
    p_bl.add_argument("-o", "--out", type=Path, default=Path("extracted_blind"))
    p_bl.add_argument("--gif-ms", type=int, default=50)

    p_in = sub.add_parser("inject", help="Re-pack edited PNGs from manifest.json into a new flash binary")
    p_in.add_argument("flash_bin", type=Path)
    p_in.add_argument("manifest", type=Path)
    p_in.add_argument("-o", "--out", type=Path, default=Path("flash_patched.bin"))

    args = p.parse_args()

    if args.cmd == "scan-fw":
        sw, sh = (int(x) for x in args.screen.lower().split("x"))
        mcu_bytes = args.mcu_bin.read_bytes()
        flash_bytes = args.flash_bin.read_bytes()
        icons = scan_mcu_tables(mcu_bytes, flash_bytes, screen_w=sw, screen_h=sh, verbose=args.verbose)
        assets = scan_fullscreen_and_banners(mcu_bytes, flash_bytes, icons, screen_w=sw, screen_h=sh, verbose=args.verbose)
        export_assets(flash_bytes, assets, args.out, gif_ms=args.gif_ms)
    elif args.cmd == "scan-blind":
        flash_bytes = args.flash_bin.read_bytes()
        assets = scan_blind(flash_bytes)
        export_assets(flash_bytes, assets, args.out, gif_ms=args.gif_ms)
    elif args.cmd == "inject":
        flash_bytes = bytearray(args.flash_bin.read_bytes())
        inject_assets(flash_bytes, args.manifest, args.out)


if __name__ == "__main__":
    main()
