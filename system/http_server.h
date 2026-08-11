#ifndef __HTTP_SERVER_H
#define __HTTP_SERVER_H

#include "esp_err.h"

/* ============================================================
 * HTTP 服务器模块
 * 备注:
 *   - 提供控制手表唤醒的网页界面
 *   - GET  /        → 返回 HTML 控制页面
 *   - POST /wake    → 唤醒手表（点亮背光），返回 JSON 结果
 *   - GET  /state   → 返回当前电源状态 JSON
 *   - 浏览器访问 http://<手表IP>/ 即可打开控制页
 *   - 依赖 WiFi 已连接，启动后随 WiFi 一直运行
 * ============================================================ */

/* 启动 HTTP 服务器（WiFi 连接成功后调用）*/
esp_err_t http_server_start(void);

#endif /* __HTTP_SERVER_H */
