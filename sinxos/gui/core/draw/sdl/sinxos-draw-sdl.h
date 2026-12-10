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
#include "sinxos/gui/core/misc/cache/sinxos-cache.h"
#include "sinxos/gui/core/sinxos-display.h"

#ifdef CONFIG_USE_SDL_DRAW

typedef struct {
    sinxos_draw_unit_t base_unit;
    sinxos_draw_task_t * task_act;
    uint32_t texture_cache_data_type;
    sinxos_cache_t * texture_cache;
} sinxos_draw_sdl_unit_t;

#if CONFIG_DRAW_SW_SHADOW_CACHE_SIZE
typedef struct {
    uint8_t cache[CONFIG_DRAW_SW_SHADOW_CACHE_SIZE * CONFIG_DRAW_SW_SHADOW_CACHE_SIZE];
    int32_t cache_size;
    int32_t cache_r;
} sinxos_draw_sw_shadow_cache_t;
#endif



void sinxos_draw_sdl_init(void);

void sinxos_draw_sdl_image(sinxos_draw_unit_t * draw_unit, const sinxos_draw_image_dsc_t * draw_dsc,
                                             const sinxos_area_t * coords);

void sinxos_draw_sdl_fill(sinxos_draw_unit_t * draw_unit, const sinxos_draw_fill_dsc_t * dsc, const sinxos_area_t * coords);

void sinxos_draw_sdl_border(sinxos_draw_unit_t * draw_unit, const sinxos_draw_border_dsc_t * dsc, const sinxos_area_t * coords);

void sinxos_draw_sdl_box_shadow(sinxos_draw_unit_t * draw_unit, const sinxos_draw_box_shadow_dsc_t * dsc, const sinxos_area_t * coords);

void sinxos_draw_sdl_label(sinxos_draw_unit_t * draw_unit, const sinxos_draw_label_dsc_t * dsc, const sinxos_area_t * coords);

void sinxos_draw_sdl_arc(sinxos_draw_unit_t * draw_unit, const sinxos_draw_arc_dsc_t * dsc, const sinxos_area_t * coords);

void sinxos_draw_sdl_line(sinxos_draw_unit_t * draw_unit, const sinxos_draw_line_dsc_t * dsc);

void sinxos_draw_sdl_layer(sinxos_draw_unit_t * draw_unit, const sinxos_draw_image_dsc_t * draw_dsc, const sinxos_area_t * coords);

void sinxos_draw_sdl_triangle(sinxos_draw_unit_t * draw_unit, const sinxos_draw_triangle_dsc_t * dsc);

void sinxos_draw_sdl_mask_rect(sinxos_draw_unit_t * draw_unit, const sinxos_draw_mask_rect_dsc_t * dsc, const sinxos_area_t * coords);


#endif /*CONFIG_USE_SDL_DRAW*/

#ifdef __cplusplus
} /*extern "C"*/
#endif
