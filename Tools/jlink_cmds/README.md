# J-Link Commander & GDB Server Scripts

Helper scripts and command templates for dumping, unlocking, and flashing Nations Tech **N32G031K8** boards with a Segger J-Link over SWD.

## Files

| File | Description |
| :--- | :--- |
| `JlinkExe` | Quick command invocation for `JLinkExe -device N32G031K8 -if swd -speed 4000` |
| `JLinkGDBServerExe` | Launches `JLinkGDBServer` on TCP port `3333` |
| `DOWNLOADBIN.cmd.jlink` | J-Link Commander script to dump 64 KB internal MCU Flash (`0x08000000`, `0x10000`) |
| `download_SRAM.cmd.jlink` | J-Link Commander script to dump 8 KB SRAM (`0x20000000`, `0x2000`) |
| `upload.cmd.jlink` | Unlocks N32G031 FMC (`0x40022004`), mass-erases (`0x40022010`), and programs `0x08000000` |
| `cmd_maker.sh` | Shell helper for generating a `DOWNLOADBIN.cmd.jlink` script |

## N32G031 Flash Unlock Sequence (Reference)

```text
Connect
WRITE4 40022004 45670123
WRITE4 40022004 CDEF89AB
MEM32 40022010 1
WRITE4 40022010 4
WRITE4 40022010 44
MEM32 40022010 1
loadfile firmware.bin 08000000
exit
```

> If a USB J-Link locks up on Linux, see `reset_jlink.sh` at the repository root. For wireless SWD flashing without a J-Link, see [Tools/esp32/README.md](../esp32/README.md).
