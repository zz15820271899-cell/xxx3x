/**
 * @file lv_port_indev_templ.c
 *
 * 备注: 已启用，对接 CST816S 触摸（touch.c），只注册 touchpad 输入设备
 *       优化: touch_read_point 内部已用 INT 引脚电平做闸门（INT 高→直接返回 false），
 *             所以这里每次 LVGL read_cb 都直接调用，无需再用信号量做闸门。
 *             无触摸时 touch_read_point 立即返回 false，不做 I2C 读取，不会阻塞。
 */

#if 1

/*********************
 *      INCLUDES
 *********************/
#include "lv_port_indev_template.h"
#include "touch.h"
#include "lvgl.h"

/*********************
 *      DEFINES
 *********************/

/**********************
 *      TYPEDEFS
 **********************/

/**********************
 *  STATIC PROTOTYPES
 **********************/
static void touchpad_init(void);
static void touchpad_read(lv_indev_drv_t * indev_drv, lv_indev_data_t * data);

/**********************
 *  STATIC VARIABLES
 **********************/
lv_indev_t * indev_touchpad;

/* 备注: 缓存上次读取的坐标，供 LVGL read_cb 使用 */
static uint16_t s_last_x = 0;
static uint16_t s_last_y = 0;

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/
void lv_port_indev_init(void)
{
    /*------------------
     * Touchpad
     * -----------------*/
    static lv_indev_drv_t indev_drv;

    /* 初始化 CST816S 触摸硬件 */
    touchpad_init();

    /* 注册 touchpad 输入设备 */
    lv_indev_drv_init(&indev_drv);
    indev_drv.type = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = touchpad_read;
    indev_touchpad = lv_indev_drv_register(&indev_drv);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

/* ------------------
 * Touchpad
 * ------------------ */

/* 初始化触摸硬件（调用 touch.c 的 touch_init）*/
static void touchpad_init(void)
{
    touch_init();
}

/* LVGL 周期调用：读取触摸状态和坐标
 * 备注: touch_read_point 内部已检查 INT 引脚电平——
 *   - INT 高（无触摸）→ 立即返回 false，不做 I2C 读取，不阻塞
 *   - INT 低（有触摸）→ 做 I2C 读取，返回坐标
 *   所以这里每次都直接调用，让 LVGL 能持续获取坐标变化，支持滑动 gesture */
static void touchpad_read(lv_indev_drv_t * indev_drv, lv_indev_data_t * data)
{
    (void) indev_drv;

    uint16_t x, y;
    if (touch_read_point(&x, &y)) {
        /* 有触摸：返回按下状态和当前坐标 */
        data->state = LV_INDEV_STATE_PR;
        data->point.x = x;
        data->point.y = y;
        s_last_x = x;
        s_last_y = y;
    } else {
        /* 无触摸：返回释放状态，保持最后坐标 */
        data->state = LV_INDEV_STATE_REL;
        data->point.x = s_last_x;
        data->point.y = s_last_y;
    }
}

#else /*Enable this file at the top*/

/*This dummy typedef exists purely to silence -Wpedantic.*/
typedef int keep_pedantic_happy;
#endif
