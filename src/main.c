/*
 * main.c — ESP32-P4-WiFi6-Touch-LCD-7B template
 *
 * Demonstrates:
 *   • MIPI DSI display + GT911 touch init via esp_lvgl_port
 *   • LVGL widget creation (button, indicator, status text, counter)
 *   • Thread-safe UI updates from a separate FreeRTOS task
 *
 * Pattern for any project built on this template:
 *   1. Add hardware init in app_main() before ui_init()
 *   2. Create FreeRTOS tasks for your application logic
 *   3. Call ui_set_counter() / ui_toggle_state() (or add your own
 *      thread-safe wrappers in ui.c) from those tasks
 */

#include "display.h"
#include "ui.h"

#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "main";

/* ============================================================= */
/*  Counter task — runs independently, updates UI every second    */
/*                                                               */
/*  This is the reference pattern for interacting with the UI    */
/*  from any FreeRTOS task: call the thread-safe wrappers in     */
/*  ui.h and let them acquire/release the LVGL lock.             */
/* ============================================================= */
static void counter_task(void *pvParameters)
{
    int32_t count = 0;
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        count++;
        ui_set_counter(count);          /* thread-safe — see ui.c */
        ESP_LOGD(TAG, "counter → %" PRId32, count);
    }
}

/* ============================================================= */
/*  app_main                                                      */
/* ============================================================= */
void app_main(void)
{
    ESP_LOGI(TAG, "=== ESP32-P4 Template Boot ===");

    /* ── 1. Display + Touch + LVGL ─────────────────────────── */
    ESP_ERROR_CHECK(display_init());

    /* ── 2. Build UI (must hold LVGL lock) ─────────────────── */
    if (esp_lvgl_port_lock(0)) {
        ui_init();
        esp_lvgl_port_unlock();
    } else {
        ESP_LOGE(TAG, "Could not acquire LVGL lock for ui_init");
    }

    /* ── 3. Application tasks ──────────────────────────────── */
    /*
     * The counter_task demonstrates calling ui_set_counter() from
     * a background task. For your own project, replace or supplement
     * this with your application logic tasks.
     */
    xTaskCreate(
        counter_task,
        "counter",
        4096,       /* stack bytes */
        NULL,
        5,          /* priority (keep below LVGL port task priority) */
        NULL
    );

    ESP_LOGI(TAG, "Init complete — tasks running");
    /* app_main returns here; FreeRTOS scheduler keeps everything running */
}
