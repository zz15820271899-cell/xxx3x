# The following five lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.22)

# 备注: 把 system/ 和 component/ 下的子目录注册为额外组件目录
#       - system/            : lcd.c / touch.c（组件名 "system"）
#       - component/lvgl     : LVGL v8.3（组件名 "lvgl"，目录已改名）
#       - component/lv-porting: LVGL 移植层（组件名 "lv-porting"）
#       - component/guider   : GUI Guider 生成的 UI 代码（组件名 "guider"）
set(EXTRA_COMPONENT_DIRS
    "${CMAKE_CURRENT_LIST_DIR}/system"
    "${CMAKE_CURRENT_LIST_DIR}/component/lvgl"
    "${CMAKE_CURRENT_LIST_DIR}/component/lv-porting"
    "${CMAKE_CURRENT_LIST_DIR}/component/guider"
)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(MY-WATCH)
