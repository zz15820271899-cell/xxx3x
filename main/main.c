#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_log.h"
#include "lvgl.h"
#include "lv_port_disp_template.h"
#include "lv_port_indev_template.h"
#include "lv_tick.h"            /* lvgl_port_start / lvgl_lock / lvgl_unlock */
#include "lcd.h"
#include "touch.h"
#include "wifi.h"               /* wifi_start / wifi_set_status_callback */
#include "power.h"              /* power_init / power_wake_request */
#include "http_server.h"        /* http_server_start */
#include "gui_guider.h"
#include "events_init.h"

/* 备注: LV_TICK_CUSTOM 已在 lv_conf.h 中启用（用 esp_timer_get_time()），
 *       LVGL 自动获取 tick，无需 lv_tick_inc() 和 lv_esp_timer_init() */

static const char *TAG = "main";

/* ============================================================
 * WiFi 配置（修改为你自己的 SSID 和密码）
 * ============================================================ */
#define WIFI_SSID       "YOUR_SSID"        /* 上传前已脱敏，使用时替换为实际 WiFi 名 */
#define WIFI_PASSWORD   "YOUR_PASSWORD"    /* 上传前已脱敏，使用时替换为实际 WiFi 密码 */

/* WiFi 状态显示 Label（动态创建，挂到 GUI Guider 生成的 tab_1 上）
 * 备注: 不修改 GUI Guider 生成代码，避免重新生成时被覆盖 */
static lv_obj_t *s_wifi_label = NULL;

/* HTTP 服务器是否已启动（WiFi 首次连接成功后启动一次）*/
static bool s_http_started = false;

/* ------------------------------------------------------------
 * WiFi 状态回调（在 WiFi 事件任务上下文调用，不可阻塞）
 * 备注: 更新 LVGL 必须加锁，且 lv_label_set_text 会拷贝字符串，回调返回后字符串无需保持有效
 * ------------------------------------------------------------ */
static void on_wifi_status(wifi_status_t status, const char *ip_str, void *user_ctx)
{
    (void) user_ctx;

    /* 备注: WiFi 事件回调在 esp_event 任务上下文，不是 LVGL 任务，必须 lvgl_lock 保护 */
    if (!lvgl_lock(200)) {
        ESP_LOGW(TAG, "lvgl_lock timeout in wifi callback");
        return;
    }

    if (s_wifi_label == NULL) {
        lvgl_unlock();
        return;
    }

    switch (status) {
    case WIFI_STATUS_DISCONNECTED:
        lv_label_set_text(s_wifi_label, "WiFi: Disconnected");
        break;
    case WIFI_STATUS_CONNECTING:
        lv_label_set_text(s_wifi_label, "WiFi: Connecting...");
        break;
    case WIFI_STATUS_CONNECTED:
        if (ip_str) {
            char buf[48];
            snprintf(buf, sizeof(buf), "WiFi: %s", ip_str);
            lv_label_set_text(s_wifi_label, buf);
        } else {
            lv_label_set_text(s_wifi_label, "WiFi: Connected");
        }
        /* WiFi 首次连接成功后启动 HTTP 服务器（只需启动一次）
         * 备注: http_server_start 内部 httpd_start 会创建后台任务，重复启动会失败 */
        if (!s_http_started) {
            s_http_started = true;
            esp_err_t r = http_server_start();
            if (r == ESP_OK) {
                ESP_LOGI(TAG, "HTTP server ready at http://%s/", ip_str ? ip_str : "?");
            }
        }
        break;
    }

    lvgl_unlock();
}

void app_main(void)
{
    /* 阶段 1：显示驱动初始化（SPI + ILI9341 + LVGL disp 驱动注册）*/
    lv_port_disp_init();

    /* 阶段 1.5：背光初始化（GPIO8，默认点亮）
     * 备注: 必须在 power_init 之前调用，power 模块依赖背光控制函数 */
    lcd_backlight_init();

    /* 阶段 2：触摸输入初始化（I2C + CST816S + LVGL indev 驱动注册）*/
    lv_port_indev_init();

    /* 阶段 3：加载 GUI Guider 设计的界面
     * 备注: 此时 LVGL 后台任务尚未启动，无并发竞争，直接调用 LVGL API 安全 */
    setup_ui(&guider_ui);
    events_init(&guider_ui);
    ESP_LOGI(TAG, "UI loaded");

    /* 阶段 4：创建 WiFi 状态 Label，挂到 tab_1 顶部
     * 备注: 在 lvgl_port_start 之前，无需加锁 */
    s_wifi_label = lv_label_create(guider_ui.screen_tabview_1_tab_1);
    lv_obj_set_pos(s_wifi_label, 5, 5);
    lv_label_set_text(s_wifi_label, "WiFi: Init...");
    lv_obj_set_style_text_color(s_wifi_label, lv_color_hex(0x000000), 0);
    lv_obj_set_style_text_font(s_wifi_label, &lv_font_montserratMedium_12, 0);

    /* 阶段 5：启动 LVGL 后台任务（FreeRTOS 任务跑 lv_timer_handler 循环）
     * 备注: 启动后所有 LVGL API 调用（含其他任务）必须 lvgl_lock/unlock 保护 */
    lvgl_port_start();

    /* 阶段 6：启动 WiFi
     * 备注: 先注册状态回调，再 wifi_start 启动连接任务
     *       WiFi 任务优先级 5，高于 LVGL 的 2，保证连接响应及时
     *       WiFi 连接成功后回调里启动 HTTP 服务器 */
    wifi_set_status_callback(on_wifi_status, NULL);
    esp_err_t ret = wifi_start(WIFI_SSID, WIFI_PASSWORD);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "WiFi start failed: %s", esp_err_to_name(ret));
        if (lvgl_lock(-1)) {
            lv_label_set_text(s_wifi_label, "WiFi: Start failed");
            lvgl_unlock();
        }
    }

    /* 阶段 7：启动电源管理（休眠监控任务）
     * 备注: 10 秒无触摸 → 关背光休眠；触摸/HTTP 可唤醒
     *       优先级 3，介于 LVGL(2) 和 WiFi(5) 之间
     *       依赖 touch_init（已在前）和 lcd_backlight_init（已在前）*/
    power_init();

    /* app_main 退出后，LVGL、WiFi、power 三个任务持续运行 */
    ESP_LOGI(TAG, "app_main finished, LVGL + WiFi + power tasks running");
}
