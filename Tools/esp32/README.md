# N32G031 Wi-Fi SWD Programmer & Serial Bridge (ESP32-C6 / ESPHome)

A standalone, ESPHome-based wireless SWD debugger, 4 MB external SPI Flash programmer, multi-mode UART bridge, and local web suite built on a **Seeed Studio XIAO ESP32-C6** (or ESP32-C3). It plugs directly into a modified **`XD0011`** board's USB-C port (using `CC1`/`CC2` for SWD and shared Serial) and exposes local web tools (`/`, `/studio`, `/optics`, `/settings`), an OpenOCD `remote_bitbang` server, a high-speed binary RPC port, and Home Assistant controls over Wi-Fi.

---

## Architecture & Network Ports

The firmware (`esphome/components/n32_swd_bridge.h`) runs four FreeRTOS tasks protected by a recursive SWD bus mutex (`swd_mutex`) so Web, OpenOCD, RPC, and Home Assistant polling never collide:

| Service | TCP Port | Task | Purpose |
| :--- | :---: | :--- | :--- |
| **Web UI & REST API** | **`8080`** | `swd_web` | Hosts `/`, `/studio`, `/optics`, `/settings`, binary memory/SPI dumpers, serial console, and JSON APIs |
| **Binary SWD RPC** | **`3336`** | `swd_rpc` | High-speed binary protocol for Python flashing scripts (`Tools/flash_tools/myFlasherC6.py`) |
| **OpenOCD Bitbang** | **`3335`** | `swd_bb` | Standard OpenOCD `remote_bitbang` TCP server for GDB and CLI debugging |
| **WDT Keepalive** | — | `swd_wdt` | Feeds the N32G031 `IWDG` every 1.5 s while the target CPU is held halted |
| **ESPHome Native API** | **`6053`** | ESPHome | Home Assistant entities, `Bridge Mode` selector, `send_serial` action, and RX events |

---

## Hardware Build & Wiring

### Bill of Materials

* **1× Seeed Studio XIAO ESP32-C6** (or other ESP32-C6 / ESP32-C3 board)
* **1× USB-C breakout** (female receptacle or male plug wired to your target board's USB-C port, exposing `CC1`, `CC2`, `GND`, and optional `VBUS`)
* **2× 100 Ω resistors** (series protection on `SWDIO`/`CC1` and `SWCLK`/`CC2`)
* *(Optional, for 1-Wire Serial RX)* **2× 1 kΩ resistors** (pull-ups to `3.3 V` or two spare ESP32-C6 GPIOs)

### Pinout & Wiring Diagram

Default pins passed to `n32_swd::start_bridge(swclk_gpio, swdio_gpio, nrst_gpio)` match the XIAO ESP32-C6 underside JTAG solder pads: `SWCLK = GPIO6` (`MTCK`), `SWDIO = GPIO7` (`MTDO`), and `NRST = GPIO4` (`MTMS`, pass `-1` if not wired).

| XIAO ESP32-C6 Pad | Series Resistor | USB-C Pin | N32G031 Pin | Functions |
| :--- | :---: | :--- | :--- | :--- |
| **`GPIO7`** (`MTDO` / `SWDIO`) | **100 Ω** | **`CC1`** | **`PA13`** | SWD Data (`AF0`) / ESP TX → Vape RX (2-Wire) / 1-Wire CC1 |
| **`GPIO6`** (`MTCK` / `SWCLK`) | **100 Ω** | **`CC2`** | **`PA14`** | SWD Clock (`AF0`) / ESP RX ← Vape TX (2-Wire) / 1-Wire CC2 |
| **`GPIO4`** (`MTMS` / `NRST`, opt.) | — | *(Test pad)* | `NRST` | Optional hardware reset (not routed to USB-C on stock XD0011) |
| **`GND`** | — | **`GND`** | **`GND`** | Common reference ground |
| **`5V` (optional)** | — | **`VBUS`** | Charger IN | Powers/charges the vape battery during unattended remote testing |

> **Pin selection warning:** Avoid ESP32-C6 strapping pins (such as `GPIO15`, which is also the XIAO onboard yellow status LED) for SWD or pulled-up lines.

### Resistor Sizing Notes (SWD vs. 1-Wire Serial)

Stock `XD0011` boards have **5.1 kΩ pulldown resistors** on both `CC1` (`PA13`) and `CC2` (`PA14`):

| Wiring Setup | Slow SWD (~500 kHz) | Fast SWD (~1.7 MHz) | 2-Wire Serial | 1-Wire CC1/CC2 RX |
| :--- | :---: | :---: | :---: | :---: |
| **100 Ω series only** (baseline) | Yes | Yes | Yes | No (`~0.34 V` idle) |
| **1 kΩ series only** | Yes | No (slow RC edge) | Yes | No (`~0.33 V` idle) |
| **100 Ω series + 1 kΩ pull-up to 3.3 V** | Yes | Yes | Yes | **Yes** (`~2.76 V` idle / `~0.30 V` LOW) |

* **Always keep the 100 Ω series resistors** to limit contention current without rounding off `1.7 MHz` SWD edges.
* **For 1-Wire CC1/CC2 Serial:** Add **1 kΩ pull-ups** to the CC lines (either via two spare switchable ESP32-C6 GPIOs, or fixed 1 kΩ pull-ups to 3.3 V while holding the inactive line LOW).

---

## Initial Setup (ESPHome)

### 1. Required File Layout

Place the YAML and custom headers inside your ESPHome config directory:

```text
/config/esphome/
├── n32-swd-bridge.yaml
├── secrets.yaml                 # Copy from secrets.yaml.example (or wire into common/base.yaml)
└── components/
    ├── n32_swd_bridge.h         # SWD bitbang, SRAM SPI loader, UART bridge, TCP/HTTP servers
    ├── raz_studio_html.h        # Embedded HTML/JS for /studio (Image & Animation Studio)
    ├── raz_optics_html.h        # Embedded HTML/JS for /optics (SLM Optics & Hologram Lab)
    └── raz_settings_html.h      # Embedded HTML/JS for /settings (Settings, RTC & Serial Console)
```

### 2. Essential YAML Configuration (`esphome/n32-swd-bridge.yaml`)

Uses the **ESP-IDF** framework on **`seeed_xiao_esp32c6`** with `CONFIG_LWIP_MAX_SOCKETS: "22"` so the web UI, ESPHome API, OpenOCD, and RPC tasks can stay open concurrently:

```yaml
substitutions:
  devicename: "n32_swd_bridge"
  device_friendly_name: "N32G031 SWD Bridge"
  swclk_pin: "6"   # C6 Backside MTCK (GPIO6) -> PA14 (SWCLK)
  swdio_pin: "7"   # C6 Backside MTDO (GPIO7) -> PA13 (SWDIO)
  nrst_pin: "4"    # C6 Backside MTMS (GPIO4) -> NRST (or "-1")

esphome:
  name: $devicename
  friendly_name: $device_friendly_name
  includes:
    - components/raz_settings_html.h
    - components/n32_swd_bridge.h
    - components/raz_studio_html.h
    - components/raz_optics_html.h
  on_boot:
    priority: -100
    then:
      - lambda: |-
          n32_swd::start_bridge(${swclk_pin}, ${swdio_pin}, ${nrst_pin});

packages:
  - !include common/base.yaml   # Or replace with standalone wifi/api/ota using secrets.yaml.example

esp32:
  board: seeed_xiao_esp32c6
  variant: esp32c6
  framework:
    type: esp-idf
    sdkconfig_options:
      CONFIG_LWIP_MAX_SOCKETS: "22"
```

The included [n32-swd-bridge.yaml](esphome/n32-swd-bridge.yaml) also defines:
* **`select` (`Bridge Mode`):** `SWD`, `Normal Serial`, `1-Wire Serial (CC1)`, `1-Wire Serial (CC2)`.
* **`api.actions`:** `send_serial`, `read_memory`, `write_memory`, `write_memory_byte`.
* **`binary_sensor` / `text_sensor`:** `N32G031 SWD Connected`, `Wi-Fi Debugger Active`, `N32G031 DPIDR`, `Last Memory Operation`, and `Last Serial Reply`.
* **`interval`:** 5 s lightweight `swd_connect_and_init_dap()` connectivity/DPIDR probe (skipped in OpenOCD/UART modes) and 50 ms serial RX pump publishing `esphome.raz_serial_rx` events.

### 3. First-Time Flash & OTA Updates

1. Copy [secrets.yaml.example](esphome/secrets.yaml.example) to `secrets.yaml` (or ensure your ESPHome `common/base.yaml` supplies Wi-Fi/API/OTA).
2. Connect the XIAO ESP32-C6 over USB and run:
   ```bash
   esphome run /config/esphome/n32-swd-bridge.yaml
   ```
3. Open `http://<esp-ip>:8080/` and click **Run SWD Diagnostics**. A healthy target returns `CONN=1 DPIDR=0x0BB11477` with valid `FLASH[0]` and `RESET_VEC`.
4. Subsequent updates can be pushed over Wi-Fi OTA with `esphome run`.

---

## Web Interfaces (Port `8080`)

> **Browser Tip:** Always browse directly to **`http://<esp-ip>:8080`** (same-origin HTTP) on desktop or Android Chrome to avoid CORS and Private Network Access (PNA) restrictions.

### 1. Main Flasher & Dumper — `http://<esp-ip>:8080/`

* **Internal 64 KB MCU Flash & 8 KB SRAM:** One-click backups (`/dump_flash.bin`, `/dump_sram.bin`, `/dump_custom.bin?addr=...&len=...`) and unlock → mass erase → flash for `ReFlasher.bin`.
* **External 4 MB SPI Flash (Zero-Mod 156 B SRAM Loader):** Injects a 156-byte Thumb-1 SPI Mode-0 driver into target SRAM (`0x20000000`) to probe JEDEC ID (auto-detecting swapped `PA10`/`PA11`), download `/dump_spiflash.bin`, or stream `.bin` uploads in resilient 16 KB batches (`4 × 4 KB` sectors) with automatic DAP/loader recovery and Screen Wake Lock.
* **SWD Speed & Control:** Toggle **Slow (~500 kHz)** vs. **Fast (~1.7 MHz)**, **Halt CPU (+Feed WDT)**, **Run (Go)**, **Unlock FMC**, **Reset MCU**, **Run SWD Diagnostics**, and quick UART RPC / **`!SWD → Recover SWD`**.

### 2. RAZ Image & Animation Studio — `http://<esp-ip>:8080/studio`

* Inspect stock SPI Flash layouts (`XD0011V5`, `XD0011V9`, `V9 No-Hdr`, `Old No-Hdr`, or custom `manifest.json`) with live visual thumbnails, export slots to PNG, patch individual slots in place via read-modify-write, or assemble custom **`GRAZ` Gallery TOC** playlists (`0x3FE000`) while preserving the `0x3FF000` `SET1` settings sector.

### 3. RAZ SLM Optics & Hologram Lab — `http://<esp-ip>:8080/optics`

* Interactive lab for using a stripped `128×160` XD0011 TFT as a Spatial Light Modulator (SLM):
  * **Laser Hologram (CGH):** Gerchberg-Saxton phase-only (1 polarizer peeled) or amplitude grayscale/binary hologram generator from text, built-in vector shapes, or uploaded images, with selectable laser wavelength (`380–1064 nm`), channel, off-axis placement, phase stroke, and virtual Fresnel lens focus.
  * **Optical Masks & Gratings:** Live dual preview showing both the `128×160` SLM pattern and the simulated far-field laser projection.
  * **Fast Live Flash:** Streams patterns directly to SPI Flash (`~1.5 s`) or adds them to a multi-pattern Gallery playlist.

### 4. RAZ Settings & Serial Console — `http://<esp-ip>:8080/settings`

* **Programmer Bridge Mode:** One-click switching between **SWD**, **Normal Serial**, **1-Wire CC1**, and **1-Wire CC2** (synced with Home Assistant).
* **One-Click Remote Serial Test:** Writes the vape's `SET1` boot flag (`0x3FF000`), reboots the vape, flips the bridge pins, waits **5.5 s** for 2-Wire (matching the 5 s boot guard) or **3.6 s** for 1-Wire (matching the 3 s boot guard), and sends `!PING`.
* **Vape Flash Settings (`0x3FF000`):** Reads and writes all `SET1` fields—brightness, `MAIN`/`GAL`/`SER` sleep timers (including **`∞` Never**), 1-Wire & 2-Wire boot flags, `TV1`/`TV2` PWM duty, `TV1`/`TV2` MIC-Auto masks (byte 15), and MOSFET PWM frequency.
* **Sync Time Now:** Pushes browser local time live over SWD (`"RTCSYNC!"` SRAM mailbox) or `!TIME` in Serial mode.
* **Serial Test Console:** Quick RPC chips (`!PING`, `!STAT`, `!TIME`, `!MAIN`, `!GALLERY`, `!WAKE`, `!CLR`, `!BL 50`, `Hello`, `!SWD`), custom command bar, and 1 s unsolicited RX polling.

---

## OpenOCD & GDB Debugging (Port `3335`)

Use the included [n32g031_wifi.cfg](n32g031_wifi.cfg):

```tcl
adapter driver remote_bitbang
remote_bitbang host n32-swd-bridge.local
remote_bitbang port 3335

transport select swd

set _CHIPNAME n32g031
swd newdap $_CHIPNAME cpu -expected-id 0x0bb11477
dap create $_CHIPNAME.dap -chain-position $_CHIPNAME.cpu
target create $_CHIPNAME.cpu cortex_m -dap $_CHIPNAME.dap

reset_config srst_only srst_nogate

proc n32_unlock_flash {} {
    mww 0x40022004 0x45670123
    mww 0x40022004 0xCDEF89AB
}

init
```

```bash
openocd -f Tools/esp32/n32g031_wifi.cfg
```

While connected, `Wi-Fi Debugger Active` turns **ON** in Home Assistant, local SWD polling pauses, and you can attach `arm-none-eabi-gdb` to `localhost:3333` or `telnet localhost 4444`.

---

## High-Speed Binary RPC (Port `3336` / `myFlasherC6.py`)

TCP port **`3336`** provides a compact binary protocol used by [Tools/flash_tools/myFlasherC6.py](../flash_tools/myFlasherC6.py):

* **Request Header (9 bytes, little-endian):** `[uint8 cmd][uint32 addr][uint32 len]` + optional `len`-byte payload.
* **Response Header (5 bytes, little-endian):** `[uint8 status (0=OK, 1=ERR)][uint32 data_len]` + optional `data_len`-byte payload.

| Cmd | Operation | Payload / Response |
| :---: | :--- | :--- |
| `0x01` | Connect & Init DAP | Returns 4-byte `DPIDR` |
| `0x02` | Halt Core + Stretch IWDG | Status only |
| `0x03` | Run Core (`DHCSR_RUN`) | Status only |
| `0x04` | Reset Target (`AIRCR_SYSRESET`) | Status only |
| `0x05` | Unlock Internal Flash FMC | Status only |
| `0x06` | Mass Erase Internal Flash | Status only |
| `0x10` | Read Memory Block (`len ≤ 4096`) | Returns `len` bytes from `addr` |
| `0x11` | Write Memory Block (`len ≤ 4096`) | Writes `len` bytes to `addr` |
| `0x12` | Program Internal Flash (`len ≤ 4096`) | Programs `len` bytes at `addr` (skips `0xFFFFFFFF` words) |

---

## REST API Quick Reference (CLI / SSH)

```bash
ESP="http://192.168.0.196:8080"

# Status & SWD diagnostics
curl -s "$ESP/api/status"
curl -s "$ESP/api/diag"

# Toggle Slow (500 kHz) / Fast (1.7 MHz) SWD clock
curl -s -X POST "$ESP/api/fast_mode"

# Halt (+auto-feed WDT), Run, or Reset target
curl -s -X POST "$ESP/api/halt"
curl -s -X POST "$ESP/api/go"
curl -s -X POST "$ESP/api/reset"

# Switch bridge mode: swd | normal | cc1 | cc2 | swd_force (900ms CC float-release)
curl -s -X POST "$ESP/api/bridge_mode?mode=normal"

# Send serial command (always single-quote '!' in bash to prevent history expansion)
curl -s -X POST -d '!PING' "$ESP/api/serial_send"
curl -s -X POST -d '!STAT' "$ESP/api/serial_send"

# Sync hardware RTC (auto-uses SWD SRAM mailbox in SWD mode or !TIME in Serial mode)
curl -s -X POST "$ESP/api/rtc_sync?y=26&mo=12&d=24&h=12&mi=30&s=0&wd=4"

# Backups
curl -s -o flash_64k.bin    "$ESP/dump_flash.bin"
curl -s -o sram_8k.bin      "$ESP/dump_sram.bin"
curl -s -o spiflash_4m.bin  "$ESP/dump_spiflash.bin"
```

---

## Troubleshooting & Remote Recovery

* **`CONN=0` / `DPIDR=0x00000000` (Target Offline):**
  1. Target may be in UART or 1-Wire mode (`PA13`/`PA14` remuxed to `AF4`). Run forced release:
     ```bash
     curl -s -X POST "http://<esp-ip>:8080/api/bridge_mode?mode=swd_force"
     ```
  2. To beat rapid 1-Wire re-latch, send `!SWD`, switch to `SWD`, and immediately halt in one line (try `mode=normal` if `mode=cc2` misses):
     ```bash
     ESP="http://<esp-ip>:8080"; curl -s -X POST "$ESP/api/bridge_mode?mode=cc2"; curl -s -X POST -d '!SWD' "$ESP/api/serial_send"; curl -s -X POST "$ESP/api/bridge_mode?mode=swd"; curl -s -X POST "$ESP/api/halt"; curl -s "$ESP/api/diag"
     ```
  3. Physical fallback: hold `PA7` (Button) or `PC15` (`VPSW`) LOW during power-on/reset to pause in `AF0` SWD.
* **`JEDEC=0x000000` when probing/reading SPI Flash:** Verify `GET /api/diag` returns `CONN=1`; toggle back to **Slow (500 kHz)** on long USB-C cables.
* **No reply in `1-Wire Serial (CC1)` / `(CC2)`:** Confirm an external **1 kΩ pull-up** is present on the active CC line.
* **Upload stalls on Android phone:** Open `http://<esp-ip>:8080` directly (not via HTTPS proxy) and keep the tab foregrounded.

---

# N32G031 156-Byte SRAM SPI Mode-0 Loader (`SPI_SRAM_LOADER`)

A zero-modification, hand-assembled **ARMv6-M Thumb-1** applet (`78 × uint16_t` = **156 bytes**) injected directly into the N32G031K8's 8 KB SRAM over SWD. It turns the target MCU into a high-speed SPI Mode-0 coprocessor controlled through a shared SRAM mailbox—allowing full 4 MB external SPI NOR Flash dumps, sector patching, and JEDEC probing without touching internal 64 KB MCU Flash.

## 8 KB SRAM Memory Map (`0x20000000 – 0x20001FFF`)

| Address Range | Size | Purpose |
| :--- | :---: | :--- |
| `0x20000000 – 0x2000009B` | 156 B | `SPI_SRAM_LOADER` Thumb-1 executable code + 12-byte literal pool |
| `0x20000400 – 0x20000427` | 40 B | **Mailbox header & GPIO pin config** (`SRAM_LOADER_MB_ADDR`) |
| `0x20000428 – 0x20000437` | 16 B | **`TX1` command/address buffer** (e.g., `0x03`/`0x02`/`0x20` + 24-bit SPI address) |
| `0x20000440 – 0x2000044F` | 16 B | **Scratch buffer** for `0x9F` (JEDEC) & `0x05` (RDSR) |
| `0x20000800 – 0x200017FF` | 4096 B | **4 KB sector staging buffer** (`SRAM_LOADER_BUF_ADDR`) |
| `0x20001FFC` (growing down) | ~2 KB free | **Main Stack Pointer (`MSP`)** — stub pushes 12 bytes (`{R6, R7, LR}`) |

### Mailbox Struct Layout (`0x20000400`)

| Offset | Field | Written By | Description |
| :---: | :--- | :--- | :--- |
| `+0x00` | `cmd` | Host → `1`, MCU → `0` | Doorbell flag: host writes `1` to start; MCU writes `0` when `CS` returns HIGH |
| `+0x04` | `tx1_len` | Host | Byte count to transmit from `0x20000428` (`TX1`) |
| `+0x08` | `tx2_len` | Host | Byte count to transmit from `data_ptr` |
| `+0x0C` | `rx_len` | Host | Byte count to clock in (sending `0xFF`) and store at `data_ptr` |
| `+0x10` | `data_ptr` | Host | Target SRAM address for `TX2` or `RX` (`0x20000800` or scratch `0x20000440`) |
| `+0x14` | `cs_mask` | Host | Bitmask for `CS` pin (`1 << 8` for `PA8`) |
| `+0x18` | `sck_mask` | Host | Bitmask for `SCK` pin (`1 << 9` for `PA9`) |
| `+0x1C` | `mosi_mask` | Host | Bitmask for `MOSI` pin (`1 << 11` for `PA11`, or `1 << 10` if swapped) |
| `+0x20` | `miso_mask` | Host | Bitmask for `MISO` pin (`1 << 10` for `PA10`, or `1 << 11` if swapped) |
| `+0x24` | `gpio_base` | Host | Peripheral base address of the GPIO port (`0x40010800` for `GPIOA`) |

### Execution Lifecycle

1. **Boot (`spi_loader_boot`):** Halts Cortex-M0, stretches `IWDG` (~35 s), uploads the 156 B stub to `0x20000000`, enables `GPIOA`/`GPIOB` clocks, pulls `PB4` LOW to power the SPI Flash rail, sets `PRIMASK = 1`, `SP = 0x20001FFC`, `PC = 0x20000000`, `xPSR = 0x01000000`, releases the core, and probes `0x9F` JEDEC ID (auto-swapping `PA10`/`PA11` in `pin_cfg` if needed).
2. **Transaction (`spi_loader_xfer`):** Host writes `TX1`/`TX2` + lengths, writes `1` to `0x20000400`, and polls until the MCU clears `cmd` to `0` (while feeding `IWDG` in `wait_loop`).
3. **Exit:** Host triggers `AIRCR.SYSRESETREQ` (`0x05FA0004`), cleanly rebooting the unmodified internal MCU firmware.
