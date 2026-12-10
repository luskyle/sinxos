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
#include "sinxos/stdbool.h"
#include "sinxos/sinxos-ll.h"
#include "sinxos/log/sinxos-log.h"
#include "sinxos/gui/core/misc/sinxos-gui-types.h"
#include "sinxos/gui/core/draw/sinxos-draw.h"

#include "kernel/core/sinxos-dummy-tick.h"
#include "kernel/core/sinxos-timer.h"

#ifdef CONFIG_USE_SW
#include "sinxos/gui/core/draw/sw/sinxos-draw-sw.h"
#endif

#include "sinxos/gui/core/misc/sinxos-anim.h"
#include "sinxos/gui/core/misc/sinxos-area.h"
#include "sinxos/gui/core/misc/sinxos-color-op.h"
#include "sinxos/gui/core/misc/sinxos-profiler.h"
#include "sinxos/gui/core/misc/sinxos-style.h"
#include "sinxos/gui/core/sinxos-sysmon.h"

#ifdef CONFIG_USE_FONT_COMPRESSED
#include "sinxos/gui/core/font/sinxos-font-fmt-txt.h"
#endif

#include "sinxos/gui/controls/sinxos-layout.h"



#ifdef CONFIG_USE_TEXTAREA
struct _snippet_stack;
#endif

#ifdef CONFIG_USE_FREETYPE
struct _sinxos_freetype_context_t;
#endif

typedef struct _sinxos_global_t {
    bool inited;
    bool deinit_in_progress;     /**< Can be used e.g. in the GUI_EVENT_DELETE to deinit the drivers too */

    sinxos_ll_t disp_ll;
    sinxos_display_t * disp_refresh;
    sinxos_display_t * disp_default;

    sinxos_ll_t style_trans_ll;
    bool style_refresh;
    uint32_t style_custom_table_size;
    uint32_t style_last_custom_prop_id;
    uint8_t * style_custom_prop_flag_lookup_table;

    sinxos_ll_t group_ll;
    sinxos_group_t * group_default;

    sinxos_ll_t indev_ll;
    sinxos_indev_t * indev_active;
    sinxos_obj_t * indev_obj_active;

    uint32_t layout_count;
    sinxos_layout_dsc_t * layout_list;
    bool layout_update_mutex;

    sinxos_area_transform_cache_t area_trans_cache;

    sinxos_event_t * event_header;
    uint32_t event_last_register_id;

    sinxos_anim_state_t anim_state;

    sinxos_draw_buf_handlers_t draw_buf_handlers;

    sinxos_ll_t img_decoder_ll;

#if CONFIG_DEFAULT_CACHE_SIZE > 0
    sinxos_cache_t * img_cache;
#endif

#if CONFIG_DEFAULT_IMAGE_HEADER_CACHE_COUNT > 0
    sinxos_cache_t * img_header_cache;
#endif

    sinxos_draw_global_info_t draw_info;

#if defined(CONFIG_DRAW_SW_SHADOW_CACHE_SIZE) && CONFIG_DRAW_SW_SHADOW_CACHE_SIZE > 0
    sinxos_draw_sw_shadow_cache_t sw_shadow_cache;
#endif

#ifdef CONFIG_SW_COMPLEX
    _sinxos_draw_sw_mask_radius_circle_dsc_arr_t sw_circle_cache;
#endif

    void * theme_default;

#ifdef CONFIG_USE_FS_POSIX
    sinxos_fs_drv_t posix_fs_drv;
#endif

#ifdef CONFIG_USE_FS_FATFS
    sinxos_fs_drv_t fatfs_fs_drv;
#endif

#ifdef CONFIG_USE_FREETYPE
    struct _sinxos_freetype_context_t * ft_context;
#endif

#ifdef CONFIG_USE_TINY_TTF
    sinxos_cache_t * tiny_ttf_cache;
#endif

#ifdef CONFIG_USE_FONT_COMPRESSED
    sinxos_font_fmt_rle_t font_fmt_rle;
#endif

#ifdef CONFIG_USE_TEXTAREA
    struct _snippet_stack * span_snippet_stack;
#endif

#ifdef CONFIG_USE_PROFILER
    sinxos_profiler_builtin_ctx_t profiler_context;
#endif

#ifdef CONFIG_USE_FILE_EXPLORER
    sinxos_style_t fe_list_button_style;
#endif

#ifdef CONFIG_USE_SYSMON
#ifdef CONFIG_USE_PERF_MONITOR
    sinxos_sysmon_backend_data_t sysmon_perf;
#endif

#ifdef CONFIG_USE_MEM_MONITOR
    sinxos_sysmon_backend_data_t sysmon_mem;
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
} sinxos_gui_global_t;


extern sinxos_gui_global_t sinxos_gui_global;
#define SINXOS_GLOBAL_DEFAULT() (&sinxos_gui_global)

#ifdef __cplusplus
} /*extern "C"*/
#endif
