#include "display.h"

#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_ek79007.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_lvgl_port.h"
#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "esp_log.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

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

    /* 3 — DPI video timing (pixel clock to display) */
    esp_lcd_dpi_panel_config_t dpi_cfg = {
        .dpi_clk_src        = MIPI_DSI_DPI_CLK_SRC_DEFAULT,
        .dpi_clock_freq_mhz = 40,
        .virtual_channel    = 0,
        .pixel_format       = LCD_COLOR_PIXEL_FORMAT_RGB565,
        .num_fbs            = 2,        /* double-buffer */
        .video_timing = {
            .h_size              = LCD_H_RES,
            .v_size              = LCD_V_RES,
            /* Blanking from EK79007 datasheet — 1024×600 @ ~60 fps */
            .hsync_back_porch    = 160,
            .hsync_pulse_width   = 20,
            .hsync_front_porch   = 160,
            .vsync_back_porch    = 23,
            .vsync_pulse_width   = 2,
            .vsync_front_porch   = 12,
        },
    };

    /* 4 — EK79007 vendor config (ties DBI + DPI together) */
    ek79007_vendor_config_t vendor_cfg = {
        .mipi_config = {
            .dsi_bus    = dsi_bus,
            .dpi_config = &dpi_cfg,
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

    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(s_panel),          TAG, "panel reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(s_panel),           TAG, "panel init");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(s_panel, true), TAG, "disp on");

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
        .rotation = {
            .swap_xy  = false,
            .mirror_x = false,
            .mirror_y = false,
        },
        .flags = {
            .buff_dma    = false,       /* DMA not applicable for DSI */
            .buff_spiram = true,        /* Allocate buffers in PSRAM  */
            .sw_rotate   = false,
            .full_refresh = false,
            .direct_io   = false,
        },
    };
    s_lvgl_disp = lvgl_port_add_disp(&disp_cfg);
    ESP_RETURN_ON_FALSE(s_lvgl_disp, ESP_FAIL, TAG, "lvgl_port_add_disp");

    /* Register touch */
    const lvgl_port_touch_cfg_t touch_cfg = {
        .disp   = s_lvgl_disp,
        .handle = s_touch,
    };
    ESP_RETURN_ON_FALSE(lvgl_port_add_touch(&touch_cfg),
                        ESP_FAIL, TAG, "lvgl_port_add_touch");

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
    ESP_RETURN_ON_ERROR(touch_init(),     TAG, "touch");
    ESP_RETURN_ON_ERROR(lvgl_init(),      TAG, "lvgl");
    return ESP_OK;
}
