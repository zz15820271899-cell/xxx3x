#include <stdio.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_io_spi.h"            /* esp_lcd_new_panel_io_spi 在这里（v6.0） */
#include "esp_lcd_panel_vendor.h"      /* esp_lcd_panel_dev_config_t / LCD_RGB_ELEMENT_ORDER_RGB */
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_ili9341.h"           /* esp_lcd_new_panel_ili9341 + 初始化命令结构体 */
#include "esp_heap_caps.h"             /* heap_caps_malloc / MALLOC_CAP_DMA */
#include "esp_err.h"
#include "esp_log.h"
#include "lcd.h"

static const char *TAG = "lcd";

/* 备注：静态句柄，供 lcd_panel_get() 暴露给上层（如 LVGL flush_cb）*/
static esp_lcd_panel_handle_t    s_panel_handle = NULL;
static esp_lcd_panel_io_handle_t s_io_handle    = NULL;

/* ============================================================
 * ILI9341 初始化命令序列（从参考项目 lcd_touch-master 移植）
 * ============================================================
 * 备注: 这组命令针对 p169h002 屏幕模组调校，包含:
 *   - 0x11 SLPOUT: 退出睡眠，等待 120ms
 *   - 0xB2~0xD6: Porch/Gate/Power/Gamma 等 panel 厂商参数
 *   - 0x21 INVON: 开启显示反相（p169h002 需要，否则黑白颠倒）
 *   - 0x29 DISPON: 开启显示
 *   - 0x2A/0x2B: 初始化时设置一次列/行地址窗口（draw_bitmap 时驱动会重发）
 *   - 0x2C RAMWR: 准备写入显存
 *
 * 关键: 0x21 命令是颜色正确的关键！
 *   不发 0x21 → 黑白颠倒、颜色错乱（之前用 ST7789 驱动就是这个症状）
 * ============================================================ */
static const ili9341_lcd_init_cmd_t lcd_init_cmds[] = {
    /* {cmd, { data }, data_size, delay_ms} */
    {0x11, (uint8_t []){0x00}, 1, 120},                                       /* SLPOUT: 退出睡眠 */
    {0xB2, (uint8_t []){0x0B, 0x0B, 0x00, 0x33, 0x33}, 5, 0},               /* Porch Setting */
    {0xB7, (uint8_t []){0x11}, 1, 0},                                         /* Gate Control */
    {0xBB, (uint8_t []){0x2F}, 1, 0},                                         /* VCOM Setting */
    {0xC0, (uint8_t []){0x2C}, 1, 0},                                         /* Power Control 1 */
    {0xC2, (uint8_t []){0x01}, 1, 0},                                         /* VDV/VRH Command Control Enable */
    {0xC3, (uint8_t []){0x0D}, 1, 0},                                         /* VRH Set */
    {0xC4, (uint8_t []){0x20}, 1, 0},                                         /* VDV Set */
    {0xC6, (uint8_t []){0x13}, 1, 0},                                         /* Frame Rate Control */
    {0xD0, (uint8_t []){0xA4, 0xA1}, 2, 0},                                  /* Power Control 2 */
    {0xD6, (uint8_t []){0xA1}, 1, 0},                                         /* ? */
    {0xE0, (uint8_t []){0xF0, 0x04, 0x07, 0x09, 0x07, 0x13, 0x25, 0x33,
                        0x3C, 0x34, 0x10, 0x10, 0x29, 0x32}, 14, 0},        /* Positive Gamma Correction */
    {0xE1, (uint8_t []){0xF0, 0x05, 0x08, 0x0A, 0x09, 0x05, 0x25, 0x32,
                        0x3B, 0x3B, 0x17, 0x18, 0x2E, 0x37}, 14, 0},        /* Negative Gamma Correction */
    {0xE4, (uint8_t []){0x25, 0x00, 0x00}, 3, 0},                           /* ? */
    {0x21, (uint8_t []){0x00}, 1, 0},                                         /* INVON: 开启显示反相（关键！）*/
    {0x29, (uint8_t []){0x00}, 1, 0},                                         /* DISPON: 开启显示 */
    {0x2A, (uint8_t []){0x00, 0x00, 0x00, 0xEF}, 4, 0},                     /* CASET: 列地址 0~239 */
    {0x2B, (uint8_t []){0x00, 0x14, 0x01, 0x2B}, 4, 0},                     /* RASET: 行地址 20~299（280 行偏移 20）*/
    {0x2C, (uint8_t []){0x00}, 1, 0},                                         /* RAMWR: 写显存 */
};


/* ============================================================
 * lcd_init() —— 阶段 A 主入口
 * 步骤：SPI 总线 → Panel IO → ILI9341 配置 → 创建 panel → reset/init/on → gap/方向
 * ============================================================
 * 备注: 屏幕实际驱动 IC 为 ILI9341（非 ST7789V）
 *       之前用 ST7789 驱动导致 0xB0 (RAMCTRL) 命令被 ILI9341 误解，
 *       颜色错乱 + 黑白颠倒（缺 0x21 反相命令）
 * ============================================================ */
esp_err_t lcd_init(esp_lcd_panel_io_color_trans_done_cb_t on_color_trans_done, void *user_ctx)
{
    /* 步骤 1：配置并初始化 SPI 总线 */
    spi_bus_config_t buscfg = {
        .mosi_io_num     = EXAMPLE_PIN_NUM_LCD_DATA0,           /* GPIO12 */
        .sclk_io_num     = EXAMPLE_PIN_NUM_LCD_PCLK,            /* GPIO11 */
        .miso_io_num     = -1,                                  /* 只写屏，不需要 MISO */
        .max_transfer_sz = EXAMPLE_LCD_H_RES * EXAMPLE_LCD_V_RES * 2,  /* 240*280*2 */
    };
    ESP_ERROR_CHECK(spi_bus_initialize(EXAMPLE_LCD_HOST, &buscfg, SPI_DMA_CH_AUTO));

    /* 步骤 2：创建 Panel IO（SPI 命令/数据复用）
     * 备注: on_color_trans_done 是 SPI DMA 传输完成回调，在 SPI 中断上下文调用
     *       用于异步 flush：传输完成时通知 LVGL 可以渲染下一帧 */
    esp_lcd_panel_io_spi_config_t io_config = {
        .dc_gpio_num           = EXAMPLE_PIN_NUM_LCD_DC,        /* GPIO9 */
        .cs_gpio_num           = EXAMPLE_PIN_NUM_LCD_CS,        /* GPIO10 */
        .pclk_hz               = 40 * 1000 * 1000,              /* 40MHz */
        .spi_mode              = 0,                             /* ILI9341 模式 0 */
        .trans_queue_depth     = 10,
        .lcd_cmd_bits          = 8,
        .lcd_param_bits        = 8,
        .on_color_trans_done   = on_color_trans_done,           /* DMA 传输完成回调 */
        .user_ctx              = user_ctx,                      /* 回调上下文（lv_disp_drv_t*）*/
        .flags                 = { .sio_mode = false },         /* 标准 SPI */
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(EXAMPLE_LCD_HOST, &io_config, &s_io_handle));

    /* 步骤 3：ILI9341 设备配置
     * 备注: ILI9341 不支持 data_endian 字段（与 ST7789 不同）
     *       ILI9341 SPI 16-bit 模式默认期望大端数据（高字节先发）
     *       LVGL 端 LV_COLOR_16_SWAP=1 让 LVGL 输出大端，匹配 ILI9341
     *       lcd_fill_color 内部做 __builtin_bswap16 交换 */
    ili9341_vendor_config_t vendor_config = {
        .init_cmds      = lcd_init_cmds,
        .init_cmds_size = sizeof(lcd_init_cmds) / sizeof(ili9341_lcd_init_cmd_t),
    };

    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = EXAMPLE_PIN_NUM_LCD_RST,              /* GPIO13 */
        .bits_per_pixel = EXAMPLE_LCD_BIT_PER_PIXEL,            /* 16 */
        .rgb_ele_order  = LCD_RGB_ELEMENT_ORDER_RGB,            /* RGB 顺序（参考项目一致）*/
        .vendor_config  = &vendor_config,                       /* 厂商初始化命令 */
    };

    /* 步骤 4：创建 ILI9341 panel */
    ESP_ERROR_CHECK(esp_lcd_new_panel_ili9341(s_io_handle, &panel_config, &s_panel_handle));

    /* 步骤 5：启动序列 */
    ESP_ERROR_CHECK(esp_lcd_panel_reset(s_panel_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(s_panel_handle, true));

    /* 步骤 6：方向与偏移（p169h002 关键）
     * 备注: ILI9341 显存 240×320，p169h002 用 240×280，需要 set_gap 指定偏移
     *       set_gap(0, 20) 让 draw_bitmap 时 y 坐标自动 +20，对齐屏幕可视区域
     *       与初始化命令 0x2B 中的 0x14（=20）一致 */
    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(s_panel_handle, 0, 20));
    ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(s_panel_handle, false));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(s_panel_handle, false, false));

    ESP_LOGI(TAG, "ILI9341 LCD init OK (%dx%d, gap y=20)", EXAMPLE_LCD_H_RES, EXAMPLE_LCD_V_RES);
    return ESP_OK;
}


/* ============================================================
 * lcd_panel_get() —— 暴露 panel 句柄给上层
 * ============================================================ */
esp_lcd_panel_handle_t lcd_panel_get(void)
{
    return s_panel_handle;
}


/* ============================================================
 * lcd_fill_color() —— 整屏填色（用于开机清屏 / 调试）
 * 备注: 分行刷，每行 240 像素 × 2 字节 = 480 字节，DMA 友好
 *
 * 字节序说明:
 *   - ILI9341 SPI 16-bit 模式期望大端数据（高字节先发）
 *   - ESP32 是小端 CPU，uint16_t 0xF800 在内存中是 [0x00, 0xF8]
 *   - 若直接发送，ILI9341 把 0x00 当高字节 → 收到 0x00F8（错误颜色）
 *   - 解决: __builtin_bswap16 交换字节，内存变 [0xF8, 0x00] → ILI9341 收到 0xF800（正确）
 *   - 调用者传入"逻辑 RGB565 值"即可（如 0xF800 = 红），函数内部自动交换
 * ============================================================ */
void lcd_fill_color(uint16_t color)
{
    /* 字节交换：把逻辑 RGB565 值转成 ILI9341 期望的大端内存布局 */
    uint16_t swapped = __builtin_bswap16(color);
    uint16_t *buf = heap_caps_malloc(EXAMPLE_LCD_H_RES * sizeof(uint16_t), MALLOC_CAP_DMA);
    if (buf == NULL) {
        ESP_LOGE(TAG, "lcd_fill_color: malloc failed");
        return;
    }
    for (int i = 0; i < EXAMPLE_LCD_H_RES; i++) buf[i] = swapped;
    for (int y = 0; y < EXAMPLE_LCD_V_RES; y++) {
        esp_lcd_panel_draw_bitmap(s_panel_handle, 0, y, EXAMPLE_LCD_H_RES, y + 1, buf);
    }
    free(buf);
}


/* ============================================================
 * 背光控制（GPIO8，高电平点亮）
 * 备注: 休眠模式关背光省电，唤醒/触摸时点亮
 *       p169h002 背光引脚为 GPIO8，高有效（若模组为低有效，把 set_level 的值对调）
 * ============================================================ */
void lcd_backlight_init(void)
{
    gpio_config_t bl_conf = {
        .pin_bit_mask = 1ULL << EXAMPLE_PIN_NUM_LCD_BL,
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&bl_conf));
    gpio_set_level(EXAMPLE_PIN_NUM_LCD_BL, 1);   /* 初始化时点亮屏幕 */
}

void lcd_backlight_on(void)
{
    gpio_set_level(EXAMPLE_PIN_NUM_LCD_BL, 1);
}

void lcd_backlight_off(void)
{
    gpio_set_level(EXAMPLE_PIN_NUM_LCD_BL, 0);
}
