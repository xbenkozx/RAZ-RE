# RAZ-RE Custom Firmware (`XD0011` Board Variant)

Custom bare-metal C firmware for repurposing the **`XD0011` / `XD0011V5`** disposable vape PCB as a compact, battery-powered display, telemetry monitor, RTC clock, media gallery, serial RPC terminal, and dual-MOSFET PWM controller—supporting both a **SPI-staged serial self-updater** (works with any 3.3 V USB-TTL adapter) and a wireless **ESP32-C6 Wi-Fi SWD Programmer & Web Studio**.

---

## Hardware Target (`XD0011` Variant)

| Subsystem | Specification |
| :--- | :--- |
| **MCU** | Nations Tech **N32G031K8** (ARM Cortex-M0 @ 48 MHz PLL from HSI, 64 KB Flash, 8 KB SRAM) |
| **External Flash** | **4 MB (32 Mbit)** SPI NOR Flash on `SPI2` (e.g., JEDEC `0xC46016` / `0x856016` / W25Q / GD25Q / Puya variants) |
| **Display** | **128 × 160** RGB565 IPS TFT (NV3029 / ST7735S-compatible; observed ID `333025-C00000`) on `SPI1` |
| **Backlight** | Active-LOW PWM on `PA6` (`TIM3_CH1`, 20 kHz, PWM Mode 2) |
| **Power Outputs** | Dual high-side MOSFETs on `PA5` (`TV1`) and `PB8` (`TV2`) (~25 mΩ $R_{DS(\text{on})}$) with 1:1 sense dividers (`PA1`, `PA2`) |
| **Power / Charging** | 3.0 V system LDO (`VDD`), LP4086/LP4068 Li-ion charger (`PB0` `ISET`, `PB1` `CHRG`), switched LCD+Flash rail (`PB4`), switched battery-sense divider enable (`PA12` `BATT_DIV_EN`) |
| **Airflow / Pressure** | Directional capacitive differential-pressure switch on `PA3` (`MIC`, active-HIGH, `EXTI3`) |
| **RTC** | Internal hardware RTC clocked from 30 kHz LSI (`99` / `299` prescalers = 1 Hz), stays running through `STOP` mode |
| **Host Interface** | Shared SWD (`AF0`) / `USART1` (`AF4`, 115200 8N1) on `PA13`/`PA14` (USB-C `CC1`/`CC2` with onboard 5.1 kΩ pulldowns) |

---

## Current Feature Status

* **Display, DMA Streaming & Gallery Mode (`nv3029.c`, `dma.c`, `gallery.c`)**
  * Fast polled 8-bit `SPI1` text rendering (`5×8` font) for responsive dashboard, settings, and terminal UI.
  * Non-overlapped **1 KB (`BUFFER_SIZE = 1024`)** chunked DMA streaming (`SPI2` Flash → SRAM → `SPI1` LCD) with `SPI2` RX overrun flushing to eliminate pixel artifacts.
  * SPI Flash **Gallery Mode** reads a custom Table of Contents (`GRAZ` TOC at `0x3FE000`) built by **RAZ Studio** or **SLM Optics Lab**, or falls back to the stock 4 MB backgrounds and 42-frame animations.
* **Single-Page On-Device Settings & Persistence (`settings.c`)**
  * All 13 settings fit on a single `128×160` screen without scrolling and save persistently to the final 4 KB SPI Flash sector (**`0x3FF000`**, 16-byte `SET1` struct).
  * Controls brightness, **`MAIN` / `GAL` / `SER` sleep timers** (each supporting `10–60 s` or **`∞` Never**), 1-Wire/2-Wire serial boot options, and 3-state **`OFF` / `AUTO` / `ON!`** MOSFET output control (`AUTO` persists across sleep/reboots and fires `TV1`/`TV2` instantaneously while `PA3` `MIC` is HIGH).
* **SPI-Staged Serial Self-Updater (`serial_boot.c`, `serial_flash.py`, `verify_sram_copier.py`)**
  * Allows reflashing internal 64 KB MCU Flash over a standard 2-wire 3.3 V USB-TTL adapter—no SWD debugger required.
  * Stages images (15 KB – 64 KB) into SPI Flash (`0x3E0000 – 0x3EFFFF`) using 512 B CRC16 Request/ACK framing (`57600 8N1` default, 60 s auto-reset, `≥ 3.40 V` battery guard), verifies SPI readback **CRC32 + vector table**, then executes a build-audited **336-byte position-independent SRAM copier** (`sram_spi_to_flash_copier`) to flash `0x08000000` and reboot.
  * *SPI Flash layout note:* `0x3E0000–0x3EFFFF` leaves `0x3FE000` (`GRAZ` TOC) and `0x3FF000` (`SET1`) untouched, but overlaps the final 1–3 frames of stock `Boost_Puff_Anim` (up to `0x3FAA68` on `XD0011V5`) and stock `XD0011V9` theme icons (`0x3E4A68–0x3E5C68`).
* **Hardware RTC & Live Time Sync (`main.c`, `serial_rpc.c`)**
  * Displays live `YYYY-MM-DD HH:MM:SS` on the main dashboard and persists across soft resets and `STOP` sleep.
  * Uses `RTC_DelayCmd = DISABLE` (preventing `n32g031_rtc.c` from resetting `TIM6` or clashing with `LPTIM`) and enables shadow bypass after calendar writes so `STOP`-mode wakes never stall reads.
  * Settable via Serial (`!TIME`) or live over SWD via the 16-byte `"RTCSYNC!"` SRAM mailbox (`g_rtc_sync`) without halting or rebooting.
* **Smoothed Ratiometric Telemetry (`adc.c`, `voltage_monitor.c`)**
  * Uses N32G031 StdPeriph `ADC` (`0x40020800`) with hardware self-calibration, 239.5-cycle sampling, 2 channel-switch settling discards, and an **18-sample trimmed mean** (drops min/max, averages 16 samples across >10 cycles of the 20 kHz backlight PWM).
  * Measures `VDD` and `VBAT` ratiometrically against the internal `1.20 V` `VREFINT`, plus `PA0`, `TV1`/`TV2` sense taps, and internal die temperature.
* **Button Engine (`button.c`)**
  * Polled **`TIM6`** (1 ms timebase, no IRQ) + `EXTI7` (`PA7`) for debounced press duration, short/long/very-long holds, and multi-click sequences (1–10 clicks) with zero `LPTIM`/`TIM1`/`TIM8` conflicts.
* **Independent Dual-MOSFET PWM (`mosfet_pwm.c`)**
  * `PA5` (`TIM8_CH1`, `AF3`) and `PB8` (`TIM1_CH3`, `AF5`) run at independent frequencies (`10 Hz–100 kHz`) and glitch-free `0–100%` duty cycles.
* **Multi-Mode Serial Terminal & `!` RPC Engine (`serial_rpc.c`)**
  * Dedicated `DMA_CH1` (circular RX) and `DMA_CH2` (TX) on `USART1` (`PA13`/`PA14`), isolated from LCD/Flash DMA (`DMA_CH3/4/5`).
  * Supports **2-Wire Normal Serial** (`PA13` RX / `PA14` TX) and **1-Wire Auto-Detect** on either USB-C CC line (`PA14` hardware `HDSEL` half-duplex or `PA13` DMA RX + cycle-accurate bit-bang TX).
  * Includes a boot-time SWD guard window (5 s for 2-Wire, 3 s for 1-Wire), `!SWD` release command, `!MAIN`/`!GALLERY`/`!BOOT` mode controls, and 7-second button toggle.
* **Zero-Backfeed Sleep, Battery Protection & Watchdog (`sleep_wake.c`, `iwdg.c`)**
  * Cuts the switched LCD+Flash rail (`PB4` HIGH/Hi-Z) and battery-sense divider (`PA12` LOW) and drives SPI/LCD/analog/spare pins LOW before entering **STOP mode** (or Headless SWD-Ready light sleep when SWD is connected).
  * When `MAIN SLP` or `GAL SLP` is set to **`∞` Never** (`0U`), `SleepWake_CheckTimeout()` stays disabled (dashboard displays cyan `--`), while battery safety overrides remain active:
  * **Tier 1 Low-Battery Saver (`≤ 5%`, exit `> 8%` or charging):** Disables manual & `AUTO` outputs, exits Gallery, dims backlight to `10%`, and overrides sleep timeout to `3 s`.
  * **Tier 2 Critical Cutoff (`< 3.10 V` unplugged):** Disables outputs, flashes `LOW BATT! / PLUG IN USB`, and forces `STOP` mode.
  * `LPTIM` (`EXTI23`) wakes every 10 s to feed the optional 20 s `IWDG` (with `DBG_CTRL.IWDGSTP` freeze during SWD halts; `ENABLE_IWDG` defaults to `0` in `main.c`).

---

## Program Flow

```text
Power-On / Reset
  │
  ▼
setup()
  ├─ Check PC15 (VPSW): if held LOW at boot, pause indefinitely for safe SWD recovery
  ├─ Enable LCD+Flash rail (PB4 LOW) & Batt Divider (PA12 HIGH); hold MOSFETs OFF
  ├─ VoltageMonitor_Init()  ──► ADC clocks, calibration, VREFINT, Temp sensor
  ├─ dma_init() / LCD_flash_dma_init() / sFLASH_Init() / LCD_init()
  ├─ PWM_Init(20 kHz, 50%) & MosfetPWM_Init() (TIM8 PA5 & TIM1 PB8 at 0%)
  ├─ Button_Init() (TIM6 1 ms polled tick) & SleepWake_Init(10 s)
  ├─ Settings_Init()        ──► Load SET1 from SPI Flash 0x3FF000 (brightness, timeouts, serial & TV AUTO flags)
  └─ rtcSetup()             ──► Start 30 kHz LSI RTC (99/299) if cold boot; enable shadow bypass
  │
  ▼
main()
  ├─ Verify SPI2 Flash JEDEC ID (up to 3 retries)
  ├─ Optional IWDG_Init(20000 ms) if ENABLE_IWDG == 1
  └─ Enter mainScreen() (mainran == 1)  [mainran == 3 runs LCD_animation()]
        │
        ▼
  mainScreen() non-blocking loop:
   1. Feed IWDG, run Button_Update(), and service Settings_ServiceMicAuto(low_batt_mode):
        └─ Fires TV1/TV2 immediately while PA3 (MIC) is HIGH if set to AUTO (resets sleep timer)
   2. Service SerialRPC_ServiceOneWire() + BootGuard / Auto2Wire (3 s 1-Wire / 5 s 2-Wire SWD window):
        ├─ Debugger attached / PA7 held / SWD locked ──► Keep PA13/PA14 in AF0 (SWD)
        └─ Serial active ──► Poll SerialRPC_Poll(): plain text -> 21×20 TFT, '!' -> RPC
            └─ If !BOOT pending ──► Launch SerialBoot_Run(baud) (SPI-staged updater, 60 s timeout)
   3. Handle button input:
        ├─ 7 s hold on PA7 ──► Toggle SWD Dashboard <-> USART1 Terminal
        ├─ Main Screen: 5 clicks -> Gallery (saved GAL SLP), 10 clicks -> Settings
        ├─ Gallery: 1x Next, 2x Pause/Resume, 3x Prev, Long -> Exit
        └─ Settings: Long -> Next row, 1x +/Next, 2x -/Prev, 3x/VLong -> Save & Exit, 10x -> Serial Flash Mode
   4. Check SleepWake_CheckTimeout() (disabled when active timeout == 0 / Never, unless Tier 1 low-batt):
        ├─ Shut off manual outputs (keeps TV AUTO armed) & exit Settings
        ├─ Power down LCD, Flash rail (PB4 HIGH), Batt Divider (PA12 LOW), ADC, SPI1/2, PWM
        └─ Enter STOP Mode (or SWD-safe light sleep); on PA3 MIC wake skip 1 s splash & fire AUTO immediately
   5. Update Gallery_Update() / Settings_Update()
   6. Every 150 ms (non-blocking TIM6 check):
        ├─ VoltageMonitor_UpdateReadings() & check g_rtc_sync ("RTCSYNC!") SRAM mailbox
        ├─ Enforce Tier 2 (< 3.10 V cutoff) & Tier 1 (≤ 5% low-battery saver)
        └─ If Dashboard active (SWD mode or !MAIN override): redraw telemetry, live RTC, & sleep countdown
```

---

## Verified Pinout (`XD0011`)

### GPIOA

| Pin | Mode / AF | Signal | Function / Notes |
| :--- | :--- | :--- | :--- |
| `PA0` | Analog (`ADC_CH_0`) | `PA0` | Spare analog input |
| `PA1` | Analog (`ADC_CH_1`) | `TV1_SENSE` | MOSFET 1 output sense (1:1 divider) |
| `PA2` | Analog (`ADC_CH_2`) | `TV2_SENSE` | MOSFET 2 output sense (1:1 divider) |
| `PA3` | Input (Pull-Down, `EXTI3`) | `MIC` | Directional suction/DP switch (active-HIGH, STOP wake & `AUTO` MOSFET trigger) |
| `PA4` | Output PP (LOW) | `GPIO_PA4` | Spare digital output (toggleable in Settings) |
| `PA5` | `AF3` (`TIM8_CH1`) | `TV1` | High-side MOSFET Ch 1 (active-HIGH PWM) |
| `PA6` | `AF2` (`TIM3_CH1`) | `LCD_BL` | LCD Backlight PWM (20 kHz, active-LOW) |
| `PA7` | Input (Pull-Up, `EXTI7`) | `BUTTON` | Tactile button (active-LOW, STOP wake) |
| `PA8` | Output PP (HIGH) | `FLASH_CS` | `SPI2` Flash chip select (active-LOW) |
| `PA9` | `AF0` (`SPI2_SCK`) | `FLASH_SCK` | `SPI2` Flash clock |
| `PA10` | `AF0` (`SPI2_MISO`) | `FLASH_MISO` | `SPI2` Flash MISO |
| `PA11` | `AF0` (`SPI2_MOSI`) | `FLASH_MOSI` | `SPI2` Flash MOSI |
| `PA12` | Output PP (HIGH) | `BATT_DIV_EN` | Active-HIGH enable for Q5 (`PB2` `BATT_V_DIV` resistor divider; driven LOW in STOP) |
| `PA13` | `AF0` → `AF4` | `SWDIO` / `USART1_RX` | SWD Data at boot → UART RX / 1-Wire CC1 (5.1 kΩ pulldown) |
| `PA14` | `AF0` (`EXTI14`) → `AF4` | `SWCLK` / `USART1_TX` | SWD Clock / STOP wake → UART TX / 1-Wire CC2 (5.1 kΩ pulldown) |
| `PA15` | Output PP (HIGH) | `LCD_CS` | `SPI1` LCD chip select (active-LOW) |

### GPIOB & GPIOC

| Pin | Mode / AF | Signal | Function / Notes |
| :--- | :--- | :--- | :--- |
| `PB0` | Output PP (LOW) | `LP4086_ISET` | Charger control (LOW = charge enabled, HIGH = pause for OCV) |
| `PB1` | Input (Pull-Up, `EXTI1`) | `LP4086_CHRG` | Charger status (active-LOW = charging) |
| `PB2` | Analog (`ADC_CH_10`) | `BATT_V_DIV` | Battery voltage monitor (1:1 divider, gated by `PA12`) |
| `PB3` | `AF0` (`SPI1_SCK`) | `LCD_SCK` | `SPI1` LCD clock |
| `PB4` | Output OD (LOW) | `LCD_FLASH_PWR_EN` | Switched LCD + Flash rail (LOW = ON, Hi-Z = OFF) |
| `PB5` | `AF0` (`SPI1_MOSI`) | `LCD_MOSI` | `SPI1` LCD data (half-duplex during boot ID read) |
| `PB6` | Output PP (HIGH) | `LCD_RST` | LCD hardware reset (active-LOW) |
| `PB7` | Output PP (HIGH) | `LCD_DC` | LCD Data/Command select (LOW = cmd, HIGH = data) |
| `PB8` | `AF5` (`TIM1_CH3`) | `TV2` | High-side MOSFET Ch 2 (active-HIGH PWM) |
| `PC14` | Input (Pull-Up) | `FSLP` | Spare pad (driven LOW in STOP to prevent leakage) |
| `PC15` | Input (Pull-Up) | `VPSW` | Boot-pause recovery pad (hold LOW at boot to pause) |

*Internal ADC channels:* `ADC_CH_12` = die temperature sensor (`V25 = 1300 mV`, `3.9 mV/°C`), `ADC_CH_13` = `1.20 V` internal `VREFINT`.

> **Note on `PA3` (`MIC`):** The onboard metal capsule is a directional capacitive differential-pressure switch—not an audio microphone. It ignores ambient noise and positive pressure, tripping HIGH only on ~100–300 Pa of suction (negative pressure) with an internal ~8–10 s safety cutoff. Connect silicone tubing for a pneumatic/hands-free trigger (or desolder the capsule to reclaim a 3-pad `VDD / GND / PA3` header supporting `EXTI3` or `ADC_IN3`).

---

## Hardware Resource Allocation

| Resource | Assignment | Notes |
| :--- | :--- | :--- |
| `DMA_CH1` | `USART1_RX` | Circular RX ring buffer (`VERY_HIGH` priority) |
| `DMA_CH2` | `USART1_TX` | Non-blocking RPC replies (`MEDIUM` priority) |
| `DMA_CH3` | `SPI1_TX` | LCD pixel/command streaming |
| `DMA_CH4` / `CH5` | `SPI2_RX` / `SPI2_TX` | External 4 MB SPI Flash DMA reads |
| `TIM1` | MOSFET Ch 2 (`PB8`) | Independent advanced PWM (`TIM1_CH3`, `AF5`) |
| `TIM3` | LCD Backlight (`PA6`) | 20 kHz PWM Mode 2 (`TIM3_CH1`, `AF2`) |
| `TIM6` | Button Timebase | 1 kHz polled counter (no IRQ; zero `LPTIM` conflict) |
| `TIM8` | MOSFET Ch 1 (`PA5`) | Independent advanced PWM (`TIM8_CH1`, `AF3`) |
| `LPTIM` | STOP Wakeup | LSI-clocked 10 s periodic wake (`EXTI23`) for `IWDG` |
| `RTC` | Calendar Clock | 30 kHz LSI (`99` / `299` = 1 Hz), `RTC_DelayCmd = DISABLE` |

---

## On-Device Controls, Pages & Settings

All on-device navigation uses the single tactile button (`PA7`).

### Page & Mode Controls

| Active Page | Button Action | Behavior |
| :--- | :--- | :--- |
| **Any Page** | **Hold 7 seconds** | Toggle cleanly between **SWD Dashboard** and **USART1 Terminal** (`UART MODE` / `SWD MODE`) |
| **Main Dashboard** | **5 fast clicks** | Enter **Gallery Mode** (switches sleep countdown to saved `GAL SLP`, default 20 s) |
| **Main Dashboard** | **10 fast clicks** | Enter **Settings Page** |
| **Gallery Mode** | **1 short click** | Next image / animation |
| **Gallery Mode** | **2 short clicks** | Pause / resume animation |
| **Gallery Mode** | **3 short clicks** | Previous image / animation |
| **Gallery Mode** | **Long press** | Exit Gallery back to Main Dashboard |
| **Settings Page** | **Long press** | Advance cursor (`>`) to next setting (wraps around) |
| **Settings Page** | **1 short click** | Increment value / Step mode (`OFF` → `AUTO` → `ON!`) / Activate `SAVE&EXIT` |
| **Settings Page** | **2 short clicks** | Decrement value / Step mode backward (or discard & exit on `SAVE&EXIT`) |
| **Settings Page** | **3–9 short clicks** or **Very-long press** | Save settings to SPI Flash (`0x3FF000`) and exit immediately |
| **Settings Page** | **10 fast clicks** | Enter **Serial Flash Mode** (SPI-staged UART firmware updater, `57600 8N1`, 60 s auto-reset) |

### Single-Page Settings Menu (`0x3FF000` `SET1`)

| Row | Label | Options / Default | Persisted? | Notes |
| :--- | :--- | :--- | :--- | :--- |
| 1 | `BRIGHT` | 10% – 100% (10 levels; default `50%`) | Yes | Applies live to `PA6` backlight PWM |
| 2 | `MAIN SLP` | 10 – 60 s or **`∞`** Never (default `10 s`) | Yes | Inactivity timeout on Main Dashboard (Tier 1/2 low-batt still overrides) |
| 3 | `GAL SLP` | 10 – 60 s or **`∞`** Never (default `20 s`) | Yes | Inactivity timeout in Gallery Mode (Tier 1/2 low-batt still overrides) |
| 4 | `1W SERIAL` | `OFF` / `ON` (`SCN` / `A13` / `A14`; default `OFF`) | Yes | Auto-detects 1-Wire host on CC1 or CC2 |
| 5 | `SER SLP` | 10 – 60 s or **`∞`** Never (default `∞`) | Yes | Sleep timeout while Serial/RPC is active |
| 6 | `TV1 (PA5)` | `OFF` / `AUTO` / `ON!` | `AUTO` only | `AUTO` fires at `TV1 PWM` only while `PA3` (`MIC`) is HIGH; `ON!` resets to `OFF` on sleep/boot |
| 7 | `TV1 PWM` | 10% – 100% (default `20%`) | Yes | Duty cycle used for `TV1` `ON!` and `AUTO` modes |
| 8 | `TV2 (PB8)` | `OFF` / `AUTO` / `ON!` | `AUTO` only | `AUTO` fires at `TV2 PWM` only while `PA3` (`MIC`) is HIGH; `ON!` resets to `OFF` on sleep/boot |
| 9 | `TV2 PWM` | 10% – 100% (default `20%`) | Yes | Duty cycle used for `TV2` `ON!` and `AUTO` modes |
| 10 | `PWM FREQ` | 100 Hz, 500 Hz, 1 kHz, 5 kHz, 10 kHz, 20 kHz (default `1 kHz`) | Yes | Shared frequency for `TV1`/`TV2` `ON!` and `AUTO` modes |
| 11 | `PA4 OUT` | `OFF` / `ON` | No (boots OFF) | Manual toggle for spare `PA4` output |
| 12 | `CHRG PAUS` | `OFF` / `ON` | No (boots OFF) | Drives `PB0` (`LP4086_ISET`) HIGH to pause charging |
| 13 | `SAVE&EXIT` | `[1x]` Save & Exit / `[2x]` Discard & Exit | — | Erases & writes 16-byte `SET1` struct at `0x3FF000` |

*Extended `SET1` fields:* Byte offset 14 (`boot_2wire_en`) enables automatic 2-Wire Normal Serial startup after the 5 s SWD boot guard (toggleable via `/settings`); byte offset 15 (`tv_auto_mask`) stores `TV1 AUTO` (bit 0) and `TV2 AUTO` (bit 1).

---

## Serial Terminal & `!` RPC Reference

### Wiring (3.3 V Logic, 115200 8N1)

* **2-Wire Normal Serial (ESP32-C6 or standard 3.3 V USB-TTL adapter, e.g., DFRobot RainbowLink):**
  * Host `TX` → **100 Ω–1 kΩ** series resistor → Board `CC1` (`PA13` / `USART1_RX`)
  * Host `RX` ← Board `CC2` (`PA14` / `USART1_TX`) *(optional 100 Ω–1 kΩ series resistor)*
  * `GND` ↔ `GND` *(no external pull-ups required; keep `1W SERIAL` set to `OFF` on the vape)*
  * *Note:* Use **100 Ω** series resistors if sharing the lines with Fast SWD; **1 kΩ** is ideal for dedicated USB-TTL adapters to limit 3.3 V → 3.0 V ESD backfeed in `STOP` mode.
* **1-Wire Auto-Detect Serial (`CC1` or `CC2`):**
  * Both CC pins have onboard **5.1 kΩ pulldowns**. The vape auto-detects a 1-Wire host when **exclusively one** CC line idles HIGH (`PA13 ^ PA14`) for 150 ms after the 3 s boot guard.
  * For reliable 1-Wire RX, keep 100 Ω series resistors and add a **1 kΩ pull-up to 3.3 V** on the active line (either via a switchable spare GPIO or fixed pull-up with the inactive line driven LOW), giving `~2.76 V` idle HIGH and `~0.30 V` LOW.

### `!` RPC Command Reference

Any line without a leading `!` prints directly to the 21×20 auto-scrolling TFT terminal (automatically exiting Gallery/Dashboard mode). Commands start with `!` and terminate with `\n`:

| Command | Example | Description |
| :--- | :--- | :--- |
| `!PING` | `!PING` | Replies `OK PONG` |
| `!CLR [hex565]` | `!CLR 0000` | Clears screen to RGB565 color and resets terminal cursor |
| `!COLOR fg [bg]` | `!COLOR 07E0 0000` | Sets terminal foreground / background RGB565 colors |
| `!TXT x y sc fg bg text` | `!TXT 0 0 2 FFFF 0000 Hi` | Draws positioned text on LCD |
| `!RECT x y w h hex565` | `!RECT 10 10 40 20 F800` | Draws a filled rectangle |
| `!IMG x y w h hex_addr` | `!IMG 0 0 128 160 000000` | Streams an RGB565 asset from `SPI2` Flash via DMA |
| `!BL duty` | `!BL 75` | Sets backlight PWM brightness (`0–100%`) |
| `!PWM ch freq duty` | `!PWM 1 20000 50` | Sets MOSFET `1` (`PA5`), `2` (`PB8`), or `0` (both); `freq=0` keeps current frequency |
| `!STAT` | `!STAT` | Replies `OK BAT=... PCT=... VDD=... TMP=... MIC=... CHRG=... BTN=...` |
| `!TIME` | `!TIME` | Reads current RTC date/time (`OK TIME YYYY-MM-DD HH:MM:SS`) |
| `!TIME yy mo dd hh mm ss [wd]` | `!TIME 26 12 24 12 30 0 4` | Sets hardware RTC calendar (`yy` accepts `26` or `2026`; `wd` 1–7) and replies with updated time |
| `!MAIN` | `!MAIN` | Exits Gallery/Settings and displays the live Main Telemetry Dashboard while keeping UART active |
| `!GALLERY` | `!GALLERY` | Enters SPI Flash Gallery Mode on the LCD while keeping UART active |
| `!BOOT [baud]` | `!BOOT` or `!BOOT 115200` | Enters SPI-staged Serial Flash Mode (`57600` default, `9600–115200` accepted; replies `OK BOOT <baud>` or `ERR LOWBATT`) |
| `!WAKE` | `!WAKE` | Resets sleep inactivity timer (`OK`) |
| `!SLEEP` | `!SLEEP` | Replies `OK SLEEP` and enters light sleep |
| `!SWD` | `!SWD` | Replies `OK SWD` and releases `PA13`/`PA14` back to `AF0` SWD for reflashing |

> **Hardware safety note:** Add Schottky flyback diodes across inductive loads (motors, pumps, solenoids) driven by `PA5`/`PB8`, and use current limiting when driving high-power LEDs from Li-ion battery voltage.

---

## SPI-Staged Serial Self-Updater (`serial_boot.c`)

Reflash the N32G031K8's internal 64 KB Flash over standard 2-wire UART (`PA13` RX / `PA14` TX) using any 3.3 V USB-TTL converter without needing an SWD probe.

* **How to Enter:** Either **10× fast clicks while on the Settings page** (`57600 8N1`) or send **`!BOOT [baud]`** over Serial RPC. If no valid `HELLO` arrives within **60 seconds**, the board automatically resets back into normal firmware.
* **Staging & Verification:** Uploads into external SPI Flash **`0x3E0000 – 0x3EFFFF`** (leaving `GRAZ` TOC at `0x3FE000` and `SET1` at `0x3FF000` untouched) using 512-byte CRC16 Request/ACK frames with an on-screen LCD progress bar. Before erasing internal Flash, the MCU reads back the entire staged SPI image to verify **CRC32**, **size (`15 KB – 64 KB`)**, and valid **Cortex-M0 Initial SP / Reset Vector**, then copies the 336-byte position-independent `sram_spi_to_flash_copier` into SRAM, programs `0x08000000`, and triggers `SYSRESETREQ`.
* **Safety Guards:** Refuses entry below **`3.40 V`** when unplugged, shuts off all MOSFET/GPIO outputs, feeds `IWDG` continuously, and is statically verified on every build by `Tools/flash_tools/verify_sram_copier.py` to guarantee zero hidden Flash calls or `.rodata` pointers.

### Host Upload Command (`Tools/flash_tools/serial_flash.py`)

```bash
python3 Tools/flash_tools/serial_flash.py /dev/ttyACM0 \
  Firmware/keil-mdk/MDK-ARM/out/ReFlasher/RAZ/ReFlasher.bin --baud 57600
```

*(If `HELLO` times out on a USB-C breakout, flip the USB-C plug or swap `TX`/`RX`.)*

---

## Companion ESP32-C6 Wi-Fi SWD Programmer (`Tools/esp32/`)

The companion ESPHome firmware ([Tools/esp32/README.md](../Tools/esp32/README.md)) turns a **XIAO ESP32-C6** into a wireless SWD debug probe, 4 MB SPI Flash programmer, multi-mode UART bridge, and local web studio on port **`8080`**:

* **`/`** — Internal 64 KB MCU Flash & 8 KB SRAM backups/flashing, 156 B zero-mod SRAM SPI loader, SWD speed toggle & diagnostics.
* **`/studio`** — Visual SPI Flash asset picker, PNG export, direct-slot RMW patching, and `GRAZ` Gallery playlist builder (preserves `0x3FF000` `SET1` settings sector).
* **`/optics`** — SLM Optics & Hologram Lab (Gerchberg-Saxton CGH + optical masks/gratings with far-field simulation and ~1.5 s direct flash).
* **`/settings`** — Bridge mode switcher (`SWD` / `Normal Serial` / `1-Wire CC1` / `1-Wire CC2`), `0x3FF000` `SET1` editor (including `∞` Never sleep & `TV1`/`TV2` MIC-Auto), one-click RTC sync, and local serial console (`!PING`, `!STAT`, `!TIME`, `!MAIN`, `!GALLERY`, `!WAKE`, `!CLR`, `!BL 50`, `!SWD`).
* **Binary RPC (`3336`) & OpenOCD (`3335`):** Supports `Tools/flash_tools/myFlasherC6.py` and `openocd -f Tools/esp32/n32g031_wifi.cfg`.

---

## Building & Flashing

* **Toolchain:** CMSIS-Toolbox (`cbuild` / Arm Keil Studio for VS Code) with Arm Compiler 6 (`armclang`), `NSING::N32G031_DFP@1.0.5`, and MicroLIB ([ReFlasher.cproject.yml](keil-mdk/MDK-ARM/ReFlasher.cproject.yml)).
* **Build Script:** Run `./Firmware/build.sh` from anywhere in the repo (resolves paths via `BASH_SOURCE`, supports overriding `VCPKG_ROOT` via environment variable). Outputs `elf`, `bin`, and `hex` to `Firmware/keil-mdk/MDK-ARM/out/ReFlasher/RAZ/` and automatically audits `sram_spi_to_flash_copier` (`336 B / 512 B max`) via `Tools/flash_tools/verify_sram_copier.py`.
* **Verified Memory Footprint:** **`36.70 KB / 64 KB`** Flash (`37,584 B`: `Code=34938, RO=2574, RW=72`) and **`5.09 KB / 8 KB`** SRAM (`5,216 B`: `RW=72, ZI=5144`).
* **Flashing MCU Firmware (`0x08000000`):**
  * **Over USB-TTL Serial:** Trigger `SERIAL FLASH MODE` (10× clicks on Settings or `!BOOT`) and run `Tools/flash_tools/serial_flash.py`.
  * **Over Wi-Fi SWD:** Upload `ReFlasher.bin` via **`http://<esp-ip>:8080/`**, `Tools/flash_tools/myFlasherC6.py` (port `3336`), or OpenOCD/J-Link (port `3335`).
* **Vendor Documentation:** Full N32G031 datasheets, User Manual, Errata, and SDK examples are in `Firmware/Libraries/N32G031xx_V2.2 (2).0/`; flash controller register details are in [flash_registers.md](flash_registers.md).
