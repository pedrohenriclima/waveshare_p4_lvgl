#pragma once

#include "esp_err.h"
#include "lvgl.h"

/* ── Resolution ──────────────────────────────────────────────── */
#define LCD_H_RES   1024
#define LCD_V_RES    600

/* ── GPIO assignments ───────────────────────────────────────────
 * Confirmed from Waveshare schematic / BSP component:
 *   LCD_RST      GPIO27
 *   LCD_BK_LIGHT GPIO26  (PWM backlight, active-high)
 *   TOUCH_SDA    GPIO7
 *   TOUCH_SCL    GPIO8
 *
 * RST / INT for GT911:
 *   Set to -1 (GPIO_NUM_NC) → polling mode, address auto-detected as 0x5D.
 *   If your board wires them, update TOUCH_RST_GPIO / TOUCH_INT_GPIO below.
 * ─────────────────────────────────────────────────────────────── */
#define LCD_RST_GPIO        27
#define LCD_BK_LIGHT_GPIO   26

#define TOUCH_I2C_PORT      0       /* I2C_NUM_0 */
#define TOUCH_SDA_GPIO      7
#define TOUCH_SCL_GPIO      8
#define TOUCH_RST_GPIO     -1       /* GPIO_NUM_NC — update if wired */
#define TOUCH_INT_GPIO     -1       /* GPIO_NUM_NC — polling mode   */

/* ── MIPI DSI ───────────────────────────────────────────────────
 * 2 lanes @ 1000 Mbps each → total bandwidth 2 Gbps.
 * Pixel clock 40 MHz gives 1024×600 @ ~60 fps with typical blanking.
 * ─────────────────────────────────────────────────────────────── */
#define MIPI_DSI_LANE_NUM        2
#define MIPI_DSI_LANE_MBPS    1000

/**
 * @brief  Initialise display, touch, and LVGL.
 *
 * Call once from app_main() before creating any LVGL widgets.
 * After this returns ESP_OK, the LVGL port task is running and the
 * display backlight is at full brightness.
 *
 * @return ESP_OK on success, or an ESP error code.
 */
esp_err_t display_init(void);
