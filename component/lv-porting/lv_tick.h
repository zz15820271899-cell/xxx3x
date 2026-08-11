#ifndef __LV_TICK_H
#define __LV_TICK_H

#include <stdbool.h>

/* ============================================================
 * LVGL FreeRTOS 移植层
 * 备注: 提供 LVGL 互斥锁和独立任务，使 LVGL 运行在 FreeRTOS 任务中
 *   - LVGL 非线程安全，多任务环境下所有 LVGL API 调用必须 lvgl_lock/unlock 保护
 *   - lvgl_port_start() 创建 LVGL 后台任务，内部循环调用 lv_timer_handler()
 *   - 后续新增任务（时钟、传感器等）如需更新 UI：
 *       if (lvgl_lock(-1)) { lv_obj_set_...(obj, ...); lvgl_unlock(); }
 *   - LVGL tick 由 lv_conf.h 的 LV_TICK_CUSTOM + esp_timer_get_time() 自动提供
 * ============================================================ */

/* 获取 LVGL 互斥锁（调用任何 LVGL API 前必须先获取）
 * 参数 timeout_ms: -1=无限等待, 0=不等待, >0=超时毫秒数
 * 返回 true 表示获取成功，可调用 LVGL API；false 表示超时/失败 */
bool lvgl_lock(int timeout_ms);

/* 释放 LVGL 互斥锁（LVGL API 调用完毕后必须释放）*/
void lvgl_unlock(void);

/* 启动 LVGL 任务（创建互斥锁 + 后台任务跑 lv_timer_handler 循环）
 * 备注: 必须在 LVGL 显示/输入驱动初始化完成后调用 */
void lvgl_port_start(void);

#endif /* __LV_TICK_H */
