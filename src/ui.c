#include "ui.h"

#include "esp_lvgl_port.h"
#include "lvgl.h"
#include "esp_log.h"

static const char *TAG = "ui";

/* ── Colours ───────────────────────────────────────────────── */
#define COLOR_ACTIVE    lv_color_hex(0x00C060)  /* green  */
#define COLOR_INACTIVE  lv_color_hex(0xE03030)  /* red    */
#define COLOR_BG        lv_color_hex(0x1A1A2E)  /* dark navy background */
#define COLOR_PANEL     lv_color_hex(0x16213E)  /* panel  */
#define COLOR_TEXT      lv_color_hex(0xE0E0E0)  /* light  */
#define COLOR_ACCENT    lv_color_hex(0x0F3460)  /* button */
#define COLOR_BTN_PR    lv_color_hex(0x533483)  /* pressed */

/* ── Module-level widget handles ───────────────────────────── */
static lv_obj_t *s_indicator  = NULL;   /* colored circle */
static lv_obj_t *s_status_lbl = NULL;   /* "ACTIVE" / "INACTIVE" */
static lv_obj_t *s_counter_lbl = NULL;  /* counter value */
static bool      s_active      = false;

/* ── Forward declarations ───────────────────────────────────── */
static void btn_event_cb(lv_event_t *e);

/* ============================================================= */
/*  Private helpers                                               */
/* ============================================================= */

/** Apply the current s_active state to the indicator + label.
 *  Must be called with the LVGL lock already held. */
static void apply_state(void)
{
    if (s_active) {
        lv_obj_set_style_bg_color(s_indicator, COLOR_ACTIVE, 0);
        lv_label_set_text(s_status_lbl, "ACTIVE");
        lv_obj_set_style_text_color(s_status_lbl, COLOR_ACTIVE, 0);
    } else {
        lv_obj_set_style_bg_color(s_indicator, COLOR_INACTIVE, 0);
        lv_label_set_text(s_status_lbl, "INACTIVE");
        lv_obj_set_style_text_color(s_status_lbl, COLOR_INACTIVE, 0);
    }
}

/* ============================================================= */
/*  Button callback                                               */
/* ============================================================= */

static void btn_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_CLICKED) {
        /* Lock is already held by the LVGL port task when processing events */
        s_active = !s_active;
        apply_state();
        ESP_LOGI(TAG, "Button pressed — state: %s", s_active ? "ACTIVE" : "INACTIVE");
    }
}

/* ============================================================= */
/*  ui_init  — build the widget tree                              */
/* ============================================================= */
void ui_init(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, COLOR_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    /* ── Centre panel ──────────────────────────────────────── */
    lv_obj_t *panel = lv_obj_create(scr);
    lv_obj_set_size(panel, 520, 380);
    lv_obj_center(panel);
    lv_obj_set_style_bg_color(panel, COLOR_PANEL, 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(0x0F3460), 0);
    lv_obj_set_style_border_width(panel, 2, 0);
    lv_obj_set_style_radius(panel, 16, 0);
    lv_obj_set_style_pad_all(panel, 28, 0);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(panel, 24, 0);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);

    /* ── Title ─────────────────────────────────────────────── */
    lv_obj_t *title = lv_label_create(panel);
    lv_label_set_text(title, "ESP32-P4 Template");
    lv_obj_set_style_text_color(title, COLOR_TEXT, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);

    /* ── Indicator row (circle + status text) ──────────────── */
    lv_obj_t *row = lv_obj_create(panel);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 16, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    /* Indicator circle */
    s_indicator = lv_obj_create(row);
    lv_obj_set_size(s_indicator, 32, 32);
    lv_obj_set_style_radius(s_indicator, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_indicator, COLOR_INACTIVE, 0);
    lv_obj_set_style_bg_opa(s_indicator, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_indicator, 0, 0);
    lv_obj_clear_flag(s_indicator, LV_OBJ_FLAG_SCROLLABLE);

    /* Status label */
    s_status_lbl = lv_label_create(row);
    lv_label_set_text(s_status_lbl, "INACTIVE");
    lv_obj_set_style_text_color(s_status_lbl, COLOR_INACTIVE, 0);
    lv_obj_set_style_text_font(s_status_lbl, &lv_font_montserrat_20, 0);

    /* ── Counter row ────────────────────────────────────────── */
    lv_obj_t *ctr_row = lv_obj_create(panel);
    lv_obj_set_size(ctr_row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(ctr_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ctr_row, 0, 0);
    lv_obj_set_style_pad_all(ctr_row, 0, 0);
    lv_obj_set_flex_flow(ctr_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ctr_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(ctr_row, 12, 0);
    lv_obj_clear_flag(ctr_row, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *ctr_title = lv_label_create(ctr_row);
    lv_label_set_text(ctr_title, "Counter:");
    lv_obj_set_style_text_color(ctr_title, COLOR_TEXT, 0);
    lv_obj_set_style_text_font(ctr_title, &lv_font_montserrat_20, 0);

    s_counter_lbl = lv_label_create(ctr_row);
    lv_label_set_text(s_counter_lbl, "0");
    lv_obj_set_style_text_color(s_counter_lbl, lv_color_hex(0x4FC3F7), 0);
    lv_obj_set_style_text_font(s_counter_lbl, &lv_font_montserrat_20, 0);

    /* ── Toggle button ──────────────────────────────────────── */
    lv_obj_t *btn = lv_button_create(panel);
    lv_obj_set_size(btn, 200, 60);
    lv_obj_set_style_bg_color(btn, COLOR_ACCENT, 0);
    lv_obj_set_style_bg_color(btn, COLOR_BTN_PR, LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(btn, 12, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_add_event_cb(btn, btn_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *btn_lbl = lv_label_create(btn);
    lv_label_set_text(btn_lbl, "TOGGLE");
    lv_obj_set_style_text_color(btn_lbl, COLOR_TEXT, 0);
    lv_obj_set_style_text_font(btn_lbl, &lv_font_montserrat_20, 0);
    lv_obj_center(btn_lbl);

    ESP_LOGI(TAG, "UI created");
}

/* ============================================================= */
/*  Thread-safe public API                                        */
/* ============================================================= */

/**
 * ui_toggle_state — call from any task to programmatically toggle
 * (mirrors the button press, demonstrates external-function pattern).
 */
void ui_toggle_state(void)
{
    if (esp_lvgl_port_lock(0)) {
        s_active = !s_active;
        apply_state();
        esp_lvgl_port_unlock();
    }
}

/**
 * ui_set_counter — call from any task to update the counter label.
 * Uses esp_lvgl_port_lock to serialise LVGL access.
 */
void ui_set_counter(int32_t value)
{
    if (esp_lvgl_port_lock(0)) {
        lv_label_set_text_fmt(s_counter_lbl, "%" PRId32, value);
        esp_lvgl_port_unlock();
    }
}
