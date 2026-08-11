/* ============================================================
 * WiFi 任务模块实现（STA 模式 + FreeRTOS 任务）
 * 备注:
 *   - 使用 ESP-IDF 默认事件循环（esp_event_loop_create_default）
 *   - WiFi 事件回调（WIFI_EVENT）和 IP 事件回调（IP_EVENT）在 event 任务上下文调用
 *   - 连接任务 wifi_task: 主动调 esp_wifi_connect() 发起连接，断线由事件回调重连
 *   - 状态变化通过 s_status_cb 回调通知上层
 *
 * 任务优先级说明:
 *   - WiFi 连接任务优先级 5（高于 LVGL 的 2），保证连接响应及时
 *   - 事件回调在 esp_event 任务上下文（默认优先级 20），不要在其中做耗时操作
 * ============================================================ */

#include "wifi.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_err.h"
#include "nvs_flash.h"
#include "esp_netif.h"           /* esp_netif_init / esp_netif_create_default_wifi_sta */

static const char *TAG = "wifi";

/* WiFi 连接任务参数 */
#define WIFI_TASK_STACK_SIZE    (6 * 1024)
#define WIFI_TASK_PRIORITY      5

/* 事件位: 用于 wifi_task 等待连接成功/失败信号 */
#define WIFI_CONNECTED_BIT      BIT0    /* IP_EVENT_STA_GOT_IP 时置位 */
#define WIFI_FAIL_BIT           BIT1    /* 连接失败时置位 */

/* 最大重试次数，超过后等待更久再重试 */
#define WIFI_MAX_RETRY          5

/* ============================================================
 * 模块内部状态
 * ============================================================ */
static wifi_status_cb_t s_status_cb     = NULL;
static void             *s_status_ctx    = NULL;

static EventGroupHandle_t s_wifi_event_group = NULL;   /* 连接成功/失败信号 */
static int                s_retry_count    = 0;        /* 当前重试次数 */
static char               s_ip_str[16]     = {0};      /* 当前 IP 字符串 */
static bool               s_wifi_started   = false;    /* WiFi 是否已启动 */

/* ============================================================
 * wifi_set_status_callback —— 注册状态回调
 * ============================================================ */
void wifi_set_status_callback(wifi_status_cb_t cb, void *user_ctx)
{
    s_status_cb  = cb;
    s_status_ctx = user_ctx;
}

/* 通知上层状态变化（在事件任务上下文调用，不可阻塞）*/
static void notify_status(wifi_status_t status, const char *ip_str)
{
    if (s_status_cb) {
        s_status_cb(status, ip_str, s_status_ctx);
    }
}

/* ============================================================
 * WiFi 事件回调（esp_event 任务上下文）
 * 备注: 不要在此做耗时操作或直接调 LVGL API
 * ============================================================ */
static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT) {
        switch (event_id) {
        case WIFI_EVENT_STA_START:
            /* STA 已启动，发起连接 */
            ESP_LOGI(TAG, "STA started, connecting...");
            notify_status(WIFI_STATUS_CONNECTING, NULL);
            esp_wifi_connect();
            break;

        case WIFI_EVENT_STA_DISCONNECTED: {
            /* 断开连接: 清除已连接位，置失败位，通知 wifi_task 重连 */
            ESP_LOGW(TAG, "STA disconnected, retry=%d", s_retry_count);
            xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT);

            if (s_retry_count < WIFI_MAX_RETRY) {
                s_retry_count++;
                esp_wifi_connect();
                notify_status(WIFI_STATUS_CONNECTING, NULL);
            } else {
                /* 超过最大重试，置 FAIL 位让 wifi_task 进入长延迟重试 */
                xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
                notify_status(WIFI_STATUS_DISCONNECTED, NULL);
            }
            break;
        }
        default:
            break;
        }
    } else if (event_base == IP_EVENT) {
        if (event_id == IP_EVENT_STA_GOT_IP) {
            /* 拿到 IP: 连接成功 */
            ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
            snprintf(s_ip_str, sizeof(s_ip_str), IPSTR, IP2STR(&event->ip_info.ip));
            ESP_LOGI(TAG, "Got IP: %s", s_ip_str);

            s_retry_count = 0;
            xEventGroupClearBits(s_wifi_event_group, WIFI_FAIL_BIT);
            xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);

            notify_status(WIFI_STATUS_CONNECTED, s_ip_str);
        }
    }
}

/* ============================================================
 * wifi_task —— WiFi 连接任务
 * 备注: 首次连接后，主要靠事件回调维护连接状态
 *       本任务循环等待 FAIL_BIT，触发后延时 10s 再重试（应对 AP 不可用场景）
 * ============================================================ */
static void wifi_task(void *arg)
{
    (void) arg;
    ESP_LOGI(TAG, "WiFi task started");

    while (1) {
        /* 等待连接成功或失败信号（首次启动后 WIFI_EVENT_STA_START 触发连接）*/
        EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
                                               WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                                               pdFALSE, pdFALSE,
                                               portMAX_DELAY);

        if (bits & WIFI_FAIL_BIT) {
            /* 超过最大重试次数，等 10s 后重置计数重新尝试 */
            ESP_LOGW(TAG, "Connect failed %d times, wait 10s before retry", WIFI_MAX_RETRY);
            vTaskDelay(pdMS_TO_TICKS(10000));

            s_retry_count = 0;
            xEventGroupClearBits(s_wifi_event_group, WIFI_FAIL_BIT);
            notify_status(WIFI_STATUS_CONNECTING, NULL);
            esp_wifi_connect();
        }
        /* 已连接则继续等待（下次断开会触发 STA_DISCONNECTED）*/
    }

    vTaskDelete(NULL);
}

/* ============================================================
 * wifi_start —— 初始化 WiFi 并启动连接任务
 * ============================================================ */
esp_err_t wifi_start(const char *ssid, const char *password)
{
    if (s_wifi_started) {
        ESP_LOGW(TAG, "WiFi already started");
        return ESP_ERR_INVALID_STATE;
    }

    /* 步骤 1: NVS Flash 初始化（WiFi 内部需要存储校准数据）
     * 备注: 如果 main.c 已初始化过 NVS，这里会返回 ESP_ERR_INVALID_STATE，可忽略 */
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "NVS init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* 步骤 2: 创建事件组（用于 wifi_task 等待连接结果）*/
    s_wifi_event_group = xEventGroupCreate();
    if (s_wifi_event_group == NULL) {
        ESP_LOGE(TAG, "Create event group failed");
        return ESP_FAIL;
    }

    /* 步骤 3: 初始化 TCP/IP 协议栈（lwIP）
     * 备注: 必须在 esp_event_loop_create_default 和 esp_netif_create_* 之前调用
     *       内部创建 tcpip mbox，缺失会导致 "tcpip_inpkt (Invalid mbox)" 断言
     *       返回 ESP_ERR_INVALID_STATE 表示已初始化，可忽略 */
    ret = esp_netif_init();
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "esp_netif_init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* 步骤 4: 创建默认事件循环（WiFi/IP 事件需要）
     * 备注: 若系统已创建过，返回 ESP_ERR_INVALID_STATE，可忽略 */
    ret = esp_event_loop_create_default();
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "Event loop create failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* 步骤 5: 创建默认 STA netif（WiFi STA 模式必须有网络接口）
     * 备注: 必须在 esp_wifi_start 之前创建，否则数据包到达时 netif 未就绪 */
    esp_netif_create_default_wifi_sta();

    /* 步骤 6: WiFi 初始化（读取 PHY 校准数据，配置底层驱动）*/
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    /* 步骤 7: 注册事件回调（WIFI_EVENT + IP_EVENT）*/
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT,
                                                        IP_EVENT_STA_GOT_IP,
                                                        &wifi_event_handler, NULL, NULL));

    /* 步骤 8: 配置 STA（SSID + 密码）*/
    wifi_config_t wifi_config = {0};
    strncpy((char *)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid) - 1);
    strncpy((char *)wifi_config.sta.password, password, sizeof(wifi_config.sta.password) - 1);
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;  /* 最低 WPA2 安全等级 */

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    /* 步骤 9: 创建 WiFi 连接任务 */
    BaseType_t xret = xTaskCreate(wifi_task,
                                  "WiFi",
                                  WIFI_TASK_STACK_SIZE,
                                  NULL,
                                  WIFI_TASK_PRIORITY,
                                  NULL);
    if (xret != pdPASS) {
        ESP_LOGE(TAG, "Create WiFi task failed");
        return ESP_FAIL;
    }

    s_wifi_started = true;
    ESP_LOGI(TAG, "WiFi STA started (ssid=%s)", ssid);
    return ESP_OK;
}
