# Waveshare ESP32-P4-WiFi6-Touch-LCD-7B — Project Reference

## Board Specifications

| Property | Value |
|---|---|
| **SoC** | ESP32-P4 (RISC-V dual-core HP @ 360 MHz + LP @ 40 MHz) |
| **Flash** | 32 MB NOR (QSPI) |
| **PSRAM** | 32 MB (stacked in package) |
| **Display** | 7" IPS, 1024×600, 60 FPS |
| **Display Interface** | MIPI DSI (2 data lanes) |
| **Display Controller** | EK79007 (MIPI DSI bridge) |
| **Touch Controller** | GT911 (5-point capacitive, I2C) |
| **Touch I2C SDA** | GPIO7 |
| **Touch I2C SCL** | GPIO8 |
| **Touch I2C Address** | 0x5D or 0x14 |
| **LCD Reset** | GPIO27 |
| **Backlight PWM** | GPIO26 |
| **Wireless** | ESP32-C6-MINI (WiFi 6 + BT 5 LE) |
| **Audio** | ES8311 codec + NS4150B amp + ES7210 mic array |
| **USB** | USB OTG 2.0 HS |

## Platform / Toolchain

| Property | Value |
|---|---|
| **PlatformIO Platform** | pioarduino fork of platform-espressif32 |
| **Platform Version** | 55.03.37 (tag format: `55.MM.PP` = IDF-major55 / Arduino 3.3.7) |
| **Platform URL** | `https://github.com/pioarduino/platform-espressif32/releases/download/55.03.37/platform-espressif32.zip` |
| **Board ID** | `esp32-p4` |
| **Arduino ESP32 Core** | 3.3.7 |
| **ESP-IDF Version** | v5.5.2.260206 |

> **Why pioarduino?** Official Espressif PlatformIO platform does not support ESP32-P4 as of early 2026. pioarduino is the community-maintained fork that does.

## LVGL

| Property | Value |
|---|---|
| **Latest Stable** | 9.5.0 |
| **PlatformIO lib dep** | `lvgl/lvgl@9.5.0` |
| **Critical Config** | `CONFIG_LV_DRAW_BUF_ALIGN=64` (required for PPA/DMA) |
| **Buffer Size** | 10–25% of screen (1024×600 = 614,400 px → ~60KB–150KB per buffer) |

### LVGL ESP-IDF Components Needed
- `esp_lvgl_port` — integration layer between ESP-IDF and LVGL
- `esp_lcd_touch_gt911` — GT911 touch driver
- `esp_lcd_ek79007` — MIPI DSI panel driver for EK79007

## Upload / Serial Settings

| Property | Value |
|---|---|
| **Serial Port** | COM8 (CH340 USB-UART bridge → UART0) |
| **Recommended Upload Baud** | 921600 |
| **Fallback Upload Baud** | 460800 |
| **Monitor Baud** | 115200 |

> **Note:** The board has NO physical USB JTAG port. The ESP32-P4's built-in USB controller is not wired to any USB connector on this board. `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y` (the ESP-IDF default) routes all application logs to a port that doesn't exist — you will only see 9 lines of ROM bootloader output on COM8 and nothing else. Use `CONFIG_ESP_CONSOLE_UART_DEFAULT=y` to route logs to UART0 (COM8).

## Framework Decision

**Recommended: ESP-IDF** — Waveshare officially recommends ESP-IDF for ESP32-P4. The MIPI DSI display drivers (`esp_lcd_mipi_dsi`) are native ESP-IDF components. Arduino-ESP32 can call these low-level APIs but it is hacky for a template project.

**Arduino** is possible but gives less clean access to MIPI DSI / LVGL pipeline.

## Key Warnings / Gotchas

- PSRAM + PPA can cause frame-rate degradation and buffer underrun messages → tune buffer size carefully
- Draw buffer must be 64-byte aligned for PPA hardware acceleration
- GT911 I2C address detection: probe 0x5D first, fall back to 0x14
- ESP32-P4 MIPI DSI pins are hardware-dedicated (not GPIO-assignable)
- pioarduino is NOT the official Espressif PlatformIO platform — must use the GitHub URL
- **DO NOT call `esp_lcd_panel_disp_on_off()` on MIPI DSI/DPI panels** — the DPI driver only registers `del`, `init`, and `draw_bitmap`; calling `disp_on_off` returns `ESP_ERR_NOT_SUPPORTED`. If wrapped in `ESP_ERROR_CHECK`, this causes `abort()` → reboot loop. Use the backlight PWM to control display power instead.
- **DPI timing for EK79007 1024×600 @ 60 Hz**: clock = 52 MHz, hsync BP/FP = 160/160, vsync BP/FP = 23/12, pulse widths 10/1. Wrong timings (e.g., 48 MHz) won't necessarily abort but may produce no image.
- **`flags.use_dma2d = true`** in `esp_lcd_dpi_panel_config_t` is required on ESP32-P4. Without it the CPU tries to copy into DPI framebuffer memory it cannot access directly, causing bus faults.
- **DSI lane rate for EK79007**: use 900 Mbps (reference value). Higher rates may work but 900 is validated.
- **Pixel format must be RGB565 (16-bit), NOT RGB888**: `pixel_format = LCD_COLOR_PIXEL_FORMAT_RGB565`, `bits_per_pixel = 16`, LVGL `color_format = LV_COLOR_FORMAT_RGB565`. RGB888 lacks a conversion path in esp_lvgl_port's partial-render mode (`avoid_tearing=false`) and produces no video output.  All three settings must be consistent with `CONFIG_LV_COLOR_DEPTH=16` in sdkconfig.
- **PSRAM mode for ESP32-P4 is HEX, not OCT**: `CONFIG_SPIRAM_MODE_HEX=y` in sdkconfig.defaults. Setting `CONFIG_SPIRAM_MODE_OCT=y` (ESP32-S3 setting) is silently ignored and causes the PSRAM to fall back to 20 MHz default instead of 80 MHz.

## Useful Links

- [Waveshare Wiki](https://www.waveshare.com/wiki/ESP32-P4-WIFI6-Touch-LCD-7B)
- [Waveshare GitHub](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-7B)
- [pioarduino/platform-espressif32](https://github.com/pioarduino/platform-espressif32)
- [LVGL Releases](https://github.com/lvgl/lvgl/releases)
- [ESP-IDF MIPI DSI LCD Docs](https://docs.espressif.com/projects/esp-idf/en/stable/esp32p4/api-reference/peripherals/lcd/dsi_lcd.html)
- [LVGL Espressif Tips & Tricks](https://docs.lvgl.io/master/integration/chip_vendors/espressif/tips_and_tricks.html)
- [Waveshare ESP Component](https://components.espressif.com/components/waveshare/esp32_p4_wifi6_touch_lcd_7b)

---

## Troubleshooting Log — Display Never Shows Anything

All attempts below were made with the Waveshare ESP32-P4-WiFi6-Touch-LCD-7B (chip rev v1.3, pre-rev-3.0).

---

### Attempt 1 — Touch init is fatal → reboot loop (identified and fixed)

**Problem:** `display_init()` called `ESP_ERROR_CHECK(touch_init())`. The GT911 touch controller fails to initialize (I2C error: "invalid scl frequency"). `ESP_ERROR_CHECK` on a failing call triggers `abort()` → device reboots in an infinite loop. Nothing ever renders.

**Fix applied:** Made touch init non-fatal in `display_init()`. If `touch_init()` fails, log a warning and continue. In `lvgl_init()`, only register touch with LVGL if `s_touch != NULL`.

**Result:** Device no longer reboots. But screen still shows nothing.

---

### Attempt 2 — Wrong serial port / invisible logs

**Problem:** `platformio.ini` pointed to COM3. Board is on COM8. Upload failed. Also: `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y` was set, routing application logs to the ESP32-P4's built-in USB JTAG controller — which has no physical USB connector on this board. Only 9 lines of ROM bootloader output were visible on COM8; everything after `entry 0x4ff29ed0` was silent.

**Fix applied:** Changed `upload_port`/`monitor_port` to COM8. Changed console to `CONFIG_ESP_CONSOLE_UART_DEFAULT=y` so all logs go to UART0 (COM8).

**Side effect:** Changing the console config while `sdkconfig.esp32-p4` existed caused a partial rebuild that corrupted the linker scripts → persistent `undefined reference to '_bss_start'` linker errors across all subsequent builds, even after reverting the change. Root cause: `sdkconfig.esp32-p4` takes precedence over `sdkconfig.defaults`, so deleting it and rebuilding was needed, but regenerating it exposed the next problem.

---

### Attempt 3 — Wrong ESP32-P4 chip revision → silent boot crash / linker error

**Problem:** The chip is rev v1.3 (pre-rev-3.0, "eco2"). The ESP-IDF Kconfig defaults to `CONFIG_ESP32P4_REV_MIN_301=y` (minimum rev 3.0.1) when `sdkconfig.esp32-p4` is regenerated from scratch. This is a mutually exclusive choice:
- Rev < 3.0 path: defines `sram_low` + `sram_high` regions in `memory.ld`
- Rev ≥ 3.0 path: defines only `sram_seg`

`sections.ld` references `sram_low`/`sram_high` regardless of chip rev, so when the rev ≥ 3.0 path is taken, the linker fails: `memory region 'sram_low' not declared`, `undefined reference to '_bss_start'`. The first two builds worked because the initial `sdkconfig.esp32-p4` was generated correctly by the platform's board defaults; after I deleted it, it regenerated with the wrong default.

**Fix applied:** Added to `sdkconfig.defaults`:
```
CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y
CONFIG_ESP32P4_REV_MIN_0=y
```

**Result:** Build succeeds. Serial log confirms full successful initialization:
```
I (1890) display: Backlight ON (GPIO 26)
I (2079) display: LCD ready  1024x600
W (2089) display: Touch init failed (ESP_ERR_INVALID_ARG) — display will run without touch input
I (2145) display: LVGL port running
I (2150) ui: UI created
I (2202) main: Init complete — tasks running
```
Also noted: `E (2103) lcd_panel: esp_lcd_panel_swap_xy(50): swap_xy is not supported by this panel` — LVGL port calls `swap_xy` during display registration even when `rotation.swap_xy = false`; the EK79007 DPI driver does not implement this op. Non-fatal.

**Screen still shows nothing.**

---

### Current state (unresolved)

All software initialization succeeds per serial logs. Backlight is on (GPIO 26 LEDC PWM). LCD panel reports ready. LVGL task starts and creates the UI. Yet the screen remains blank.

Possible remaining causes to investigate:
- MIPI DSI timing or lane rate wrong for rev v1.3 silicon (EK79007 may need different init for pre-rev-3 chips)
- `use_dma2d = true` may behave differently on rev 1.3 vs rev 3.x
- The `swap_xy` failure in LVGL port registration may leave the flush callback in a broken state
- LVGL buffer not being flushed to the DPI framebuffer (no actual pixels written)
- Waveshare BSP component (`waveshare/esp32_p4_wifi6_touch_lcd_7b` on component registry) uses different init sequence — try using it instead of manual display.c

---
*Last updated: 2026-06-18*
