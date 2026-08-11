#ifndef __WIFI_H
#define __WIFI_H

#include <stdbool.h>
#include "esp_err.h"

/* ============================================================
 * WiFi 任务模块（STA 模式）
 * 备注:
 *   - 独立 FreeRTOS 任务运行，连接成功后保持连接，断线自动重连
 *   - 通过 wifi_set_status_callback() 回调通知上层连接状态变化
 *   - 上层（main.c）在回调里用 lvgl_lock/unlock 更新 UI
 *   - WiFi 初始化（nvs/event/netif/wifi）+ 启动连接任务，调用 wifi_start() 即可
 *
 * 使用流程:
 *   1. wifi_set_status_callback(on_wifi_status, NULL);   // 注册状态回调
 *   2. wifi_start(WIFI_SSID, WIFI_PASSWORD);              // 初始化并启动任务
 *   3. 回调 on_wifi_status 中根据 status 更新 UI Label
 * ============================================================ */

/* WiFi 连接状态（传给 status_callback）*/
typedef enum {
    WIFI_STATUS_DISCONNECTED = 0,   /* 未连接 / 断开 */
    WIFI_STATUS_CONNECTING,         /* 正在连接 */
    WIFI_STATUS_CONNECTED,          /* 已连接（已拿到 IP）*/
} wifi_status_t;

/* 状态回调函数类型
 * 参数: status 当前状态, ip_str 已连接时为 IP 字符串("x.x.x.x")，其他为 NULL
 * 备注: 此回调在 WiFi 事件任务上下文中调用，不可阻塞；更新 UI 需 lvgl_lock */
typedef void (*wifi_status_cb_t)(wifi_status_t status, const char *ip_str, void *user_ctx);

/* 注册状态回调（在 wifi_start 之前调用）
 * 参数: cb 回调函数, user_ctx 透传给回调的用户数据 */
void wifi_set_status_callback(wifi_status_cb_t cb, void *user_ctx);

/* 初始化 WiFi（NVS + 事件循环 + netif + WiFi STA）并创建连接任务
 * 参数: ssid WiFi 名称, password WiFi 密码
 * 备注: 内部会拷贝 ssid/password，调用者无需保持字符串有效
 *       连接任务无限循环: 未连接→重试，已连接→保持，断开→自动重连 */
esp_err_t wifi_start(const char *ssid, const char *password);

#endif /* __WIFI_H */
