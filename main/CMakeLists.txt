# main 组件：依赖 system、lvgl、lv-porting、guider 四个组件
# 备注:
#   - 组件名 = 目录名（除非在 idf_component.yml 里 alias）
#   - lvgl 目录已从 lvgl-release-v8.3 改名为 lvgl，组件名即 "lvgl"
#   - guider 组件提供 setup_ui() 等 GUI Guider 生成函数
idf_component_register(SRCS "main.c"
                    INCLUDE_DIRS "."
                    PRIV_REQUIRES system
                                  lvgl
                                  lv-porting
                                  guider)
