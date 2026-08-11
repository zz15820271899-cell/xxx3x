# system 组件：包含 lcd.c、touch.c、wifi.c、power.c、http_server.c
# 备注: v6.0 已把旧版 "driver" 组件拆分为 esp_driver_gpio / esp_driver_i2c /
#       esp_driver_spi 等，不要再用 "driver"，否则 cmake 报 "unknown component"
# 备注: esp_lcd_ili9341 通过 managed_components 自动下载（见 idf_component.yml）
# 备注: wifi.c 依赖 esp_wifi、esp_event、esp_netif、nvs_flash
# 备注: http_server.c 依赖 esp_http_server
# 备注: power.c 依赖 lvgl（黑色覆盖层），lvgl_lock/unlock 用 extern 声明
#       不 REQUIRES lv-porting，避免与 lv-porting PRIV_REQUIRES system 循环依赖
idf_component_register(SRCS "lcd.c" "touch.c" "wifi.c" "power.c" "http_server.c"
                    INCLUDE_DIRS "."
                    REQUIRES esp_lcd
                             esp_driver_gpio
                             esp_driver_i2c
                             esp_driver_spi
                             esp_wifi
                             esp_event
                             esp_netif
                             nvs_flash
                             esp_http_server
                             lvgl)
