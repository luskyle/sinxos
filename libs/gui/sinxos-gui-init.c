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

#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/controls/sinxos-textarea-private.h"
#include "sinxos/gui/core/draw/sinxos-draw.h"
#include "sinxos/gui/core/sinxos-display-private.h"
#include "sinxos/gui/sinxos-gui-global.h"
#include "sinxos/assert.h"
#include "sinxos/sinxos-ll.h"
#include "sinxos/gui/core/sinxos-gui-refresh.h"
#include "sinxos/gui/core/font/ft2/sinxos-ft2.h"
#include "sinxos/gui/controls/image-decoder/sinxos-bin-decoder.h"
#include "sinxos/gui/controls/image-decoder/sinxos-bmp-decoder.h"
#include "sinxos/gui/controls/image-decoder/sinxos-gif-decoder.h"
#include "sinxos/gui/controls/image-decoder/sinxos-jpeg-decoder.h"
#include "sinxos/gui/controls/image-decoder/sinxos-png-decoder.h"
#include "sinxos/gui/styles/sinxos-theme.h"

#ifdef CONFIG_USE_SDL_DRAW
    #include "sinxos/gui/core/draw/sdl/sinxos-draw-sdl.h"
#endif


#define sinxos_gui_initialized  SINXOS_GLOBAL_DEFAULT()->inited
#define sinxos_gui_deinit_in_progress  SINXOS_GLOBAL_DEFAULT()->deinit_in_progress

#ifndef SINXOS_GUI_INIT_GLOBAL
    #define SINXOS_GUI_INIT_GLOBAL(__GLOBAL_PTR)    sinxos_gui_init_global((sinxos_gui_global_t *)(__GLOBAL_PTR))
#endif


static inline void sinxos_gui_init_global(sinxos_gui_global_t * global)
{
    assert(global);

    if(global == NULL) {
        SINXOS_LOG_ERROR("sinxos_gui_global cannot be null");
        return;
    }

    memset(global, 0, sizeof(sinxos_gui_global_t));

    sinxos_ll_init(&(global->disp_ll), sizeof(sinxos_display_t));
    sinxos_ll_init(&(global->indev_ll), sizeof(sinxos_indev_t));

    global->style_refresh = true;
    global->layout_count = _SINXOS_LAYOUT_LAST;
    global->style_last_custom_prop_id = (uint32_t)_SINXOS_STYLE_LAST_BUILT_IN_PROP;
    global->area_trans_cache.angle_prev = INT32_MIN;
    global->event_last_register_id = GUI_EVENT_LAST;

#if defined(CONFIG_DRAW_SW_SHADOW_CACHE_SIZE) && CONFIG_DRAW_SW_SHADOW_CACHE_SIZE > 0
    global->sw_shadow_cache.cache_size = -1;
    global->sw_shadow_cache.cache_r = -1;
#endif
}

static inline void _sinxos_cleanup_devices(sinxos_gui_global_t * global)
{
    assert(global);

    if(global) {
        /* cleanup indev and display */
        sinxos_ll_clear_custom(&(global->indev_ll), (void (*)(void *)) sinxos_indev_delete);
        sinxos_ll_clear_custom(&(global->disp_ll), (void (*)(void *)) sinxos_display_delete);
    }
}

bool sinxos_is_gui_initialized(void)
{
    return sinxos_gui_initialized;
}

void sinxos_gui_init(void)
{
    /*First initialize Garbage Collection if needed*/
#ifdef SINXOS_GC_INIT
    SINXOS_GC_INIT();
#endif

    /*Do nothing if already initialized*/
    if(sinxos_gui_initialized) {
        SINXOS_LOG_WARN("sinxos_gui_init: already initialized");
        return;
    }

    SINXOS_LOG_INFO("begin");

    /*Initialize members of static variable sinxos_gui_global */
    SINXOS_GUI_INIT_GLOBAL(SINXOS_GLOBAL_DEFAULT());

    _sinxos_draw_buf_init_handlers();

#ifdef CONFIG_USE_TEXTAREA
    sinxos_span_stack_init();
#endif

#ifdef CONFIG_USE_PROFILER
    sinxos_profiler_builtin_config_t profiler_config;
    sinxos_profiler_builtin_config_init(&profiler_config);
    sinxos_profiler_builtin_init(&profiler_config);
#endif

    _sinxos_timer_core_init();

    _sinxos_layout_init();

    _sinxos_anim_core_init();

    _sinxos_group_init();

    sinxos_draw_init();

#ifdef CONFIG_USE_OPENCL
    sinxos_opencl_init();
#endif

#ifdef CONFIG_USE_SW
    sinxos_draw_sw_init();
#endif

#ifdef CONFIG_USE_SDL_DRAW
    sinxos_draw_sdl_init();
#endif

    _sinxos_obj_style_init();

    /*Initialize the screen refresh system*/
    sinxos_refresh_init();

#ifdef CONFIG_USE_SYSMON
    _sinxos_sysmon_builtin_init();
#endif

    _sinxos_image_decoder_init();
    sinxos_bin_decoder_init();

    /*Test if the IDE has UTF-8 encoding*/
    const char * txt = "Á";

    uint8_t * txt_u8 = (uint8_t *)txt;
    if(txt_u8[0] != 0xc3 || txt_u8[1] != 0x81 || txt_u8[2] != 0x00) {
        SINXOS_LOG_WARN("The strings have no UTF-8 encoding. Non-ASCII characters won't be displayed.");
    }

    uint32_t endianness_test = 0x11223344;
    uint8_t * endianness_test_p = (uint8_t *) &endianness_test;
    bool big_endian = endianness_test_p[0] == 0x11;

#ifdef CONFIG_USE_ASSERT_MEM_INTEGRITY
    SINXOS_LOG_WARN("Memory integrity checks are enabled via CONFIG_USE_ASSERT_MEM_INTEGRITY which makes sinxos much slower");
#endif

#ifdef CONFIG_USE_ASSERT_OBJ
    SINXOS_LOG_WARN("Object sanity checks are enabled via CONFIG_USE_ASSERT_OBJ which makes sinxos much slower");
#endif

#ifdef CONFIG_USE_ASSERT_STYLE
    SINXOS_LOG_WARN("Style sanity checks are enabled that uses more RAM");
#endif

#ifdef CONFIG_USE_LODEPNG
    sinxos_lodepng_init();
#endif

#ifdef CONFIG_USE_LIBPNG
    sinxos_libpng_init();
#endif

#ifdef CONFIG_USE_LIBJPEG
    sinxos_libjpeg_init();
#endif

#ifdef CONFIG_USE_BMP
    sinxos_bmp_init();
#endif

    /*Make FFMPEG last because the last converter will be checked first and
     *it's superior to any other */
#ifdef CONFIG_USE_FFMPEG
    sinxos_ffmpeg_init();
#endif

#ifdef CONFIG_USE_FREETYPE
    /*Init freetype library*/
#  if CONFIG_FREETYPE_CACHE_SIZE >= 0
    sinxos_freetype_init(CONFIG_FREETYPE_CACHE_FT_FACES, CONFIG_FREETYPE_CACHE_FT_SIZES, CONFIG_FREETYPE_CACHE_SIZE);
#  else
    sinxos_freetype_init(0, 0, 0);
#  endif

    sinxos_font_init(NULL, 22);

#endif

#ifdef CONFIG_USE_TINY_TTF
    sinxos_tiny_ttf_init();
#endif

    sinxos_gui_initialized = true;

    SINXOS_LOG_TRACE("finished");
}

void sinxos_gui_deinit(void)
{
    /*Do nothing if already deinit*/
    if(!sinxos_gui_initialized) {
        SINXOS_LOG_WARN("sinxos_gui_deinit: already deinit!");
        return;
    }

    if(sinxos_gui_deinit_in_progress) return;

    sinxos_gui_deinit_in_progress = true;

#ifdef CONFIG_USE_SYSMON
    _sinxos_sysmon_builtin_deinit();
#endif

    sinxos_display_set_default(NULL);

    _sinxos_cleanup_devices(SINXOS_GLOBAL_DEFAULT());

#ifdef CONFIG_USE_TEXTAREA
    sinxos_span_stack_deinit();
#endif

#ifdef CONFIG_USE_SW
    sinxos_draw_sw_deinit();
#endif

#ifdef CONFIG_USE_FREETYPE
    sinxos_freetype_font_delete(sinxos_get_default_font());
    sinxos_freetype_uninit();
#endif

#ifdef CONFIG_USE_TINY_TTF
    sinxos_tiny_ttf_deinit();
#endif

    sinxos_theme_default_deinit();

    _sinxos_image_decoder_deinit();

    sinxos_refresh_deinit();

    _sinxos_obj_style_deinit();

#ifdef CONFIG_USE_SW
    sinxos_draw_sw_deinit();
#endif

    sinxos_draw_deinit();

    _sinxos_group_deinit();

    _sinxos_anim_core_deinit();

    _sinxos_layout_deinit();

    _sinxos_timer_core_deinit();

#ifdef CONFIG_USE_PROFILER
    sinxos_profiler_builtin_uninit();
#endif

#ifdef CONFIG_USE_OBJ_ID
    sinxos_objid_builtin_destroy();
#endif

    sinxos_gui_initialized = false;

    SINXOS_LOG_INFO("sinxos_gui_deinit done");

#ifdef CONFIG_USE_LOG
    sinxos_log_register_print_cb(NULL);
#endif

}