#ifndef __LCD_H
#define __LCD_H

/* ============================================================
 * 备注：p169h002 LCD 屏幕参数（统一定义处，其他文件只 include 不要重定义）
 *   - LCD 驱动 IC : ILI9341（经参考项目 lcd_touch-master 验证，非 ST7789V）
 *   - 接口        : SPI（SPI2_HOST）
 *   - 分辨率      : 240 × 280（p169h002 实际值，ILI9341 显存 240×320，偏移 20 行）
 *   - 颜色格式    : 16-bit RGB565（大端，LV_COLOR_16_SWAP=1）
 *   - 引脚        : DC=9  CS=10  SCLK=11  MOSI=12  RST=13
 * ============================================================ */

#include "esp_err.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"

/* ---- LCD 分辨率 / 颜色 ---- */
#define EXAMPLE_LCD_H_RES           (240)   /* p169h002 水平分辨率 */
#define EXAMPLE_LCD_V_RES           (280)   /* p169h002 垂直分辨率 */
#define EXAMPLE_LCD_BIT_PER_PIXEL   (16)    /* RGB565 */

/* ---- LCD SPI 引脚 ---- */
#define EXAMPLE_LCD_HOST            SPI2_HOST
#define EXAMPLE_PIN_NUM_LCD_DC      (GPIO_NUM_9)
#define EXAMPLE_PIN_NUM_LCD_CS      (GPIO_NUM_10)
#define EXAMPLE_PIN_NUM_LCD_PCLK    (GPIO_NUM_11)
#define EXAMPLE_PIN_NUM_LCD_DATA0   (GPIO_NUM_12)
#define EXAMPLE_PIN_NUM_LCD_RST     (GPIO_NUM_13)
#define EXAMPLE_PIN_NUM_LCD_BL      (GPIO_NUM_8)    /* 背光控制引脚（高电平点亮）*/

/* ---- 对外接口 ----
 * 备注: lcd_init 的 on_color_trans_done / user_ctx 用于异步 flush
 *   - SPI DMA 传输完成时回调 on_color_trans_done
 *   - 回调里调 lv_disp_flush_ready()，让 LVGL 知道可以渲染下一帧
 *   - user_ctx 通常传 lv_disp_drv_t*，回调里用它通知 LVGL
 *   - 传 NULL 表示不使用异步回调（同步模式，性能差）
 * 备注: IDF v6.0 中回调类型名为 esp_lcd_panel_io_color_trans_done_cb_t
 *   （旧版/网上资料常写成 esp_lcd_panel_io_event_cb_t，v6.0 已改名，会导致编译错误）*/
esp_err_t              lcd_init(esp_lcd_panel_io_color_trans_done_cb_t on_color_trans_done,
                                void *user_ctx);
esp_lcd_panel_handle_t lcd_panel_get(void);                  /* 暴露 panel 句柄给上层 */
void                   lcd_fill_color(uint16_t color);       /* 整屏填色（清屏/调试） */
void                   lcd_backlight_init(void);             /* 背光 GPIO 初始化（默认点亮）*/
void                   lcd_backlight_on(void);               /* 开背光（唤醒时调用）*/
void                   lcd_backlight_off(void);              /* 关背光（休眠时调用）*/

#endif /* __LCD_H */
