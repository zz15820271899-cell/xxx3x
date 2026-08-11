#if 1

/*********************
 *      INCLUDES
 *********************/
#include "lv_port_disp_template.h"
#include <stdbool.h>
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "lcd.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "lvgl.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_io.h"

/*********************
 *      DEFINES
 *********************/
/* 备注: 直接复用 lcd.h 里的 EXAMPLE_LCD_H_RES / V_RES，避免重复定义 */
#ifndef MY_DISP_HOR_RES
    #define MY_DISP_HOR_RES    EXAMPLE_LCD_H_RES
#endif

#ifndef MY_DISP_VER_RES
    #define MY_DISP_VER_RES    EXAMPLE_LCD_V_RES
#endif

/* 备注: LVGL 绘制缓冲区大小（像素数）
 *   - 50 行双缓冲: 每个 buf = H_RES × 50，buf1 + buf2 两个缓冲区
 *   - 优点: 内存占用小（240×50×2×2 ≈ 47 KB），给 WiFi 等功能留足堆内存
 *   - 性能: LVGL 渲染 buf1 时 DMA 传输 buf2，并行度好，滑动流畅
 *   - 全屏双缓冲（280行）会占 ~262 KB，加 WiFi 协议栈后内存不足导致系统重启
 *   - 必须 DMA 内存: 用 heap_caps_malloc(MALLOC_CAP_DMA) 分配 */
#define MY_DISP_BUF_LINES    (50)

/**********************
 *  STATIC PROTOTYPES
 **********************/
static void disp_init(void *user_ctx);
static bool notify_lvgl_flush_ready(esp_lcd_panel_io_handle_t panel_io,
                                    esp_lcd_panel_io_event_data_t *edata, void *user_ctx);
static void disp_flush(lv_disp_drv_t * disp_drv, const lv_area_t * area, lv_color_t * color_p);

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

void lv_port_disp_init(void)
{
    /*-------------------------
     * Initialize your display
     * -----------------------*/
    /* 备注: 先声明 disp_drv（静态），把地址传给 lcd_init 作为 DMA 回调的 user_ctx
     *       lcd_init 会在 SPI IO 注册时把 user_ctx 存起来，DMA 传输完成时回调能拿到 disp_drv */
    static lv_disp_drv_t disp_drv;
    disp_init(&disp_drv);

    /*-----------------------------
     * Create a buffer for drawing
     *----------------------------*/
    /* 备注: 用 heap_caps_malloc 分配 DMA 可访问内存，SPI DMA 能直接访问
     *       static 数组可能不在 DMA 内存区，导致 SPI 传输异常或性能下降
     *       双缓冲（buf1 + buf2）让 LVGL 渲染和 SPI 传输并行 */
    size_t buf_size = MY_DISP_HOR_RES * MY_DISP_BUF_LINES * sizeof(lv_color_t);
    lv_color_t *buf1 = (lv_color_t *)heap_caps_malloc(buf_size, MALLOC_CAP_DMA);
    assert(buf1);
    lv_color_t *buf2 = (lv_color_t *)heap_caps_malloc(buf_size, MALLOC_CAP_DMA);
    assert(buf2);

    static lv_disp_draw_buf_t draw_buf_dsc;
    lv_disp_draw_buf_init(&draw_buf_dsc, buf1, buf2, MY_DISP_HOR_RES * MY_DISP_BUF_LINES);

    /*-----------------------------------
     * Register the display in LVGL
     *----------------------------------*/
    lv_disp_drv_init(&disp_drv);                    /*Basic initialization*/

    /*Set the resolution of the display*/
    disp_drv.hor_res = MY_DISP_HOR_RES;
    disp_drv.ver_res = MY_DISP_VER_RES;

    /*Used to copy the buffer's content to the display*/
    disp_drv.flush_cb = disp_flush;

    /*Set a display buffer*/
    disp_drv.draw_buf = &draw_buf_dsc;

    /*Finally register the driver*/
    lv_disp_drv_register(&disp_drv);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

/* SPI DMA 传输完成回调（在 SPI 中断上下文调用）
 * 备注: 异步 flush 的核心——SPI 传输完成后才通知 LVGL 可以渲染下一帧
 *       之前在 disp_flush 里立即调 lv_disp_flush_ready 是错误的，
 *       因为 esp_lcd_panel_draw_bitmap 是非阻塞的，启动 DMA 后立即返回，
 *       立即通知会导致 LVGL 在 DMA 还在传输时就写新数据，造成撕裂和卡顿 */
static bool IRAM_ATTR notify_lvgl_flush_ready(esp_lcd_panel_io_handle_t panel_io,
                                              esp_lcd_panel_io_event_data_t *edata, void *user_ctx)
{
    lv_disp_drv_t *disp_driver = (lv_disp_drv_t *)user_ctx;
    lv_disp_flush_ready(disp_driver);
    return false;
}

/*Initialize your display and the required peripherals.*/
static void disp_init(void *user_ctx)
{
    /* 备注: 把 DMA 传输完成回调和 user_ctx(disp_drv*) 传给 lcd_init
     *       lcd_init 注册 SPI panel IO 时会设置 on_color_trans_done 回调 */
    lcd_init(notify_lvgl_flush_ready, user_ctx);
    lv_init();   /*调用 LVGL 初始化函数*/
}

/*Flush the content of the internal buffer the specific area on the display
 * 备注: 异步模式——这里只启动 SPI DMA 传输，不调 lv_disp_flush_ready
 *       传输完成时由 notify_lvgl_flush_ready 回调通知 LVGL */
static void disp_flush(lv_disp_drv_t * disp_drv, const lv_area_t * area, lv_color_t * color_p)
{
    /* 备注: esp_lcd_panel_draw_bitmap 第 4/5 参数是 x_end/y_end（不含），不是宽高
     *       area->x2 / area->y2 是 LVGL 区域的最后一个像素坐标，需 +1 得到结束坐标
     *       该函数启动 SPI DMA 传输后立即返回（非阻塞），不等待传输完成 */
    esp_lcd_panel_draw_bitmap(lcd_panel_get(), area->x1, area->y1, area->x2 + 1, area->y2 + 1, color_p);
    /* 注意: 这里不调 lv_disp_flush_ready！传输完成由 SPI 中断回调处理 */
}

#else /*Enable this file at the top*/

/*This dummy typedef exists purely to silence -Wpedantic.*/
typedef int keep_pedantic_happy;
#endif
