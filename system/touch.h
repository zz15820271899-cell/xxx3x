#ifndef __TOUCH_H
#define __TOUCH_H

/* ============================================================
 * 备注：p169h002 触摸参数（统一定义处，其他文件只 include 不要重定义）
 *   - Touch 驱动 IC : CST816S
 *   - 接口          : I2C（I2C_NUM_0）
 *   - 7-bit 设备地址 : 0x15
 *   - 通讯速率      : 400kHz
 *   - 引脚          : SDA=5  SCL=4  RST=6  INT=7
 *   - INT 触发方式  : 下降沿
 *   - 坐标范围      : X 0~240, Y 0~280（与 LCD 一致）
 * ============================================================ */

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"

/* ---- I2C / Touch 引脚 ---- */
#define I2C_MASTER_NUM              0
#define I2C_MASTER_SCL_IO           (GPIO_NUM_4)
#define I2C_MASTER_SDA_IO           (GPIO_NUM_5)
#define EXAMPLE_LCD_TOUCH_RST       (GPIO_NUM_6)
#define EXAMPLE_LCD_TOUCH_INT       (GPIO_NUM_7)
#define I2C_MASTER_FREQ_HZ          (400 * 1000)
#define CST816S_I2C_ADDR            (0x15)

/* ---- 对外接口 ---- */
esp_err_t          touch_init(void);                                  /* 阶段 B：I2C + CST816S + INT 中断 */
BaseType_t         touch_wait_event(TickType_t ticks_to_wait);        /* 阻塞等待触摸事件 */
bool               touch_read_point(uint16_t *x, uint16_t *y);        /* 读当前触点，返回是否按下 */
SemaphoreHandle_t  touch_get_semaphore(void);                         /* 暴露内部信号量 */
uint32_t           touch_get_last_activity_tick(void);                /* 最后一次触摸的 tick（供休眠计时）*/

#endif /* __TOUCH_H */
