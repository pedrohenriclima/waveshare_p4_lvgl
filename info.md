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
- `esp_lcd_ek79007` or `esp_lcd_jd9365` — MIPI DSI panel driver for EK79007

## Upload / Serial Settings

| Property | Value |
|---|---|
| **Serial Port** | COM3 |
| **Recommended Upload Baud** | 921600 |
| **Fallback Upload Baud** | 460800 |
| **Monitor Baud** | 115200 |

## Framework Decision

**Recommended: ESP-IDF** — Waveshare officially recommends ESP-IDF for ESP32-P4. The MIPI DSI display drivers (`esp_lcd_mipi_dsi`) are native ESP-IDF components. Arduino-ESP32 can call these low-level APIs but it is hacky for a template project.

**Arduino** is possible but gives less clean access to MIPI DSI / LVGL pipeline.

## Key Warnings / Gotchas

- PSRAM + PPA can cause frame-rate degradation and buffer underrun messages → tune buffer size carefully
- Draw buffer must be 64-byte aligned for PPA hardware acceleration
- GT911 I2C address detection: probe 0x5D first, fall back to 0x14
- ESP32-P4 MIPI DSI pins are hardware-dedicated (not GPIO-assignable)
- pioarduino is NOT the official Espressif PlatformIO platform — must use the GitHub URL

## Useful Links

- [Waveshare Wiki](https://www.waveshare.com/wiki/ESP32-P4-WIFI6-Touch-LCD-7B)
- [Waveshare GitHub](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-7B)
- [pioarduino/platform-espressif32](https://github.com/pioarduino/platform-espressif32)
- [LVGL Releases](https://github.com/lvgl/lvgl/releases)
- [ESP-IDF MIPI DSI LCD Docs](https://docs.espressif.com/projects/esp-idf/en/stable/esp32p4/api-reference/peripherals/lcd/dsi_lcd.html)
- [LVGL Espressif Tips & Tricks](https://docs.lvgl.io/master/integration/chip_vendors/espressif/tips_and_tricks.html)
- [Waveshare ESP Component](https://components.espressif.com/components/waveshare/esp32_p4_wifi6_touch_lcd_7b)

## Building / Environment Notes

### Network drive + MSYS2 conflict
This project lives on a network share mounted as `Z:\`. Claude Code's terminal runs under **MSYS2/MinGW64**, which converts `Z:\` → `/ds918/HotBackup/` (the actual NAS UNC path). ESP-IDF's cmake sees those POSIX paths and passes them to `cc1.exe` (a native Windows binary), which cannot find the files.

**Root cause:** `PATH` inherits `/mingw64/bin` from MSYS2, which puts the MSYS cmake ahead of the PlatformIO cmake. The MSYS cmake translates `Z:\` to POSIX UNC paths in generated build files.

### Fix: build from VS Code (recommended)
VS Code's PlatformIO extension runs in a clean Windows environment — no MSYS2 PATH contamination. Just open the folder in VS Code and click **Build** (✓ in the PlatformIO toolbar). No extra setup needed.

### Alternative: use a plain Windows terminal
Open **Command Prompt** or **PowerShell** from the Start menu (not from Git Bash), then:
```
cd Z:\Kyocera\Pedro_Lima_Data\Cpp_Projects\alexaList
pio run
```
This works because there is no MSYSTEM variable and no MSYS2 PATH entries.

### idf_tools.py patch (already applied)
The two copies of `idf_tools.py` in PlatformIO's packages were patched to remove the MSYS detection block (which would prevent tool installation if MSYS is detected). Both patches are safe and do not change build behaviour — they only remove a guard that refused to run in MSYS environments.
- `~/.platformio/packages/framework-espidf/tools/idf_tools.py` line ~3599
- `~/.platformio/packages/tool-esp_install/tools/idf_tools.py` line ~3975

---
*Last updated: 2026-03-13*
