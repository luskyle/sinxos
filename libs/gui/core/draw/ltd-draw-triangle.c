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

#include "sinxos/gui/core/draw/ltd-draw-triangle.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/math/math.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/ltd-obj.h"


void ltd_draw_triangle_dsc_init(ltd_draw_triangle_dsc_t * dsc)
{
    memset(dsc, 0, sizeof(ltd_draw_triangle_dsc_t));
    dsc->bg_color = ltd_color_white();
    dsc->bg_grad.stops[0].color = ltd_color_white();
    dsc->bg_grad.stops[1].color = ltd_color_black();
    dsc->bg_grad.stops[1].frac = 0xFF;
    dsc->bg_grad.stops_count = 2;
    dsc->bg_opa = LTD_OPA_COVER;
}

void ltd_draw_triangle(ltd_layer_t * layer, const ltd_draw_triangle_dsc_t * dsc)
{
    ltd_area_t a;
    a.x1 = (int32_t)MIN3(dsc->p[0].x, dsc->p[1].x, dsc->p[2].x);
    a.y1 = (int32_t)MIN3(dsc->p[0].y, dsc->p[1].y, dsc->p[2].y);
    a.x2 = (int32_t)MAX3(dsc->p[0].x, dsc->p[1].x, dsc->p[2].x);
    a.y2 = (int32_t)MAX3(dsc->p[0].y, dsc->p[1].y, dsc->p[2].y);

    ltd_draw_task_t * t = ltd_draw_add_task(layer, &a);

    t->draw_dsc = malloc(sizeof(*dsc));
    memcpy(t->draw_dsc, dsc, sizeof(*dsc));
    t->type = LTD_DRAW_TASK_TYPE_TRIANGLE;

    ltd_draw_finalize_task_creation(layer, t);
}
