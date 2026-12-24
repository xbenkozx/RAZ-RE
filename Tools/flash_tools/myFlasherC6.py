import os
import time
import socket
import struct
import argparse
from enum import Enum

# --- RAZ Vape SRAM Addresses ---
DATA_BUFFER_ADDR    = 0x20000015
LEVEL_BUFFER_ADDR   = 0x20001071
STATUS_REG_ADDR     = 0x2000116C
WRITE_FLAG_ADDR     = 0x20001170
LVL_RESET_FLAG_ADDR = 0x2000107C
CONTINUE_FLAG_ADDR  = 0x20001018
PAGE_ADDR           = 0x20001084
MAINRAN_ADDR        = 0x20001081

# --- MCU Memory Map ---
MCU_PROGMEM_ADDR    = 0x08000000
MCU_PROGMEM_LEN     = 0x10000    # 64 KB
MCU_SRAM_ADDR       = 0x20000000
MCU_SRAM_LEN        = 0x2000     # 8 KB

# --- External SPI NOR Flash ---
FLASH_BLOCKS        = 1024
FLASH_BLOCK_SIZE    = 4096

class StatusValues(Enum):
    IDLE               = 0
    READY              = 1
    STARTING           = 2
    LEVEL_RESET        = 3
    START_WRITE        = 4
    WRITE_DONE         = 5
    START_READ         = 6
    READ_DONE          = 7
    OPERATION_COMPLETE = 8


class ESP32SWDLink:
    """Drop-in Wi-Fi replacement for pylink.JLink() + J-Link Commander scripts."""
    CMD_CONNECT      = 0x01
    CMD_HALT         = 0x02
    CMD_GO           = 0x03
    CMD_RESET        = 0x04
    CMD_UNLOCK_FLASH = 0x05
    CMD_MASS_ERASE   = 0x06
    CMD_READ_MEM     = 0x10
    CMD_WRITE_MEM    = 0x11
    CMD_PROG_FLASH   = 0x12

    def __init__(self, host="n32-swd-bridge.local", port=3336, timeout=10.0):
        self.sock = socket.create_connection((host, port), timeout=timeout)
        self.sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)

    def _recv_exact(self, length):
        buf = bytearray()
        while len(buf) < length:
            chunk = self.sock.recv(length - len(buf))
            if not chunk:
                raise ConnectionError("ESP32 RPC connection closed")
            buf.extend(chunk)
        return bytes(buf)

    def _cmd(self, cmd_id, addr=0, length=0, payload=b""):
        hdr = struct.pack("<BII", cmd_id, addr, length)
        self.sock.sendall(hdr + payload)
        status, resp_len = struct.unpack("<BI", self._recv_exact(5))
        resp_data = self._recv_exact(resp_len) if resp_len > 0 else b""
        if status != 0:
            raise RuntimeError(f"SWD Command 0x{cmd_id:02X} failed at 0x{addr:08X}")
        return resp_data

    def connect(self):
        dpidr = struct.unpack("<I", self._cmd(self.CMD_CONNECT))[0]
        print(f"Connected to N32G031 over Wi-Fi! DPIDR: 0x{dpidr:08X}")
        return dpidr

    def halt(self):
        self._cmd(self.CMD_HALT)

    def restart(self):
        self._cmd(self.CMD_GO)

    def reset(self):
        self._cmd(self.CMD_RESET)

    def unlock_flash(self):
        self._cmd(self.CMD_UNLOCK_FLASH)

    def mass_erase_flash(self):
        self._cmd(self.CMD_MASS_ERASE)

    # --- pylink-compatible memory R/W methods ---
    def memory_read8(self, addr, num_bytes):
        out = bytearray()
        offset = 0
        while offset < num_bytes:
            chunk = min(4096, num_bytes - offset)
            out.extend(self._cmd(self.CMD_READ_MEM, addr + offset, chunk))
            offset += chunk
        return list(out)

    def memory_write8(self, addr, byte_list):
        data = bytes(byte_list)
        offset = 0
        while offset < len(data):
            chunk = data[offset:offset + 4096]
            self._cmd(self.CMD_WRITE_MEM, addr + offset, len(chunk), chunk)
            offset += len(chunk)

    def memory_read16(self, addr, num_halfwords):
        raw = bytes(self.memory_read8(addr, num_halfwords * 2))
        return list(struct.unpack(f"<{num_halfwords}H", raw))

    def memory_write16(self, addr, halfword_list):
        raw = struct.pack(f"<{len(halfword_list)}H", *halfword_list)
        self.memory_write8(addr, raw)

    # --- J-Link Commander SaveBin / loadfile Equivalents ---
    def save_bin(self, file_path, start_addr, length, halt_first=False):
        if halt_first:
            self.halt()
        print(f"Saving {length} bytes from 0x{start_addr:08X} -> {file_path}...")
        raw = bytes(self.memory_read8(start_addr, length))
        with open(file_path, "wb") as f:
            f.write(raw)
        if halt_first:
            self.restart()
        print(f"Saved {len(raw)} bytes to {file_path}")

    def load_file_mcu_flash(self, file_path, start_addr=MCU_PROGMEM_ADDR):
        with open(file_path, "rb") as f:
            fw = f.read()
        print(f"Unlocking & Mass-Erasing N32G031 Flash for {file_path} ({len(fw)} bytes)...")
        self.mass_erase_flash()
        offset = 0
        while offset < len(fw):
            chunk = fw[offset:offset + 1024]
            self._cmd(self.CMD_PROG_FLASH, start_addr + offset, len(chunk), chunk)
            offset += len(chunk)
            print(f"Flashed {offset}/{len(fw)} bytes...")
        self.reset()
        self.restart()
        print("MCU Flash programming complete!")

    def close(self):
        self.sock.close()


def dump_spi_flash(jlink, file_path):
    print(f"Dumping 4MB SPI Flash -> {file_path}")
    start_time = time.time()
    jlink.memory_write8(CONTINUE_FLAG_ADDR, [1])

    while jlink.memory_read8(STATUS_REG_ADDR, 1)[0] != StatusValues.READ_DONE.value:
        time.sleep(0.05)

    data = bytearray()
    for block in range(FLASH_BLOCKS):
        block_start = time.time()
        while jlink.memory_read8(STATUS_REG_ADDR, 1)[0] != StatusValues.READ_DONE.value:
            time.sleep(0.02)

        d = bytes(jlink.memory_read8(DATA_BUFFER_ADDR, FLASH_BLOCK_SIZE))
        data.extend(d)
        jlink.memory_write16(PAGE_ADDR, [block + 1])
        elapsed_ms = int((time.time() - block_start) * 1000)
        print(f"Block {block + 1}/{FLASH_BLOCKS} ({elapsed_ms} ms) {d[:8].hex()}...")

    with open(file_path, "wb") as f:
        f.write(data)
    jlink.memory_write8(STATUS_REG_ADDR, [StatusValues.OPERATION_COMPLETE.value])
    print(f"SPI Flash dump complete in {time.time() - start_time:.1f}s")


def upload_spi_flash(jlink, file_path):
    with open(file_path, "rb") as f:
        buffer = f.read()

    print(f"Uploading {len(buffer)} bytes -> 4MB SPI Flash...")
    jlink.memory_write8(WRITE_FLAG_ADDR, [1])
    jlink.memory_write8(CONTINUE_FLAG_ADDR, [1])

    print("Waiting for SPI Flash erase...")
    while jlink.memory_read8(STATUS_REG_ADDR, 1)[0] != StatusValues.WRITE_DONE.value:
        time.sleep(0.1)

    for block in range(FLASH_BLOCKS):
        w_start = time.time()
        bl_data = buffer[block * FLASH_BLOCK_SIZE:(block + 1) * FLASH_BLOCK_SIZE]
        # Fast single-packet 4096-byte burst write to 0x20000015
        jlink.memory_write8(DATA_BUFFER_ADDR, bl_data)
        jlink.memory_write8(STATUS_REG_ADDR, [StatusValues.START_WRITE.value])

        while True:
            st = jlink.memory_read8(STATUS_REG_ADDR, 1)[0]
            if st in (StatusValues.WRITE_DONE.value, StatusValues.OPERATION_COMPLETE.value):
                break
            time.sleep(0.02)
        print(f"Wrote Block {block + 1}/{FLASH_BLOCKS} ({int((time.time() - w_start) * 1000)} ms)")

    jlink.memory_write8(CONTINUE_FLAG_ADDR, [0])
    print("SPI Flash upload complete!")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="ESP32 Wi-Fi SWD Flasher for N32G031 / RAZ")
    parser.add_argument("action", choices=["dump", "upload", "dump-mcu", "flash-mcu", "dump-sram"])
    parser.add_argument("-f", "--file", type=str, required=True, help="Input/Output binary file")
    parser.add_argument("--host", type=str, default="n32-swd-bridge.local", help="ESP32 hostname or IP")
    args = parser.parse_args()

    probe = ESP32SWDLink(host=args.host)
    try:
        probe.connect()
        if args.action == "dump":
            dump_spi_flash(probe, args.file)
        elif args.action == "upload":
            upload_spi_flash(probe, args.file)
        elif args.action == "dump-mcu":
            # Equivalent to: SaveBin XD0011_MM.binF 08000000 FFFF
            probe.save_bin(args.file, MCU_PROGMEM_ADDR, MCU_PROGMEM_LEN)
        elif args.action == "flash-mcu":
            # Equivalent to: Unlock + MER + loadfile RAZ250000.BIN 08000000
            probe.load_file_mcu_flash(args.file, MCU_PROGMEM_ADDR)
        elif args.action == "dump-sram":
            # Equivalent to: HALT + SaveBin XD0011_F.sram.bin 20000000 1FFF + go
            probe.save_bin(args.file, MCU_SRAM_ADDR, MCU_SRAM_LEN, halt_first=True)
    finally:
        probe.close()
