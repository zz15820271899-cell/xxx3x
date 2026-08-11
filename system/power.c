/* ============================================================
 * 电源/休眠管理模块实现
 * 备注:
 *   - 监控任务 power_task: 单 FreeRTOS 任务，循环检测活动时间/唤醒事件
 *   - 活动时间来源: touch ISR 更新的 s_last_activity_tick + HTTP 唤醒时间
 *   - 唤醒事件: 触摸信号量(touch_mux) 或 HTTP 的 power_wake_request 设置事件位
 *   - 休眠仅关背光，LVGL/WiFi/HTTP 继续运行
 *
 * 任务优先级: 3（高于 LVGL 的 2，低于 WiFi 的 5），保证唤醒响应及时
 * ============================================================ */

#include "power.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "lvgl.h"
#include "lcd.h"
#include "touch.h"

/* 备注: lvgl_lock/unlock 实现在 lv-porting 组件的 lv_tick.c
 *       这里用 extern 声明，避免 system 组件 REQUIRES lv-porting 造成循环依赖
 *       （lv-porting 已 PRIV_REQUIRES system，若 system 再 REQUIRES lv-porting 会循环）*/
extern bool lvgl_lock(int timeout_ms);
extern void lvgl_unlock(void);

static const char *TAG = "power";

/* 任务参数 */
#define POWER_TASK_STACK_SIZE    (3 * 1024)
#define POWER_TASK_PRIORITY      3

/* 休眠超时: 10 秒无操作进入休眠 */
#define POWER_SLEEP_TIMEOUT_MS   (10 * 1000)
/* 唤醒态轮询周期 */
#define POWER_AWAKE_POLL_MS      (500)
/* 休眠态轮询周期（决定唤醒延迟，50ms 不可察觉）*/
#define POWER_ASLEEP_POLL_MS     (50)

/* 唤醒事件位（HTTP 触发）*/
#define POWER_WAKE_BIT           BIT0

/* ============================================================
 * 模块内部状态
 * ============================================================ */
static EventGroupHandle_t s_power_evt    = NULL;
static power_state_t      s_state        = POWER_STATE_AWAKE;
/* HTTP 唤醒请求的时间（用 tick 计），与触摸活动时间取较大者作为活动基准 */
static volatile uint32_t  s_http_act_tick = 0;

/* LVGL 全屏黑色覆盖层（休眠时显示，盖住所有控件实现"黑屏"）
 * 备注: 双保险——即使背光引脚无效，黑色覆盖层也能让屏幕看起来关闭
 *       用 lv_layer_top() 确保始终在最上层 */
static lv_obj_t *s_black_overlay = NULL;

/* ------------------------------------------------------------
 * power_get_state
 * ------------------------------------------------------------ */
power_state_t power_get_state(void)
{
    return s_state;
}

/* ------------------------------------------------------------
 * power_wake_request —— HTTP/其他任务请求唤醒
 * 备注: 设置事件位 + 刷新 HTTP 活动时间，重置 10s 计时
 * ------------------------------------------------------------ */
void power_wake_request(void)
{
    s_http_act_tick = xTaskGetTickCount();
    if (s_power_evt) {
        xEventGroupSetBits(s_power_evt, POWER_WAKE_BIT);
    }
}

/* ------------------------------------------------------------
 * power_task —— 电源监控任务
 * ------------------------------------------------------------ */
static void power_task(void *arg)
{
    (void) arg;
    ESP_LOGI(TAG, "power task started");

    /* 进入时把 HTTP 活动时间设为当前，避免开机立即休眠 */
    s_http_act_tick = xTaskGetTickCount();

    while (1) {
        if (s_state == POWER_STATE_AWAKE) {
            /* 唤醒态: 检查是否超时无操作 */
            uint32_t now        = xTaskGetTickCount();
            uint32_t touch_tick = touch_get_last_activity_tick();
            /* 活动基准 = 触摸活动时间 与 HTTP 活动时间 的较大者 */
            uint32_t last_act   = (touch_tick > s_http_act_tick) ? touch_tick : s_http_act_tick;

            uint32_t elapsed_ms = (now - last_act) * portTICK_PERIOD_MS;
            if (elapsed_ms >= POWER_SLEEP_TIMEOUT_MS) {
                /* 超时: 关背光 + 显示黑色覆盖层，进入休眠 */
                lcd_backlight_off();
                if (s_black_overlay && lvgl_lock(100)) {
                    lv_obj_clear_flag(s_black_overlay, LV_OBJ_FLAG_HIDDEN);  /* 显示黑屏 */
                    lvgl_unlock();
                }
                s_state = POWER_STATE_ASLEEP;
                ESP_LOGI(TAG, "enter sleep (no activity for %ums)", elapsed_ms);

                /* 进入休眠前清空触摸信号量，避免残留 token 立即唤醒 */
                while (xSemaphoreTake(touch_get_semaphore(), 0) == pdTRUE) { /* drain */ }
            } else {
                vTaskDelay(pdMS_TO_TICKS(POWER_AWAKE_POLL_MS));
            }
        } else {
            /* 休眠态: 等待唤醒（触摸信号量 或 HTTP 事件位）*/
            bool wake = false;

            /* 检查触摸: ISR give 信号量，非阻塞取 */
            if (xSemaphoreTake(touch_get_semaphore(), 0) == pdTRUE) {
                wake = true;
            }
            /* 检查 HTTP 唤醒事件位 */
            if (!wake && s_power_evt) {
                EventBits_t bits = xEventGroupWaitBits(s_power_evt,
                                                       POWER_WAKE_BIT,
                                                       pdTRUE,    /* 取出后清除 */
                                                       pdFALSE,
                                                       pdMS_TO_TICKS(POWER_ASLEEP_POLL_MS));
                if (bits & POWER_WAKE_BIT) {
                    wake = true;
                }
            }

            if (wake) {
                /* 唤醒: 隐藏黑色覆盖层 + 开背光 */
                if (s_black_overlay && lvgl_lock(100)) {
                    lv_obj_add_flag(s_black_overlay, LV_OBJ_FLAG_HIDDEN);  /* 隐藏黑屏，恢复 GUI */
                    lvgl_unlock();
                }
                lcd_backlight_on();
                s_state = POWER_STATE_AWAKE;
                /* 唤醒后刷新活动时间，重置 10s 计时 */
                s_http_act_tick = xTaskGetTickCount();
                ESP_LOGI(TAG, "wake up");
            }
        }
    }

    vTaskDelete(NULL);
}

/* ------------------------------------------------------------
 * power_init —— 初始化电源管理
 * 备注: 背光已在 lcd 层初始化（lcd_backlight_init），这里创建事件组+任务+黑色覆盖层
 *       调用者(main.c)需先调 lcd_backlight_init() 和 lvgl_port_start()
 *       （LVGL 任务已运行，创建覆盖层需加锁）
 * ------------------------------------------------------------ */
esp_err_t power_init(void)
{
    s_power_evt = xEventGroupCreate();
    if (s_power_evt == NULL) {
        ESP_LOGE(TAG, "create event group failed");
        return ESP_ERR_NO_MEM;
    }

    /* 创建全屏黑色覆盖层（初始隐藏）
     * 备注: 挂在 lv_layer_top()，保证盖在所有普通控件之上
     *       休眠时 clear HIDDEN 显示，唤醒时 add HIDDEN 隐藏
     *       必须加锁：power_init 在 lvgl_port_start 之后调用，LVGL 任务已在跑 */
    if (lvgl_lock(-1)) {
        s_black_overlay = lv_obj_create(lv_layer_top());
        if (s_black_overlay) {
            lv_obj_set_size(s_black_overlay, 240, 280);
            lv_obj_set_pos(s_black_overlay, 0, 0);
            lv_obj_set_style_bg_color(s_black_overlay, lv_color_black(), 0);
            lv_obj_set_style_bg_opa(s_black_overlay, 255, 0);
            lv_obj_set_style_border_width(s_black_overlay, 0, 0);
            lv_obj_clear_flag(s_black_overlay, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(s_black_overlay, LV_OBJ_FLAG_HIDDEN);  /* 初始隐藏 */
        }
        lvgl_unlock();
    }
    if (s_black_overlay == NULL) {
        ESP_LOGW(TAG, "create black overlay failed, only backlight control available");
    }

    BaseType_t ret = xTaskCreate(power_task,
                                 "power",
                                 POWER_TASK_STACK_SIZE,
                                 NULL,
                                 POWER_TASK_PRIORITY,
                                 NULL);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "create power task failed");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "power manager started (sleep timeout=%ds)", POWER_SLEEP_TIMEOUT_MS / 1000);
    return ESP_OK;
}
