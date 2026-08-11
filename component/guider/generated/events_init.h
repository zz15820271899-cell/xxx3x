/*
 * events_init.h
 * 备注: GUI Guider 生成代码中 setup_scr_screen.c 引用了此头文件，
 *       但当前界面没有事件回调，故提供空实现以满足编译依赖
 */
#ifndef EVENTS_INIT_H
#define EVENTS_INIT_H
#ifdef __cplusplus
extern "C" {
#endif

#include "lvgl.h"
#include "gui_guider.h"

/* 备注: 声明 events_init，供 main.c 调用 */
void events_init(lv_ui *ui);

#ifdef __cplusplus
}
#endif
#endif /* EVENTS_INIT_H */
