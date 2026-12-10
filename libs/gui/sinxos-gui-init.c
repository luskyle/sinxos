/*************************************************************************************
* 
* LGPL Licence
* 
* Copyright (C) 2024-2029 luzhanhui, BOE. All right reserved.
*
* sinxos-ext-gui is free software: you can redistribute it and/or modify
* it under the terms of the GNU Lesser General Public License as published by 
* the Free Software Foundation, either version 3 of the License, or 
* (at your option) any later version.
*
* This program is distributed in the hope that it will be useful, but
* WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY 
* or FITNESS FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License for 
* more details.
*
* You should have received a copy of the GNU Lesser General Public License along 
* with sinxos-ext-gui. If not, see <https://www.gnu.org/licenses/>.
*
*************************************************************************************/

#include "sinxos/gui/ltd-gui.h"
#include "sinxos/gui/controls/ltd-textarea-private.h"
#include "sinxos/gui/core/draw/ltd-draw.h"
#include "sinxos/gui/core/ltd-display-private.h"
#include "sinxos/gui/ltd-gui-global.h"
#include "sinxos/assert.h"
#include "sinxos/ltd-ll.h"
#include "sinxos/gui/core/ltd-gui-refresh.h"
#include "sinxos/gui/core/font/ft2/ltd-ft2.h"
#include "sinxos/gui/controls/image-decoder/ltd-bin-decoder.h"
#include "sinxos/gui/controls/image-decoder/ltd-bmp-decoder.h"
#include "sinxos/gui/controls/image-decoder/ltd-gif-decoder.h"
#include "sinxos/gui/controls/image-decoder/ltd-jpeg-decoder.h"
#include "sinxos/gui/controls/image-decoder/ltd-png-decoder.h"
#include "sinxos/gui/styles/ltd-theme.h"

#ifdef CONFIG_USE_SDL_DRAW
    #include "sinxos/gui/core/draw/sdl/ltd-draw-sdl.h"
#endif


#define ltd_gui_initialized  LTD_GLOBAL_DEFAULT()->inited
#define ltd_gui_deinit_in_progress  LTD_GLOBAL_DEFAULT()->deinit_in_progress

#ifndef LTD_GUI_INIT_GLOBAL
    #define LTD_GUI_INIT_GLOBAL(__GLOBAL_PTR)    ltd_gui_init_global((ltd_gui_global_t *)(__GLOBAL_PTR))
#endif


static inline void ltd_gui_init_global(ltd_gui_global_t * global)
{
    assert(global);

    if(global == NULL) {
        LTD_LOG_ERROR("ltd_gui_global cannot be null");
        return;
    }

    memset(global, 0, sizeof(ltd_gui_global_t));

    ltd_ll_init(&(global->disp_ll), sizeof(ltd_display_t));
    ltd_ll_init(&(global->indev_ll), sizeof(ltd_indev_t));

    global->style_refresh = true;
    global->layout_count = _LTD_LAYOUT_LAST;
    global->style_last_custom_prop_id = (uint32_t)_LTD_STYLE_LAST_BUILT_IN_PROP;
    global->area_trans_cache.angle_prev = INT32_MIN;
    global->event_last_register_id = GUI_EVENT_LAST;

#if defined(CONFIG_DRAW_SW_SHADOW_CACHE_SIZE) && CONFIG_DRAW_SW_SHADOW_CACHE_SIZE > 0
    global->sw_shadow_cache.cache_size = -1;
    global->sw_shadow_cache.cache_r = -1;
#endif
}

static inline void _ltd_cleanup_devices(ltd_gui_global_t * global)
{
    assert(global);

    if(global) {
        /* cleanup indev and display */
        ltd_ll_clear_custom(&(global->indev_ll), (void (*)(void *)) ltd_indev_delete);
        ltd_ll_clear_custom(&(global->disp_ll), (void (*)(void *)) ltd_display_delete);
    }
}

bool ltd_is_gui_initialized(void)
{
    return ltd_gui_initialized;
}

void ltd_gui_init(void)
{
    /*First initialize Garbage Collection if needed*/
#ifdef LTD_GC_INIT
    LTD_GC_INIT();
#endif

    /*Do nothing if already initialized*/
    if(ltd_gui_initialized) {
        LTD_LOG_WARN("ltd_gui_init: already initialized");
        return;
    }

    LTD_LOG_INFO("begin");

    /*Initialize members of static variable ltd_gui_global */
    LTD_GUI_INIT_GLOBAL(LTD_GLOBAL_DEFAULT());

    _ltd_draw_buf_init_handlers();

#ifdef CONFIG_USE_TEXTAREA
    ltd_span_stack_init();
#endif

#ifdef CONFIG_USE_PROFILER
    ltd_profiler_builtin_config_t profiler_config;
    ltd_profiler_builtin_config_init(&profiler_config);
    ltd_profiler_builtin_init(&profiler_config);
#endif

    _ltd_timer_core_init();

    _ltd_layout_init();

    _ltd_anim_core_init();

    _ltd_group_init();

    ltd_draw_init();

#ifdef CONFIG_USE_OPENCL
    ltd_opencl_init();
#endif

#ifdef CONFIG_USE_SW
    ltd_draw_sw_init();
#endif

#ifdef CONFIG_USE_SDL_DRAW
    ltd_draw_sdl_init();
#endif

    _ltd_obj_style_init();

    /*Initialize the screen refresh system*/
    ltd_refresh_init();

#ifdef CONFIG_USE_SYSMON
    _ltd_sysmon_builtin_init();
#endif

    _ltd_image_decoder_init();
    ltd_bin_decoder_init();

    /*Test if the IDE has UTF-8 encoding*/
    const char * txt = "Á";

    uint8_t * txt_u8 = (uint8_t *)txt;
    if(txt_u8[0] != 0xc3 || txt_u8[1] != 0x81 || txt_u8[2] != 0x00) {
        LTD_LOG_WARN("The strings have no UTF-8 encoding. Non-ASCII characters won't be displayed.");
    }

    uint32_t endianness_test = 0x11223344;
    uint8_t * endianness_test_p = (uint8_t *) &endianness_test;
    bool big_endian = endianness_test_p[0] == 0x11;

#ifdef CONFIG_USE_ASSERT_MEM_INTEGRITY
    LTD_LOG_WARN("Memory integrity checks are enabled via CONFIG_USE_ASSERT_MEM_INTEGRITY which makes sinxos much slower");
#endif

#ifdef CONFIG_USE_ASSERT_OBJ
    LTD_LOG_WARN("Object sanity checks are enabled via CONFIG_USE_ASSERT_OBJ which makes sinxos much slower");
#endif

#ifdef CONFIG_USE_ASSERT_STYLE
    LTD_LOG_WARN("Style sanity checks are enabled that uses more RAM");
#endif

#ifdef CONFIG_USE_LODEPNG
    ltd_lodepng_init();
#endif

#ifdef CONFIG_USE_LIBPNG
    ltd_libpng_init();
#endif

#ifdef CONFIG_USE_LIBJPEG
    ltd_libjpeg_init();
#endif

#ifdef CONFIG_USE_BMP
    ltd_bmp_init();
#endif

    /*Make FFMPEG last because the last converter will be checked first and
     *it's superior to any other */
#ifdef CONFIG_USE_FFMPEG
    ltd_ffmpeg_init();
#endif

#ifdef CONFIG_USE_FREETYPE
    /*Init freetype library*/
#  if CONFIG_FREETYPE_CACHE_SIZE >= 0
    ltd_freetype_init(CONFIG_FREETYPE_CACHE_FT_FACES, CONFIG_FREETYPE_CACHE_FT_SIZES, CONFIG_FREETYPE_CACHE_SIZE);
#  else
    ltd_freetype_init(0, 0, 0);
#  endif

    ltd_font_init(NULL, 22);

#endif

#ifdef CONFIG_USE_TINY_TTF
    ltd_tiny_ttf_init();
#endif

    ltd_gui_initialized = true;

    LTD_LOG_TRACE("finished");
}

void ltd_gui_deinit(void)
{
    /*Do nothing if already deinit*/
    if(!ltd_gui_initialized) {
        LTD_LOG_WARN("ltd_gui_deinit: already deinit!");
        return;
    }

    if(ltd_gui_deinit_in_progress) return;

    ltd_gui_deinit_in_progress = true;

#ifdef CONFIG_USE_SYSMON
    _ltd_sysmon_builtin_deinit();
#endif

    ltd_display_set_default(NULL);

    _ltd_cleanup_devices(LTD_GLOBAL_DEFAULT());

#ifdef CONFIG_USE_TEXTAREA
    ltd_span_stack_deinit();
#endif

#ifdef CONFIG_USE_SW
    ltd_draw_sw_deinit();
#endif

#ifdef CONFIG_USE_FREETYPE
    ltd_freetype_font_delete(ltd_get_default_font());
    ltd_freetype_uninit();
#endif

#ifdef CONFIG_USE_TINY_TTF
    ltd_tiny_ttf_deinit();
#endif

    ltd_theme_default_deinit();

    _ltd_image_decoder_deinit();

    ltd_refresh_deinit();

    _ltd_obj_style_deinit();

#ifdef CONFIG_USE_SW
    ltd_draw_sw_deinit();
#endif

    ltd_draw_deinit();

    _ltd_group_deinit();

    _ltd_anim_core_deinit();

    _ltd_layout_deinit();

    _ltd_timer_core_deinit();

#ifdef CONFIG_USE_PROFILER
    ltd_profiler_builtin_uninit();
#endif

#ifdef CONFIG_USE_OBJ_ID
    ltd_objid_builtin_destroy();
#endif

    ltd_gui_initialized = false;

    LTD_LOG_INFO("ltd_gui_deinit done");

#ifdef CONFIG_USE_LOG
    ltd_log_register_print_cb(NULL);
#endif

}