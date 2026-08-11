# lv-porting 组件：LVGL 移植层
# 备注:
#   - lv_port_disp_template.c 引用了 lcd.h，需要依赖 system 组件
#   - lv_port_indev_template.c 引用了 touch.h，需要依赖 system 组件
#   - lv_tick.c: LVGL FreeRTOS 移植层（lvgl_lock/unlock + LVGL 任务）
idf_component_register(SRCS
                        "lv_port_disp_template.c"
                        "lv_port_indev_template.c"
                        "lv_tick.c"
                    INCLUDE_DIRS "."
                    REQUIRES lvgl
                    PRIV_REQUIRES system)
