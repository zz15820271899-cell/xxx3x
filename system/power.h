#ifndef __POWER_H
#define __POWER_H

#include <stdbool.h>
#include "esp_err.h"

/* ============================================================
 * 电源/休眠管理模块
 * 备注:
 *   - 休眠策略: 关背光省电，系统/WiFi/HTTP 保持运行（保证 HTTP 可唤醒）
 *   - 10 秒无触摸操作 → 自动关背光进入休眠
 *   - 唤醒源: 触摸（INT 中断）/ HTTP /wake 接口
 *   - power_init() 初始化背光 + 启动监控任务
 *   - power_wake_request() 请求唤醒（HTTP 处理函数调用）
 *
 * 工作流程:
 *   唤醒态: 每 500ms 检查 (now - 最后活动时间) > 10s → 关背光, 转休眠态
 *   休眠态: 每 50ms 检查触摸信号量 + 唤醒事件位 → 开背光, 转唤醒态
 * ============================================================ */

/* 电源状态 */
typedef enum {
    POWER_STATE_AWAKE  = 0,   /* 唤醒（背光亮）*/
    POWER_STATE_ASLEEP = 1,   /* 休眠（背光灭）*/
} power_state_t;

/* 初始化电源管理（背光 GPIO + 监控任务）
 * 备注: 必须在 touch_init / lcd_backlight_init 之后调用
 *       默认开机为唤醒态，背光点亮 */
esp_err_t power_init(void);

/* 请求唤醒（在 HTTP 处理函数或其他任务中调用）
 * 备注: 线程安全，可多次调用；若已在唤醒态则仅刷新活动时间（重置 10s 计时）*/
void power_wake_request(void);

/* 获取当前电源状态 */
power_state_t power_get_state(void);

#endif /* __POWER_H */
