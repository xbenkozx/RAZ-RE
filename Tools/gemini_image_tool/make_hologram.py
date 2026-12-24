#!/usr/bin/env python3
"""
128x160 Computer-Generated Hologram (Gerchberg-Saxton) for stripped XD0011/NV3029 SLM.

Examples:
  # Phase-only (1 polarizer peeled), off-axis to dodge residual DC spot:
  python3 make_hologram.py target.png --mode phase --channel green -o out_dir

  # Amplitude grayscale (2 polarizers intact):
  python3 make_hologram.py target.png --mode amp_gray --off-axis -o out_dir
"""

import argparse
from pathlib import Path
import numpy as np
from PIL import Image

W, H, N = 128, 160, 256
X0, Y0 = (N - W) // 2, (N - H) // 2


def encode_rgb565_be(rgb: np.ndarray) -> bytes:
    r5 = (rgb[:, :, 0].astype(np.uint16) >> 3) & 0x1F
    g6 = (rgb[:, :, 1].astype(np.uint16) >> 2) & 0x3F
    b5 = (rgb[:, :, 2].astype(np.uint16) >> 3) & 0x1F
    return ((r5 << 11) | (g6 << 5) | b5).astype(">u2").tobytes()


def generate_cgh(
    img_path: Path,
    mode: str = "phase",
    off_axis: bool = True,
    iters: int = 50,
    invert: bool = False,
    focus_m: float = 0.0,
    lambda_nm: float = 532.0,
    pitch_um: float = 200.0,
    stroke_pi: float = 2.0,
    channel: str = "green",
    seed: int = 42,
):
    src = Image.open(img_path).convert("L")
    tgt = np.zeros((N, N), dtype=np.float64)

    if off_axis:
        box_w, box_h, bx, by = 80, 80, 148, 28
    else:
        box_w, box_h, bx, by = W, H, X0, Y0

    # Aspect-preserving fit inside target box
    sc = min(box_w / src.width, box_h / src.height)
    nw, nh = max(1, int(round(src.width * sc))), max(1, int(round(src.height * sc)))
    resized = np.asarray(src.resize((nw, nh), Image.Resampling.LANCZOS), dtype=np.float64) / 255.0
    if invert:
        resized = 1.0 - resized
    ox = bx + (box_w - nw) // 2
    oy = by + (box_h - nh) // 2
    tgt[oy : oy + nh, ox : ox + nw] = resized

    tgt_fft = np.fft.ifftshift(tgt)
    slm_mask = np.zeros((N, N), dtype=np.float64)
    slm_mask[Y0 : Y0 + H, X0 : X0 + W] = 1.0

    rng = np.random.default_rng(seed)
    field_f = tgt_fft * np.exp(1j * rng.uniform(-np.pi, np.pi, (N, N)))

    for _ in range(iters):
        field_s = np.fft.ifft2(field_f)
        field_s = slm_mask * np.exp(1j * np.angle(field_s))
        field_f = np.fft.fft2(field_s)
        field_f = tgt_fft * np.exp(1j * np.angle(field_f))

    final_s = np.fft.ifft2(field_f)
    phase = np.angle(final_s[Y0 : Y0 + H, X0 : X0 + W])  # [-pi, pi]

    if focus_m > 0.05:
        yy, xx = np.mgrid[0:H, 0:W]
        r2 = ((xx - W / 2.0) ** 2 + (yy - H / 2.0) ** 2) * (pitch_um * 1e-6) ** 2
        phase = phase - (np.pi * r2) / ((lambda_nm * 1e-9) * focus_m)

    phase_wrapped = np.mod(phase, 2.0 * np.pi)

    if mode == "phase":
        slm_norm = phase_wrapped / (2.0 * np.pi)
    elif mode == "amp_gray":
        slm_norm = 0.5 + 0.5 * np.cos(phase_wrapped)
    else:
        slm_norm = (np.cos(phase_wrapped) >= 0.0).astype(np.float64)

    # Color channel mapping for 128x160 RGB565 LCD
    gray = np.clip(np.round(slm_norm * 255.0), 0, 255).astype(np.uint8)
    rgb = np.zeros((H, W, 3), dtype=np.uint8)
    if channel == "green":
        rgb[:, :, 1] = gray
    elif channel == "red":
        rgb[:, :, 0] = gray
    elif channel == "blue":
        rgb[:, :, 2] = gray
    else:
        rgb[:, :, 0] = rgb[:, :, 1] = rgb[:, :, 2] = gray

    # Simulate actual 6-bit quantized far-field laser reconstruction
    q = np.round(slm_norm * 63.0) / 63.0
    sim_s = np.zeros((N, N), dtype=np.complex128)
    sim_s[Y0 : Y0 + H, X0 : X0 + W] = np.exp(1j * (q * stroke_pi * np.pi)) if mode == "phase" else q
    inten = np.abs(np.fft.fftshift(np.fft.fft2(sim_s))) ** 2
    mask_no_dc = inten.copy()
    mask_no_dc[123:133, 123:133] = 0.0
    scale = max(1e-9, float(mask_no_dc.max()))
    sim_u8 = np.clip(np.round(((np.clip(inten / scale, 0, 1)) ** 0.55) * 255.0), 0, 255).astype(np.uint8)

    return rgb, sim_u8


def main():
    ap = argparse.ArgumentParser(description="Generate 128x160 Gerchberg-Saxton CGH for RAZ SLM")
    ap.add_argument("image", type=Path, help="Input target PNG/JPG")
    ap.add_argument("-o", "--out", type=Path, default=Path("cgh_out"))
    ap.add_argument("--mode", choices=["phase", "amp_gray", "amp_bin"], default="phase")
    ap.add_argument("--centered", action="store_true", help="Center target instead of off-axis quadrant")
    ap.add_argument("--iters", type=int, default=50)
    ap.add_argument("--invert", action="store_true", help="Invert dark-on-white input image")
    ap.add_argument("--focus", type=float, default=0.0, help="Optional Fresnel lens curvature in meters (0=inf)")
    ap.add_argument("--lambda-nm", type=float, default=532.0)
    ap.add_argument("--pitch-um", type=float, default=200.0)
    ap.add_argument("--stroke-pi", type=float, default=2.0, help="Simulated SLM phase stroke in multiples of pi")
    ap.add_argument("--channel", choices=["green", "gray", "red", "blue"], default="green")
    args = ap.parse_args()

    rgb, sim = generate_cgh(
        args.image,
        mode=args.mode,
        off_axis=not args.centered,
        iters=args.iters,
        invert=args.invert,
        focus_m=args.focus,
        lambda_nm=args.lambda_nm,
        pitch_um=args.pitch_um,
        stroke_pi=args.stroke_pi,
        channel=args.channel,
    )

    args.out.mkdir(parents=True, exist_ok=True)
    stem = args.image.stem
    Image.fromarray(rgb, "RGB").save(args.out / f"{stem}_{args.mode}_128x160.png")
    Image.fromarray(sim, "L").save(args.out / f"{stem}_{args.mode}_sim.png")
    (args.out / f"{stem}_{args.mode}_128x160_rgb565be.bin").write_bytes(encode_rgb565_be(rgb))
    print(f"[+] Wrote {stem}_{args.mode}_128x160.png, _sim.png, and _rgb565be.bin -> {args.out}")


if __name__ == "__main__":
    main()

