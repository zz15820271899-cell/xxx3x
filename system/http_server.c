/* ============================================================
 * HTTP 服务器实现
 * 备注:
 *   - 使用 ESP-IDF esp_http_server 组件
 *   - 三个路由: GET / (HTML页面), POST /wake (唤醒), GET /state (查询状态)
 *   - HTML 页面用 fetch 调 /wake 和 /state，无刷新交互
 *   - 服务器配置: 监听 80 端口，最大 URI 512，后台任务栈 4KB
 * ============================================================ */

#include "http_server.h"
#include <string.h>
#include "esp_http_server.h"
#include "esp_log.h"
#include "power.h"

static const char *TAG = "http";

/* ============================================================
 * HTML 控制页面
 * 备注: 内嵌字符串，避免文件系统依赖
 *       页面: 显示状态 + "唤醒手表" 按钮 + 自动刷新状态
 * ============================================================ */
static const char *s_html_page =
"<!DOCTYPE html><html><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>ESP32 手表控制</title>"
"<style>"
"body{font-family:Arial,sans-serif;text-align:center;margin-top:40px;background:#222;color:#eee}"
".card{background:#333;padding:30px;border-radius:12px;display:inline-block;min-width:260px}"
"button{background:#2195f6;color:#fff;border:none;padding:14px 28px;font-size:16px;"
"border-radius:8px;cursor:pointer;margin-top:16px;width:100%}"
"button:active{background:#1976d2}"
"#state{font-size:18px;margin:10px 0}"
".on{color:#4caf50}.off{color:#f44336}"
"</style></head><body>"
"<div class='card'>"
"<h2>ESP32 手表</h2>"
"<div id='state'>状态: 查询中...</div>"
"<button onclick='wake()'>唤醒手表</button>"
"</div>"
"<script>"
"function upd(s){var e=document.getElementById('state');"
"if(s==='awake'){e.innerHTML='状态: <span class=on>唤醒</span>';}"
"else{e.innerHTML='状态: <span class=off>休眠</span>';}}"
"function state(){fetch('/state').then(r=>r.json()).then(d=>upd(d.state)).catch(()=>upd('unknown'));}"
"function wake(){fetch('/wake',{method:'POST'}).then(r=>r.json()).then(d=>{upd(d.state);});}"
"state();setInterval(state,2000);"
"</script></body></html>";

/* ------------------------------------------------------------
 * GET / —— 返回 HTML 控制页面
 * ------------------------------------------------------------ */
static esp_err_t handler_root(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_send(req, s_html_page, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

/* ------------------------------------------------------------
 * POST /wake —— 唤醒手表
 * 备注: 调 power_wake_request 点亮背光，返回当前状态
 * ------------------------------------------------------------ */
static esp_err_t handler_wake(httpd_req_t *req)
{
    power_wake_request();
    /* 根据唤醒后状态返回（power_wake_request 已请求唤醒，状态可能尚未更新，直接按 awake 返回）*/
    const char *resp = "{\"state\":\"awake\"}";
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, resp, HTTPD_RESP_USE_STRLEN);
    ESP_LOGI(TAG, "wake requested via HTTP");
    return ESP_OK;
}

/* ------------------------------------------------------------
 * GET /state —— 查询当前电源状态
 * ------------------------------------------------------------ */
static esp_err_t handler_state(httpd_req_t *req)
{
    const char *resp = (power_get_state() == POWER_STATE_AWAKE)
                       ? "{\"state\":\"awake\"}"
                       : "{\"state\":\"asleep\"}";
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, resp, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

/* ============================================================
 * http_server_start —— 启动 HTTP 服务器并注册路由
 * ============================================================ */
esp_err_t http_server_start(void)
{
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 4;
    config.stack_size       = 4 * 1024;

    esp_err_t ret = httpd_start(&server, &config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* 注册路由 */
    static const httpd_uri_t uri_root = {
        .uri = "/", .method = HTTP_GET, .handler = handler_root
    };
    static const httpd_uri_t uri_wake = {
        .uri = "/wake", .method = HTTP_POST, .handler = handler_wake
    };
    static const httpd_uri_t uri_state = {
        .uri = "/state", .method = HTTP_GET, .handler = handler_state
    };

    httpd_register_uri_handler(server, &uri_root);
    httpd_register_uri_handler(server, &uri_wake);
    httpd_register_uri_handler(server, &uri_state);

    ESP_LOGI(TAG, "HTTP server started on port %d", config.server_port);
    return ESP_OK;
}
