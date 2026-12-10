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
#include "sinxos/gui/core/draw/ltd-draw-rect.h"
#include "sinxos/gui/core/draw/ltd-draw.h"

typedef struct _ltd_draw_triangle_dsc_t{
    ltd_draw_dsc_base_t base;

    ltd_opa_t bg_opa;
    ltd_color_t bg_color;
    ltd_grad_dsc_t bg_grad;

    ltd_point_precise_t p[3];
} ltd_draw_triangle_dsc_t;


/**
 * Initialize a triangle draw descriptor
 * @param dsc       pointer to a draw descriptor
 */
void ltd_draw_triangle_dsc_init(ltd_draw_triangle_dsc_t * draw_dsc);

/**
 * Create a triangle draw task
 * @param layer     pointer to a layer
 * @param dsc       pointer to an initialized `ltd_draw_triangle_dsc_t` variable
 */
void ltd_draw_triangle(ltd_layer_t * layer, const ltd_draw_triangle_dsc_t * draw_dsc);


#ifdef __cplusplus
} /*extern "C"*/
#endif
