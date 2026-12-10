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
#include "sinxos/gui/core/misc/sinxos-color.h"
#include "sinxos/gui/core/misc/sinxos-area.h"
#include "sinxos/gui/core/misc/sinxos-style.h"
#include "sinxos/gui/core/draw/sinxos-draw.h"

struct _sinxos_draw_line_dsc_t{
    sinxos_draw_dsc_base_t base;

    sinxos_point_precise_t p1;
    sinxos_point_precise_t p2;
    sinxos_color_t color;
    int32_t width;
    int32_t dash_width;
    int32_t dash_gap;
    sinxos_opa_t opa;
    sinxos_blend_mode_t blend_mode  : 2;
    uint8_t round_start : 1;
    uint8_t round_end   : 1;
    uint8_t raw_end     : 1;    /*Do not bother with perpendicular line ending if it's not visible for any reason*/
};


/**
 * Initialize a line draw descriptor
 * @param dsc       pointer to a draw descriptor
 */
void sinxos_draw_line_dsc_init(sinxos_draw_line_dsc_t * dsc);

/**
 * Create a line draw task
 * @param layer     pointer to a layer
 * @param dsc       pointer to an initialized `sinxos_draw_line_dsc_t` variable
 */
void sinxos_draw_line(sinxos_layer_t * layer, const sinxos_draw_line_dsc_t * dsc);


#ifdef __cplusplus
} /*extern "C"*/
#endif
