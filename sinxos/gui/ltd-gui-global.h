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


#include "sinxos/gui/ltd-gui.h"
#include "sinxos/stdbool.h"
#include "sinxos/ltd-ll.h"
#include "sinxos/log/ltd-log.h"
#include "sinxos/gui/core/misc/ltd-gui-types.h"
#include "sinxos/gui/core/draw/ltd-draw.h"

#include "kernel/core/ltd-dummy-tick.h"
#include "kernel/core/ltd-timer.h"

#ifdef CONFIG_USE_SW
#include "sinxos/gui/core/draw/sw/ltd-draw-sw.h"
#endif

#include "sinxos/gui/core/misc/ltd-anim.h"
#include "sinxos/gui/core/misc/ltd-area.h"
#include "sinxos/gui/core/misc/ltd-color-op.h"
#include "sinxos/gui/core/misc/ltd-profiler.h"
#include "sinxos/gui/core/misc/ltd-style.h"
#include "sinxos/gui/core/ltd-sysmon.h"

#ifdef CONFIG_USE_FONT_COMPRESSED
#include "sinxos/gui/core/font/ltd-font-fmt-txt.h"
#endif

#include "sinxos/gui/controls/ltd-layout.h"



#ifdef CONFIG_USE_TEXTAREA
struct _snippet_stack;
#endif

#ifdef CONFIG_USE_FREETYPE
struct _ltd_freetype_context_t;
#endif

typedef struct _ltd_global_t {
    bool inited;
    bool deinit_in_progress;     /**< Can be used e.g. in the GUI_EVENT_DELETE to deinit the drivers too */

    ltd_ll_t disp_ll;
    ltd_display_t * disp_refresh;
    ltd_display_t * disp_default;

    ltd_ll_t style_trans_ll;
    bool style_refresh;
    uint32_t style_custom_table_size;
    uint32_t style_last_custom_prop_id;
    uint8_t * style_custom_prop_flag_lookup_table;

    ltd_ll_t group_ll;
    ltd_group_t * group_default;

    ltd_ll_t indev_ll;
    ltd_indev_t * indev_active;
    ltd_obj_t * indev_obj_active;

    uint32_t layout_count;
    ltd_layout_dsc_t * layout_list;
    bool layout_update_mutex;

    ltd_area_transform_cache_t area_trans_cache;

    ltd_event_t * event_header;
    uint32_t event_last_register_id;

    ltd_anim_state_t anim_state;

    ltd_draw_buf_handlers_t draw_buf_handlers;

    ltd_ll_t img_decoder_ll;

#if CONFIG_DEFAULT_CACHE_SIZE > 0
    ltd_cache_t * img_cache;
#endif

#if CONFIG_DEFAULT_IMAGE_HEADER_CACHE_COUNT > 0
    ltd_cache_t * img_header_cache;
#endif

    ltd_draw_global_info_t draw_info;

#if defined(CONFIG_DRAW_SW_SHADOW_CACHE_SIZE) && CONFIG_DRAW_SW_SHADOW_CACHE_SIZE > 0
    ltd_draw_sw_shadow_cache_t sw_shadow_cache;
#endif

#ifdef CONFIG_SW_COMPLEX
    _ltd_draw_sw_mask_radius_circle_dsc_arr_t sw_circle_cache;
#endif

    void * theme_default;

#ifdef CONFIG_USE_FS_POSIX
    ltd_fs_drv_t posix_fs_drv;
#endif

#ifdef CONFIG_USE_FS_FATFS
    ltd_fs_drv_t fatfs_fs_drv;
#endif

#ifdef CONFIG_USE_FREETYPE
    struct _ltd_freetype_context_t * ft_context;
#endif

#ifdef CONFIG_USE_TINY_TTF
    ltd_cache_t * tiny_ttf_cache;
#endif

#ifdef CONFIG_USE_FONT_COMPRESSED
    ltd_font_fmt_rle_t font_fmt_rle;
#endif

#ifdef CONFIG_USE_TEXTAREA
    struct _snippet_stack * span_snippet_stack;
#endif

#ifdef CONFIG_USE_PROFILER
    ltd_profiler_builtin_ctx_t profiler_context;
#endif

#ifdef CONFIG_USE_FILE_EXPLORER
    ltd_style_t fe_list_button_style;
#endif

#ifdef CONFIG_USE_SYSMON
#ifdef CONFIG_USE_PERF_MONITOR
    ltd_sysmon_backend_data_t sysmon_perf;
#endif

#ifdef CONFIG_USE_MEM_MONITOR
    ltd_sysmon_backend_data_t sysmon_mem;
#endif
#endif

#ifdef CONFIG_USE_IME_PINYIN
    size_t ime_cand_len;
#endif

#ifdef CONFIG_USE_OBJ_ID
    void * objid_array;
    uint32_t objid_count;
#endif
    void * user_data;
} ltd_gui_global_t;


extern ltd_gui_global_t ltd_gui_global;
#define LTD_GLOBAL_DEFAULT() (&ltd_gui_global)

#ifdef __cplusplus
} /*extern "C"*/
#endif
