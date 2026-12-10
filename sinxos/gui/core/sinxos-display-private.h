/******************************************************************************
* MIT licence
*
* Copyright (c) 2021 LVGL Kft
* 
* Permission is hereby granted, free of charge, to any person obtaining a copy 
* of this software and associated documentation files (the “Software”), to deal 
* in the Software without restriction, including without limitation the rights 
* to use, copy, modify, merge, publish, distribute, sublicense, and/or sell 
* copies of the Software, and to permit persons to whom the Software is furnished
* to do so, subject to the following conditions:
* 
* The above copyright notice and this permission notice shall be included in all 
* copies or substantial portions of the Software.
* 
* THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, 
* INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR 
* PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE 
* FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR 
* OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER 
* DEALINGS IN THE SOFTWARE.
*
********************************************************************************/

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/core/misc/sinxos-gui-types.h"
#include "draw/sinxos-draw.h"
#include "sinxos-obj.h"
#include "sinxos-display.h"


#ifndef CONFIG_INV_BUF_SIZE
#define CONFIG_INV_BUF_SIZE 32 /*Buffer size for invalid areas*/
#endif


struct _sinxos_display_t {

    /*---------------------
     * Resolution
     *--------------------*/

    /** Horizontal resolution.*/
    int32_t hor_res;

    /** Vertical resolution.*/
    int32_t ver_res;

    /** Horizontal resolution of the full / physical display. Set to -1 for fullscreen mode.*/
    int32_t physical_hor_res;

    /** Vertical resolution of the full / physical display. Set to -1 for fullscreen mode.*/
    int32_t physical_ver_res;

    /** Horizontal offset from the full / physical display. Set to 0 for fullscreen mode.*/
    int32_t offset_x;

    /** Vertical offset from the full / physical display. Set to 0 for fullscreen mode.*/
    int32_t offset_y;

    uint32_t dpi;              /** DPI (dot per inch) of the display. Default value is `CONFIG_DPI`.*/

    /*---------------------
     * Buffering
     *--------------------*/
    sinxos_draw_buf_t * buf_1;
    sinxos_draw_buf_t * buf_2;

    /** Internal, used by the library*/
    sinxos_draw_buf_t * buf_act;

    /** MANDATORY: Write the internal buffer (draw_buf) to the display. 'sinxos_display_flush_ready()' has to be
     * called when finished*/
    sinxos_display_flush_cb_t flush_cb;

    /**
     * Used to wait while flushing is ready.
     * It can do any complex logic to wait, including semaphores, mutexes, polling flags, etc.
     * If not set `flushing` flag is used which can be cleared with `sinxos_display_flush_ready()`*/
    sinxos_display_flush_wait_cb_t flush_wait_cb;

    /*1: flushing is in progress. (It can't be a bit field because when it's cleared from IRQ Read-Modify-Write issue might occur)*/
    volatile int flushing;

    /*1: It was the last chunk to flush. (It can't be a bit field because when it's cleared from IRQ Read-Modify-Write issue might occur)*/
    volatile int flushing_last;
    volatile uint32_t last_area         : 1; /*1: the last area is being rendered*/
    volatile uint32_t last_part         : 1; /*1: the last part of the current area is being rendered*/

    sinxos_display_render_mode_t render_mode;
    uint32_t antialiasing : 1;       /**< 1: anti-aliasing is enabled on this display.*/

    /** 1: The current screen rendering is in progress*/
    uint32_t rendering_in_progress : 1;

    sinxos_color_format_t   color_format;

    /** Invalidated (marked to redraw) areas*/
    sinxos_area_t inv_areas[CONFIG_INV_BUF_SIZE];
    uint8_t inv_area_joined[CONFIG_INV_BUF_SIZE];
    uint32_t inv_p;
    int32_t inv_en_cnt;

    /** Double buffer sync areas (redrawn during last refresh) */
    sinxos_ll_t sync_areas;

    sinxos_draw_buf_t _static_buf1; /*Used when user pass in a raw buffer as display draw buffer*/
    sinxos_draw_buf_t _static_buf2;
    /*---------------------
     * Layer
     *--------------------*/
    sinxos_layer_t * layer_head;
    void (*layer_init)(sinxos_display_t * disp, sinxos_layer_t * layer);
    void (*layer_deinit)(sinxos_display_t * disp, sinxos_layer_t * layer);

    /*---------------------
     * Screens
     *--------------------*/

    /** Screens of the display*/
    sinxos_obj_t ** screens;    /**< Array of screen objects.*/
    sinxos_obj_t * act_scr;     /**< Currently active screen on this display*/
    sinxos_obj_t * prev_scr;    /**< Previous screen. Used during screen animations*/
    sinxos_obj_t * scr_to_load; /**< The screen prepared to load in sinxos_screen_load_anim*/
    sinxos_obj_t * bottom_layer;    /**< @see sinxos_display_get_layer_bottom*/
    sinxos_obj_t * top_layer;       /**< @see sinxos_display_get_layer_top*/
    sinxos_obj_t * sys_layer;       /**< @see sinxos_display_get_layer_sys*/
    uint32_t screen_cnt;
    uint8_t draw_prev_over_act  : 1;/** 1: Draw previous screen over active screen*/
    uint8_t del_prev  : 1; /** 1: Automatically delete the previous screen when the screen load animation is ready*/

    /*---------------------
     * Others
     *--------------------*/

    void * driver_data; /**< Custom user data*/

    void * user_data; /**< Custom user data*/

    sinxos_event_list_t event_list;

    uint32_t sw_rotate : 1; /**< 1: use software rotation (slower)*/
    uint32_t rotation  : 2; /**< Element of  @sinxos_display_rotation_t*/

    /**< The theme assigned to the screen*/
    sinxos_theme_t * theme;

    /** A timer which periodically checks the dirty areas and refreshes them*/
    sinxos_timer_t * refr_timer;

    /*Miscellaneous data*/
    uint32_t last_activity_time;        /**< Last time when there was activity on this display*/

    /** The area being refreshed*/
    sinxos_area_t refreshed_area;
};

#ifdef __cplusplus
} /*extern "C"*/
#endif
