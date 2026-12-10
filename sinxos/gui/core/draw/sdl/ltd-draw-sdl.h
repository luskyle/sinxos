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
#include "sinxos/gui/core/misc/cache/ltd-cache.h"
#include "sinxos/gui/core/ltd-display.h"

#ifdef CONFIG_USE_SDL_DRAW

typedef struct {
    ltd_draw_unit_t base_unit;
    ltd_draw_task_t * task_act;
    uint32_t texture_cache_data_type;
    ltd_cache_t * texture_cache;
} ltd_draw_sdl_unit_t;

#if CONFIG_DRAW_SW_SHADOW_CACHE_SIZE
typedef struct {
    uint8_t cache[CONFIG_DRAW_SW_SHADOW_CACHE_SIZE * CONFIG_DRAW_SW_SHADOW_CACHE_SIZE];
    int32_t cache_size;
    int32_t cache_r;
} ltd_draw_sw_shadow_cache_t;
#endif



void ltd_draw_sdl_init(void);

void ltd_draw_sdl_image(ltd_draw_unit_t * draw_unit, const ltd_draw_image_dsc_t * draw_dsc,
                                             const ltd_area_t * coords);

void ltd_draw_sdl_fill(ltd_draw_unit_t * draw_unit, const ltd_draw_fill_dsc_t * dsc, const ltd_area_t * coords);

void ltd_draw_sdl_border(ltd_draw_unit_t * draw_unit, const ltd_draw_border_dsc_t * dsc, const ltd_area_t * coords);

void ltd_draw_sdl_box_shadow(ltd_draw_unit_t * draw_unit, const ltd_draw_box_shadow_dsc_t * dsc, const ltd_area_t * coords);

void ltd_draw_sdl_label(ltd_draw_unit_t * draw_unit, const ltd_draw_label_dsc_t * dsc, const ltd_area_t * coords);

void ltd_draw_sdl_arc(ltd_draw_unit_t * draw_unit, const ltd_draw_arc_dsc_t * dsc, const ltd_area_t * coords);

void ltd_draw_sdl_line(ltd_draw_unit_t * draw_unit, const ltd_draw_line_dsc_t * dsc);

void ltd_draw_sdl_layer(ltd_draw_unit_t * draw_unit, const ltd_draw_image_dsc_t * draw_dsc, const ltd_area_t * coords);

void ltd_draw_sdl_triangle(ltd_draw_unit_t * draw_unit, const ltd_draw_triangle_dsc_t * dsc);

void ltd_draw_sdl_mask_rect(ltd_draw_unit_t * draw_unit, const ltd_draw_mask_rect_dsc_t * dsc, const ltd_area_t * coords);


#endif /*CONFIG_USE_SDL_DRAW*/

#ifdef __cplusplus
} /*extern "C"*/
#endif
