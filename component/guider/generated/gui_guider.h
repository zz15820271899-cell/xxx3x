/*
* Copyright 2026 NXP
* NXP Proprietary. This software is owned or controlled by NXP and may only be used strictly in
* accordance with the applicable license terms. By expressly accepting such terms or by downloading, installing,
* activating and/or otherwise using the software, you are agreeing that you have read, and that you agree to
* comply with and are bound by, such license terms.  If you do not agree to be bound by the applicable license
* terms, then you may not retain, install, activate or otherwise use the software.
*/

#ifndef GUI_GUIDER_H
#define GUI_GUIDER_H
#ifdef __cplusplus
extern "C" {
#endif

#include "lvgl.h"

typedef struct
{
  
	lv_obj_t *screen;
	bool screen_del;
	lv_obj_t *screen_tabview_1;
	lv_obj_t *screen_tabview_1_tab_1;
	lv_obj_t *screen_tabview_1_tab_2;
	lv_obj_t *screen_tabview_1_tab_3;
	lv_obj_t *screen_img_1;
	lv_obj_t *screen_digital_clock_1;
	lv_obj_t *screen_img_2;
	lv_obj_t *screen_analog_clock_1;
	lv_obj_t *screen_animimg_1;
}lv_ui;

typedef void (*ui_setup_scr_t)(lv_ui * ui);

void ui_init_style(lv_style_t * style);

void ui_load_scr_animation(lv_ui *ui, lv_obj_t ** new_scr, bool new_scr_del, bool * old_scr_del, ui_setup_scr_t setup_scr,
                           lv_scr_load_anim_t anim_type, uint32_t time, uint32_t delay, bool is_clean, bool auto_del);

void ui_animation(void * var, int32_t duration, int32_t delay, int32_t start_value, int32_t end_value, lv_anim_path_cb_t path_cb,
                       uint16_t repeat_cnt, uint32_t repeat_delay, uint32_t playback_time, uint32_t playback_delay,
                       lv_anim_exec_xcb_t exec_cb, lv_anim_start_cb_t start_cb, lv_anim_ready_cb_t ready_cb, lv_anim_deleted_cb_t deleted_cb);


void init_scr_del_flag(lv_ui *ui);

void setup_ui(lv_ui *ui);

void init_keyboard(lv_ui *ui);

extern lv_ui guider_ui;


void setup_scr_screen(lv_ui *ui);
LV_IMG_DECLARE(_111_alpha_240x400);
LV_IMG_DECLARE(_11111_alpha_240x400);
#include "extra/widgets/animimg/lv_animimg.h"
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_00);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_01);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_02);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_03);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_04);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_05);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_06);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_07);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_08);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_09);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_10);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_11);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_12);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_13);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_14);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_15);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_16);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_17);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_18);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_19);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_20);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_21);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_22);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_23);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_24);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_25);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_26);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_27);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_28);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_29);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_30);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_31);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_32);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_33);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_34);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_35);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_36);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_37);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_38);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_39);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_40);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_41);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_42);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_43);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_44);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_45);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_46);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_47);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_48);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_49);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_50);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_51);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_52);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_53);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_54);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_55);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_56);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_57);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_58);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_59);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_60);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_61);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_62);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_63);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_64);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_65);
LV_IMG_DECLARE(screen_animimg_169a4fd084021dkvl_66);

LV_FONT_DECLARE(lv_font_montserratMedium_12)
LV_FONT_DECLARE(lv_font_AlexBrush_Regular_30)


#ifdef __cplusplus
}
#endif
#endif
