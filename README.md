# RAZ-RE — Nations N32G031K8 Disposable Vape Reverse Engineering & Custom Firmware

Reverse-engineering documentation, custom bare-metal C firmware, wireless SWD/UART programmer, and asset tools for **RAZ / KRAZE** LCD disposable vape PCBs built around the **Nations Tech N32G031K8** ARM Cortex-M0 microcontroller—primarily targeting the **`XD0011` (`128×160` TFT + 4 MB SPI Flash)** hardware platform, while retaining upstream research for legacy **`XD0007`** and related variants.

> Credit to the upstream `RAZ-RE` project and [`ginbot86/ColorLCDVape-RE`](https://github.com/ginbot86/ColorLCDVape-RE) for the initial `XD0007` hardware analysis and flash maps.

---

## Safety Disclaimers

* **Unprotected Li-Ion Cells:** Disposable vapes generally use bare Li-ion cells without protection circuitry. Shorting battery terminals or driving faulty MOSFET outputs can cause fire or injury.
* **Board Revision Incompatibilities:** Pinouts differ across PCB revisions (`XD0007`, `XD0011`, `XD0022`, `BD0027`, etc.). **Flashing firmware built for one revision onto another can permanently damage hardware or fire a coil unintentionally.** Always verify PCB silkscreen and pinout before flashing.
* **Nicotine Residue:** E-liquid contains high-concentration nicotine that absorbs through skin. Wear gloves until the PCB is thoroughly cleaned.

---

## Hardware Platform (N32G031K8 MCU + RAZ Board)

| Subsystem | `XD0011` (Primary Custom FW Target) | `XD0007` (Legacy Upstream) |
| :--- | :--- | :--- |
| **MCU** | Nations Tech **N32G031K8** (48 MHz Cortex-M0, 64 KB Flash, 8 KB SRAM, QFN32) | Same (`N32G031K8Q7-1`) |
| **Display** | **128 × 160** RGB565 IPS TFT (NV3029 / ST7735S-compatible) on `SPI1` (`PB3`/`PB5`, `PA15` CS, `PB6` RST, `PB7` DC) | 0.96" **80 × 160** ST7735 TFT |
| **External Flash** | **4 MB (32 Mbit)** SPI NOR Flash on `SPI2` (`PA8` CS, `PA9` SCK, `PA10` MISO, `PA11` MOSI) | **1 MB (8 Mbit)** `GT25Q80A` SPI NOR Flash |
| **Backlight** | Active-LOW 20 kHz PWM on `PA6` (`TIM3_CH1`) | Active-LOW backlight |
| **Power Outputs** | Dual high-side MOSFETs on `PA5` (`TV1`, `TIM8_CH1`) & `PB8` (`TV2`, `TIM1_CH3`) with 1:1 sense dividers (`PA1`, `PA2`) | Single/coil MOSFET drive |
| **Power / Charger** | 3.0 V LDO, LP4086/LP4068 Li-ion charger (`PB0` `ISET`, `PB1` `CHRG`), switched LCD+Flash rail (`PB4`), battery divider enable (`PA12`) + ADC (`PB2`) | LP4068 (~550 mA), LDO |
| **Airflow Sensor** | Directional differential-pressure switch on `PA3` (`MIC`, active-HIGH, `EXTI3`) | Electret/DP airflow sensor |
| **Host Interface** | USB-C `CC1`/`CC2` wired to **`PA13` (`SWDIO`/`USART1_RX`)** & **`PA14` (`SWCLK`/`USART1_TX`)** with 5.1 kΩ pulldowns | Exposed SWD pads |

For the complete verified `XD0011` pinout, peripheral allocation, and N32G031 register tables, see [Firmware/README.md](Firmware/README.md) and [Firmware/flash_registers.md](Firmware/flash_registers.md).

---

## Custom Firmware (`Firmware/`)

The custom bare-metal C firmware (`Firmware/keil-mdk/`) turns an **`XD0011`** PCB into a standalone battery-powered display, sensor monitor, RTC clock, SPI Flash media gallery, serial terminal/RPC node, and dual-channel MOSFET PWM controller (~36.7 KB Flash / ~5.1 KB SRAM):

* **Live Telemetry & Hardware RTC:** Smoothed ratiometric `VDD`, `VBAT`, `%`, `PA0`, `TV1`/`TV2` sense, and die temperature readings (`18`-sample trimmed mean against internal `1.20 V` `VREFINT`), plus an LSI-clocked hardware RTC that keeps time across `STOP` sleep and syncs live over SWD (`"RTCSYNC!"` SRAM mailbox) or Serial (`!TIME`).
* **Single-Page Persistent Settings (`0x3FF000`):** On-device 13-row menu controlling brightness, `MAIN` / `GALLERY` / `SERIAL` sleep timers (each supporting `10–60 s` or **`∞` Never**), 1-Wire/2-Wire serial boot options, `TV1`/`TV2` **`OFF` / `AUTO` (MIC-triggered) / `ON!`** modes, PWM duty/frequency, `PA4`, and charger pause.
* **SPI Flash Gallery Mode:** Streams custom RGB565 stills and animations from external 4 MB SPI Flash (`GRAZ` TOC at `0x3FE000`, with stock fallback) over 3-channel DMA.
* **2-Wire & 1-Wire Serial Terminal / `!` RPC:** DMA-backed `USART1` on USB-C `CC1`/`CC2` (`PA13`/`PA14`) supporting plain-text TFT terminal output plus `!PING`, `!STAT`, `!TIME`, `!BL`, `!PWM`, `!IMG`, `!TXT`, `!RECT`, `!MAIN`, `!GALLERY`, `!BOOT`, and `!SWD`.
* **SPI-Staged Serial Self-Updater:** Reflash the internal 64 KB MCU Flash over any 3.3 V USB-TTL adapter (`57600 8N1`, 512 B CRC16 frames, full SPI CRC32 + vector verification, and a build-audited 336 B SRAM copier) without needing an SWD probe.
* **Zero-Backfeed `STOP` Sleep & Battery Protection:** Cuts `PB4` (LCD+Flash rail) and `PA12` (battery divider), drives SPI/LCD lines LOW before sleeping, auto-detects attached SWD debuggers, and enforces Tier 1 (`≤ 5%` low-battery saver) and Tier 2 (`< 3.10 V` critical cutoff) protection.

### Quick Build & Flash

```bash
# Build firmware with CMSIS-Toolbox (AC6) + automatically audit SRAM copier
./Firmware/build.sh

# Flash over 3.3 V USB-TTL Serial (enter Serial Flash Mode via Settings 10x click or !BOOT)
python3 Tools/flash_tools/serial_flash.py /dev/ttyACM0 \
  Firmware/keil-mdk/MDK-ARM/out/ReFlasher/RAZ/ReFlasher.bin --baud 57600
```

See [Firmware/README.md](Firmware/README.md) for full controls, RPC syntax, and build details.

---

## ESP32-C6 Wi-Fi SWD Programmer (`Tools/esp32/`)

A companion **ESPHome** firmware for a **Seeed Studio XIAO ESP32-C6** (wired via two `100 Ω` series resistors to USB-C `CC1`/`CC2`) that acts as an all-in-one wireless debugger, SPI Flash programmer, UART bridge, and Home Assistant node:

* **Web Interfaces (Port `8080`):**
  * **`/`** — Internal 64 KB MCU flash/dump, 8 KB SRAM dump, and zero-mod **156-byte SRAM SPI loader** for 4 MB external NOR flash backup/flashing.
  * **`/studio`** — Visual asset browser, PNG exporter, direct-slot RMW patcher, and custom `GRAZ` Gallery playlist builder.
  * **`/optics`** — SLM Optics & Hologram Lab (Gerchberg-Saxton CGH + diffraction gratings with live far-field simulation and ~1.5 s direct flash).
  * **`/settings`** — Bridge mode switcher (`SWD` / `Normal Serial` / `1-Wire CC1` / `1-Wire CC2`), `0x3FF000` `SET1` editor, one-click RTC sync, and local serial console.
* **Debug & Automation Interfaces:** OpenOCD `remote_bitbang` on TCP **`3335`**, high-speed binary SWD RPC on TCP **`3336`** (`myFlasherC6.py`), REST JSON APIs, and Home Assistant `Bridge Mode` / `send_serial` / `esphome.raz_serial_rx` integration.

See [Tools/esp32/README.md](Tools/esp32/README.md) for wiring, ESPHome setup, API reference, and SRAM loader disassembly.

---

## Host Tools & Repository Map

| Directory | Contents | Documentation |
| :--- | :--- | :--- |
| **`Firmware/`** | Custom `XD0011` bare-metal C firmware (`keil-mdk/`), portable `build.sh`, OpenOCD configs, N32G031 vendor SDK & datasheets (`Libraries/`), register map | [Firmware/README.md](Firmware/README.md), [flash_registers.md](Firmware/flash_registers.md) |
| **`Tools/esp32/`** | ESP32-C6 ESPHome Wi-Fi SWD bridge, embedded Web UIs (`/`, `/studio`, `/optics`, `/settings`), OpenOCD Wi-Fi config | [Tools/esp32/README.md](Tools/esp32/README.md) |
| **`Tools/`** | Host-side Python/JS/shell utilities: `flash_tools/` (`serial_flash.py`, `verify_sram_copier.py`, `myFlasherC6.py`), `gemini_image_tool/` (`flash_asset_tool.py`, `make_hologram.py`), `image_tools/`, `image_extraction/`, `FFT/`, `bfv.parser/`, `jlink_cmds/`, `gdb/`, `hex/` | [Tools/README.md](Tools/README.md) |
| **`Variants/`** | Stock MCU/SRAM/SPI Flash dumps, PCB photos, LCD init tables, and RE notes for `XD0011` (10+ flavors), `XD0007`, `XD0022`, `BD0027`, `BD0053`, and `XL947` | [Variants/README.md](Variants/README.md), [Variants/XD0011/README.md](Variants/XD0011/README.md) |
| **`Flash/`** | Legacy `XD0007` 1 MB SPI Flash dumps, extracted BMPs, and original `XD0007` `reflasher.py` utility | [Flash/README.md](Flash/README.md) |
