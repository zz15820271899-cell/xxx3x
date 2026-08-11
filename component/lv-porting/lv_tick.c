/* ============================================================
 * LVGL FreeRTOS 移植层实现
 * 备注:
 *   - ESP-IDF 本身就跑在 FreeRTOS 上，app_main 也是一个任务
 *   - 本文件把 LVGL 的 lv_timer_handler 循环放到独立任务里运行
 *   - 用互斥锁保护 LVGL API（非线程安全），其他任务调 LVGL API 前必须 lock
 *   - 后续新增任务（时钟、传感器等）通过 lvgl_lock/unlock 安全更新 UI
 * ============================================================ */

#include "lv_tick.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "lvgl.h"
#include "esp_log.h"

static const char *TAG = "lvgl_port";

/* LVGL 互斥锁：保护所有 LVGL API 调用（LVGL 非线程安全）
 * 备注: 必须在 lvgl_port_start 中创建后才能使用 */
static SemaphoreHandle_t s_lvgl_mux = NULL;

/* LVGL 任务参数
 * 备注:
 *   - 栈大小 6KB：LVGL 渲染 + 回调需要一定栈空间
 *   - 优先级 2：较低优先级，避免阻塞系统任务（如 WiFi/BT 栈需要更高优先级）
 *   - 后续新增任务优先级建议 >= 3，或按需调整 */
#define LVGL_TASK_STACK_SIZE    (6 * 1024)
#define LVGL_TASK_PRIORITY      2
#define LVGL_TASK_MAX_DELAY_MS  500     /* lv_timer_handler 返回延迟的上限 */
#define LVGL_TASK_MIN_DELAY_MS  1       /* 下限，避免空转吃 CPU */

/* ------------------------------------------------------------
 * lvgl_lock —— 获取 LVGL 互斥锁
 * ------------------------------------------------------------ */
bool lvgl_lock(int timeout_ms)
{
    /* 备注: s_lvgl_mux 必须已创建（lvgl_port_start 已调用）*/
    assert(s_lvgl_mux && "lvgl_port_start must be called first");

    const TickType_t timeout_ticks = (timeout_ms == -1) ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    return xSemaphoreTake(s_lvgl_mux, timeout_ticks) == pdTRUE;
}

/* ------------------------------------------------------------
 * lvgl_unlock —— 释放 LVGL 互斥锁
 * ------------------------------------------------------------ */
void lvgl_unlock(void)
{
    assert(s_lvgl_mux && "lvgl_port_start must be called first");
    xSemaphoreGive(s_lvgl_mux);
}

/* ------------------------------------------------------------
 * lvgl_port_task —— LVGL 后台任务
 * 备注: 持锁调用 lv_timer_handler，保证 LVGL 内部操作线程安全
 *       lv_timer_handler 返回下次该调用的建议延迟（ms），用 vTaskDelay 让出 CPU
 * ------------------------------------------------------------ */
static void lvgl_port_task(void *arg)
{
    (void) arg;
    ESP_LOGI(TAG, "LVGL task started");

    uint32_t task_delay_ms = LVGL_TASK_MAX_DELAY_MS;
    while (1) {
        /* 持锁跑 LVGL：lv_timer_handler 内部会调 disp_flush、indev_read 等
         * 备注: 其他任务若要调 LVGL API，会阻塞在 lvgl_lock 直到本任务释放 */
        if (lvgl_lock(-1)) {
            task_delay_ms = lv_timer_handler();
            lvgl_unlock();
        }

        /* 限制延迟范围，避免过长空转或过短占用 CPU */
        if (task_delay_ms > LVGL_TASK_MAX_DELAY_MS) {
            task_delay_ms = LVGL_TASK_MAX_DELAY_MS;
        } else if (task_delay_ms < LVGL_TASK_MIN_DELAY_MS) {
            task_delay_ms = LVGL_TASK_MIN_DELAY_MS;
        }
        vTaskDelay(pdMS_TO_TICKS(task_delay_ms));
    }
}

/* ------------------------------------------------------------
 * lvgl_port_start —— 启动 LVGL 任务
 * 备注: 必须在显示/输入驱动初始化完成后调用
 *       创建互斥锁 + 任务，任务立即开始跑 lv_timer_handler 循环
 * ------------------------------------------------------------ */
void lvgl_port_start(void)
{
    /* 创建 LVGL 互斥锁（FreeRTOS 互斥量，支持优先级继承）*/
    s_lvgl_mux = xSemaphoreCreateMutex();
    assert(s_lvgl_mux);

    /* 创建 LVGL 后台任务 */
    BaseType_t ret = xTaskCreate(lvgl_port_task,
                                 "LVGL",
                                 LVGL_TASK_STACK_SIZE,
                                 NULL,
                                 LVGL_TASK_PRIORITY,
                                 NULL);
    assert(ret == pdPASS);

    ESP_LOGI(TAG, "LVGL task created (stack=%d, prio=%d)",
             LVGL_TASK_STACK_SIZE, LVGL_TASK_PRIORITY);
}
