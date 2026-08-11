# guider 组件：GUI Guider 生成的 UI 代码
# 备注:
#   - 原始 CMakeLists 是为 Linux 模拟器（Wayland/libdrm）写的，ESP32 上不可用
#   - 此处改为 ESP-IDF 组件注册方式，只编译 ESP32 需要的源文件
#   - custom/    : 用户自定义代码
#   - generated/ : GUI Guider 自动生成的界面代码
#       - setup_scr_screen.c : screen 界面（TabView 三页：图片+数字时钟 / 图片+模拟时钟 / 动画图片）
#       - gui_guider.c       : setup_ui() 等顶层函数
#       - widgets_init.c     : 控件初始化 + 时钟定时器回调 + 动画图片帧数组
#       - guider_fonts/      : GUI Guider 自定义字体（montserratMedium_12, AlexBrush_Regular_30）
#       - images/            : 图片资源（C 数组形式，2 张静态图 + 67 帧动画）
#   - dclock/analogclock/animimg 控件已在 lvgl 组件（src/extra/widgets/）中
# 备注: 用 file(GLOB) 自动收集图片和字体源文件，加减资源无需改 CMakeLists
file(GLOB GUI_GUIDER_IMAGES_SRCS "${CMAKE_CURRENT_LIST_DIR}/generated/images/*.c")
file(GLOB GUI_GUIDER_FONTS_SRCS  "${CMAKE_CURRENT_LIST_DIR}/generated/guider_fonts/*.c")

idf_component_register(SRCS
                        "custom/custom.c"
                        "generated/gui_guider.c"
                        "generated/setup_scr_screen.c"
                        "generated/widgets_init.c"
                        "generated/events_init.c"
                        ${GUI_GUIDER_FONTS_SRCS}
                        ${GUI_GUIDER_IMAGES_SRCS}
                    INCLUDE_DIRS
                        "custom"
                        "generated"
                        "generated/guider_fonts"
                        "generated/images"
                    REQUIRES
                        lvgl)
