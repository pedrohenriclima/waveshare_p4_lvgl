#include "display.h"

#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_ek79007.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_lvgl_port.h"
#include "esp_lvgl_port_disp.h"
#include "esp_ldo_regulator.h"
#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "esp_log.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* MIPI DSI PHY — must be powered before initialising the DSI bus */
#define MIPI_DSI_PHY_LDO_CHAN       3
#define MIPI_DSI_PHY_LDO_MV        2500

static const char *TAG = "display";

/* ── LEDC (backlight PWM) ───────────────────────────────────── */
#define LEDC_SPEED_MODE     LEDC_LOW_SPEED_MODE
#define LEDC_CHANNEL_BK     LEDC_CHANNEL_0
#define LEDC_TIMER_BK       LEDC_TIMER_0
#define LEDC_DUTY_RES       LEDC_TIMER_10_BIT   /* 0 – 1023 */
#define LEDC_FREQ_HZ        5000

/* LVGL render buffer: 40 rows deep, allocated in PSRAM */
#define LVGL_BUF_ROWS       40
#define LVGL_BUF_SIZE       (LCD_H_RES * LVGL_BUF_ROWS)

/* ── module-level handles ───────────────────────────────────── */
static esp_lcd_panel_handle_t   s_panel    = NULL;
static esp_lcd_touch_handle_t   s_touch    = NULL;
static lv_display_t            *s_lvgl_disp = NULL;

/* ============================================================= */
/*  Backlight                                                     */
/* ============================================================= */
static esp_err_t backlight_init(void)
{
    ledc_timer_config_t timer = {
        .speed_mode      = LEDC_SPEED_MODE,
        .duty_resolution = LEDC_DUTY_RES,
        .timer_num       = LEDC_TIMER_BK,
        .freq_hz         = LEDC_FREQ_HZ,
        .clk_cfg         = LEDC_AUTO_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "LEDC timer");

    ledc_channel_config_t ch = {
        .gpio_num   = LCD_BK_LIGHT_GPIO,
        .speed_mode = LEDC_SPEED_MODE,
        .channel    = LEDC_CHANNEL_BK,
        .timer_sel  = LEDC_TIMER_BK,
        .duty       = 0,
        .hpoint     = 0,
    };
    ESP_RETURN_ON_ERROR(ledc_channel_config(&ch), TAG, "LEDC channel");

    /* Full brightness immediately */
    ledc_set_duty(LEDC_SPEED_MODE, LEDC_CHANNEL_BK, (1 << LEDC_DUTY_RES) - 1);
    ledc_update_duty(LEDC_SPEED_MODE, LEDC_CHANNEL_BK);

    ESP_LOGI(TAG, "Backlight ON (GPIO %d)", LCD_BK_LIGHT_GPIO);
    return ESP_OK;
}

/* ============================================================= */
/*  MIPI DSI LCD (EK79007)                                        */
/* ============================================================= */
static esp_err_t lcd_init(void)
{
    /* 0 — Power up the MIPI DSI PHY via internal LDO */
    esp_ldo_channel_handle_t ldo_mipi_phy = NULL;
    esp_ldo_channel_config_t ldo_cfg = {
        .chan_id    = MIPI_DSI_PHY_LDO_CHAN,
        .voltage_mv = MIPI_DSI_PHY_LDO_MV,
    };
    ESP_RETURN_ON_ERROR(esp_ldo_acquire_channel(&ldo_cfg, &ldo_mipi_phy),
                        TAG, "MIPI DSI PHY LDO");
    ESP_LOGI(TAG, "MIPI DSI PHY LDO on (chan %d, %d mV)",
             MIPI_DSI_PHY_LDO_CHAN, MIPI_DSI_PHY_LDO_MV);

    /* 1 — DSI bus */
    esp_lcd_dsi_bus_handle_t dsi_bus;
    esp_lcd_dsi_bus_config_t bus_cfg = {
        .bus_id            = 0,
        .num_data_lanes    = MIPI_DSI_LANE_NUM,
        .phy_clk_src       = MIPI_DSI_PHY_CLK_SRC_DEFAULT,
        .lane_bit_rate_mbps = MIPI_DSI_LANE_MBPS,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_dsi_bus(&bus_cfg, &dsi_bus), TAG, "DSI bus");

    /* 2 — DBI panel IO (command channel over DSI) */
    esp_lcd_panel_io_handle_t dbi_io;
    esp_lcd_dbi_io_config_t dbi_cfg = {
        .virtual_channel = 0,
        .lcd_cmd_bits    = 8,
        .lcd_param_bits  = 8,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_dbi(dsi_bus, &dbi_cfg, &dbi_io),
                        TAG, "DBI IO");

    /* 3 — DPI video timing (pixel clock to display)
     * Timing values from EK79007 reference macro (EK79007_1024_600_PANEL_60HZ_CONFIG).
     * 52 MHz pixel clock with these porches yields ~60 Hz on 1024x600.
     * use_dma2d: required on ESP32-P4 for the DMA2D engine to copy LVGL
     *            draw buffers into the DPI framebuffer; without it the CPU
     *            tries to memcpy into framebuffer memory it cannot directly
     *            access, causing a bus fault.
     * pixel_format RGB565: matches LV_COLOR_DEPTH=16 exactly, no conversion
     *            layer needed between the LVGL draw buffer and the DPI
     *            framebuffer.  RGB888 requires a separate conversion step
     *            that is not wired up in esp_lvgl_port's partial-render path
     *            and results in no video output. */
    esp_lcd_dpi_panel_config_t dpi_cfg = {
        .dpi_clk_src        = MIPI_DSI_DPI_CLK_SRC_DEFAULT,
        .dpi_clock_freq_mhz = 52,
        .virtual_channel    = 0,
        .pixel_format       = LCD_COLOR_PIXEL_FORMAT_RGB565,
        .num_fbs            = 1,
        .video_timing = {
            .h_size              = LCD_H_RES,
            .v_size              = LCD_V_RES,
            .hsync_back_porch    = 160,
            .hsync_pulse_width   = 10,
            .hsync_front_porch   = 160,
            .vsync_back_porch    = 23,
            .vsync_pulse_width   = 1,
            .vsync_front_porch   = 12,
        },
        .flags = { .use_dma2d = true },
    };

    /* 4 — EK79007 vendor config (ties DBI + DPI together) */
    ek79007_vendor_config_t vendor_cfg = {
        .mipi_config = {
            .dsi_bus    = dsi_bus,
            .dpi_config = &dpi_cfg,
            .lane_num   = MIPI_DSI_LANE_NUM,
        },
    };

    esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num  = LCD_RST_GPIO,
        .rgb_ele_order   = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel  = 16,          /* RGB565 */
        .vendor_config   = &vendor_cfg,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_ek79007(dbi_io, &panel_cfg, &s_panel),
                        TAG, "EK79007 panel");

    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(s_panel), TAG, "panel reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(s_panel),  TAG, "panel init");
    /* NOTE: esp_lcd_panel_disp_on_off() is NOT supported by the MIPI DPI
     * panel driver (only del/init/draw_bitmap are registered).  Calling it
     * returns ESP_ERR_NOT_SUPPORTED which would abort the firmware.
     * Display power is controlled by the backlight PWM instead. */

    ESP_LOGI(TAG, "LCD ready  %dx%d", LCD_H_RES, LCD_V_RES);
    return ESP_OK;
}

/* ============================================================= */
/*  Touch (GT911 over I2C)                                        */
/* ============================================================= */
static esp_err_t touch_init(void)
{
    /* I2C master bus */
    i2c_master_bus_handle_t i2c_bus;
    i2c_master_bus_config_t i2c_cfg = {
        .i2c_port            = TOUCH_I2C_PORT,
        .sda_io_num          = TOUCH_SDA_GPIO,
        .scl_io_num          = TOUCH_SCL_GPIO,
        .clk_source          = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt   = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&i2c_cfg, &i2c_bus), TAG, "I2C bus");

    /* Panel IO for touch */
    esp_lcd_panel_io_handle_t tp_io;
    esp_lcd_panel_io_i2c_config_t tp_io_cfg = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(i2c_bus, &tp_io_cfg, &tp_io),
                        TAG, "touch IO");

    /* GT911 config */
    esp_lcd_touch_config_t tp_cfg = {
        .x_max        = LCD_H_RES,
        .y_max        = LCD_V_RES,
        .rst_gpio_num = TOUCH_RST_GPIO,  /* -1 = not wired */
        .int_gpio_num = TOUCH_INT_GPIO,  /* -1 = polling   */
        .levels = {
            .reset     = 0,
            .interrupt = 0,
        },
        .flags = {
            .swap_xy  = 0,
            .mirror_x = 0,
            .mirror_y = 0,
        },
    };
    ESP_RETURN_ON_ERROR(esp_lcd_touch_new_i2c_gt911(tp_io, &tp_cfg, &s_touch),
                        TAG, "GT911");

    ESP_LOGI(TAG, "Touch ready (GT911 I2C %d, SDA=%d SCL=%d)",
             TOUCH_I2C_PORT, TOUCH_SDA_GPIO, TOUCH_SCL_GPIO);
    return ESP_OK;
}

/* ============================================================= */
/*  LVGL port                                                     */
/* ============================================================= */
static esp_err_t lvgl_init(void)
{
    /* Init the LVGL port task (handles lv_timer_handler internally) */
    const lvgl_port_cfg_t lvgl_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    ESP_RETURN_ON_ERROR(lvgl_port_init(&lvgl_cfg), TAG, "lvgl_port_init");

    /* Register display */
    const lvgl_port_display_cfg_t disp_cfg = {
        .panel_handle = s_panel,
        .buffer_size  = LVGL_BUF_SIZE,
        .double_buffer = true,
        .hres  = LCD_H_RES,
        .vres  = LCD_V_RES,
        .monochrome  = false,
        .color_format = LV_COLOR_FORMAT_RGB565,   /* must match pixel_format above */
        .rotation = {
            .swap_xy  = false,
            .mirror_x = false,
            .mirror_y = false,
        },
        .flags = {
            .buff_dma    = false,
            .buff_spiram = true,        /* Allocate buffers in PSRAM  */
            .sw_rotate   = false,
            .full_refresh = false,
            .direct_mode = false,
        },
    };
    const lvgl_port_display_dsi_cfg_t dsi_cfg = {
        .flags = { .avoid_tearing = false },
    };
    s_lvgl_disp = lvgl_port_add_disp_dsi(&disp_cfg, &dsi_cfg);
    ESP_RETURN_ON_FALSE(s_lvgl_disp, ESP_FAIL, TAG, "lvgl_port_add_disp_dsi");

    /* Register touch — optional; display works without it */
    if (s_touch != NULL) {
        const lvgl_port_touch_cfg_t touch_cfg = {
            .disp   = s_lvgl_disp,
            .handle = s_touch,
        };
        if (!lvgl_port_add_touch(&touch_cfg)) {
            ESP_LOGW(TAG, "lvgl_port_add_touch failed — touch unavailable");
        }
    }

    ESP_LOGI(TAG, "LVGL port running");
    return ESP_OK;
}

/* ============================================================= */
/*  Public entry point                                            */
/* ============================================================= */
esp_err_t display_init(void)
{
    ESP_RETURN_ON_ERROR(backlight_init(), TAG, "backlight");
    ESP_RETURN_ON_ERROR(lcd_init(),       TAG, "lcd");

    /* Touch is optional — a failure here must not abort the display init.
     * The GT911 may be absent, unresponsive, or need a RST GPIO that is
     * board-specific; the display pipeline works without touch. */
    esp_err_t touch_ret = touch_init();
    if (touch_ret != ESP_OK) {
        ESP_LOGW(TAG, "Touch init failed (%s) — display will run without touch input",
                 esp_err_to_name(touch_ret));
    }

    ESP_RETURN_ON_ERROR(lvgl_init(),      TAG, "lvgl");
    return ESP_OK;
}
