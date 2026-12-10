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

typedef struct {
    sinxos_draw_dsc_base_t base;

    sinxos_color_t color;
    int32_t width;
    sinxos_value_precise_t start_angle;
    sinxos_value_precise_t end_angle;
    sinxos_point_t center;
    uint16_t radius;
    const void * img_src;
    sinxos_opa_t opa;
    uint8_t rounded : 1;
} sinxos_draw_arc_dsc_t;


/**
 * Initialize an arc draw descriptor.
 * @param dsc       pointer to a draw descriptor
 */
void sinxos_draw_arc_dsc_init(sinxos_draw_arc_dsc_t * dsc);

/**
 * Create an arc draw task.
 * @param layer         pointer to a layer
 * @param dsc           pointer to an initialized draw descriptor variable
 */
void sinxos_draw_arc(sinxos_layer_t * layer, const sinxos_draw_arc_dsc_t * dsc);

/**
 * Get an area the should be invalidated when the arcs angle changed between start_angle and end_ange
 * @param x             the x coordinate of the center of the arc
 * @param y             the y coordinate of the center of the arc
 * @param radius        the radius of the arc
 * @param start_angle   the start angle of the arc (0 deg on the bottom, 90 deg on the right)
 * @param end_angle     the end angle of the arc
 * @param w             width of the arc
 * @param rounded       true: the arc is rounded
 * @param area          store the area to invalidate here
 */
void sinxos_draw_arc_get_area(int32_t x, int32_t y, uint16_t radius,  sinxos_value_precise_t start_angle, sinxos_value_precise_t end_angle, int32_t w, bool rounded, sinxos_area_t * area);


#ifdef __cplusplus
} /*extern "C"*/
#endif
