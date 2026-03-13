#pragma once

#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

/**
 * @brief  Create all LVGL widgets on the default display.
 *
 * Must be called with the LVGL port lock held, OR before the LVGL port
 * task processes any events (i.e. directly after display_init() in
 * app_main before releasing control).
 *
 * Pattern for calling from app_main():
 *   if (esp_lvgl_port_lock(0)) {
 *       ui_init();
 *       esp_lvgl_port_unlock();
 *   }
 */
void ui_init(void);

/**
 * @brief  Toggle the indicator (active / inactive state).
 *
 * Thread-safe — acquires the LVGL lock internally.
 * Intended to be called from a button callback or any task/function.
 */
void ui_toggle_state(void);

/**
 * @brief  Set the counter value shown on screen.
 *
 * Thread-safe — acquires the LVGL lock internally.
 * Call from any FreeRTOS task.
 *
 * @param value  The integer to display.
 */
void ui_set_counter(int32_t value);
