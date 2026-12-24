#!/usr/bin/env python3
"""Upload a firmware .bin to the N32G031 SPI-staged serial updater."""
import argparse
import struct
import sys
import time
import zlib
import serial

SYNC     = b"\xAA\x55"
CMD_HELLO  = 0x01
CMD_DATA   = 0x02
CMD_COMMIT = 0x03

MIN_SIZE = 15360  # 15 KB safety floor
MAX_SIZE = 65536  # 64 KB N32G031K8 Flash

def crc16_ccitt(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if (crc & 0x8000) else (crc << 1) & 0xFFFF
    return crc

def send_frame(ser, cmd: int, payload: bytes, timeout=2.0, retries=5):
    body = bytes([cmd]) + payload
    frame = SYNC + body + struct.pack("<H", crc16_ccitt(body))
    for attempt in range(1, retries + 1):
        ser.reset_input_buffer()
        ser.write(frame)
        ser.flush()
        ser.timeout = timeout
        r = ser.read(1)
        if r == b"K":
            return
        if r == b"E":
            code = ser.read(1).decode("ascii", errors="replace")
            raise RuntimeError(f"MCU rejected cmd 0x{cmd:02X} with error '{code}'")
        print(f"  [retry {attempt}/{retries} on cmd 0x{cmd:02X}, got={r!r}]")
        time.sleep(0.1)
    raise RuntimeError(f"No ACK on cmd 0x{cmd:02X} after {retries} retries")

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("port", help="Serial port (e.g. /dev/ttyACM0)")
    ap.add_argument("binfile", help="Path to ReFlasher.bin")
    ap.add_argument("--baud", type=int, default=57600)
    args = ap.parse_args()

    raw = open(args.binfile, "rb").read()
    if len(raw) < MIN_SIZE or len(raw) > MAX_SIZE:
        sys.exit(f"ERROR: {args.binfile} is {len(raw)} B (must be {MIN_SIZE}..{MAX_SIZE} B).")

    # Pad to 4-byte word boundary with 0xFF
    if len(raw) % 4:
        raw += b"\xFF" * (4 - (len(raw) % 4))

    init_sp, reset_vec = struct.unpack_from("<II", raw, 0)
    if not (0x20000100 <= init_sp <= 0x20002000 and (init_sp & 3) == 0):
        sys.exit(f"ERROR: Bad Initial SP 0x{init_sp:08X} — wrong binary?")
    if not (0x080000C0 <= reset_vec < 0x08000000 + len(raw) and (reset_vec & 1) == 1):
        sys.exit(f"ERROR: Bad Reset Vector 0x{reset_vec:08X} — wrong binary?")

    img_crc = zlib.crc32(raw) & 0xFFFFFFFF
    print(f"Image: {args.binfile} ({len(raw)} B, CRC32=0x{img_crc:08X}, SP=0x{init_sp:08X}, RV=0x{reset_vec:08X})")

    with serial.Serial(args.port, args.baud, timeout=1.0) as ser:
        t0 = time.time()
        print("Sending HELLO...")
        send_frame(ser, CMD_HELLO, struct.pack("<II", len(raw), img_crc), timeout=2.0)

        seq = 0
        for off in range(0, len(raw), 512):
            chunk = raw[off:off + 512]
            payload = struct.pack("<HH", seq, len(chunk)) + chunk
            # Longer timeout on 4 KB boundaries to cover SPI sector erase
            tmo = 1.5 if (off % 4096 == 0) else 0.6
            send_frame(ser, CMD_DATA, payload, timeout=tmo)
            seq += 1
            pct = int(((off + len(chunk)) * 100) / len(raw))
            print(f"\rStaged {off + len(chunk)}/{len(raw)} B ({pct}%)", end="", flush=True)

        print("\nVerifying SPI CRC32 and flashing internal MCU Flash...")
        send_frame(ser, CMD_COMMIT, b"", timeout=5.0, retries=1)
        print(f"SUCCESS in {time.time() - t0:.1f}s — MCU is flashing from SRAM and rebooting!")

if __name__ == "__main__":
    main()
