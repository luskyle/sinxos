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

#include "sinxos/stdbool.h"
#include "sinxos/math/math.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/sinxos-gui-refresh.h"


void sinxos_draw_line_dsc_init(sinxos_draw_line_dsc_t * dsc)
{
    memset(dsc, 0, sizeof(sinxos_draw_line_dsc_t));
    dsc->width = 1;
    dsc->opa = SINXOS_OPA_COVER;
    dsc->color = sinxos_color_black();
}

void sinxos_draw_line(sinxos_layer_t * layer, const sinxos_draw_line_dsc_t * dsc)
{
    ;
    sinxos_area_t a;
    a.x1 = (int32_t)MIN2(dsc->p1.x, dsc->p2.x) - dsc->width;
    a.x2 = (int32_t)MAX2(dsc->p1.x, dsc->p2.x) + dsc->width;
    a.y1 = (int32_t)MIN2(dsc->p1.y, dsc->p2.y) - dsc->width;
    a.y2 = (int32_t)MAX2(dsc->p1.y, dsc->p2.y) + dsc->width;

    sinxos_draw_task_t * t = sinxos_draw_add_task(layer, &a);

    t->draw_dsc = malloc(sizeof(*dsc));
    memcpy(t->draw_dsc, dsc, sizeof(*dsc));
    t->type = SINXOS_DRAW_TASK_TYPE_LINE;

    sinxos_draw_finalize_task_creation(layer, t);
    ;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/
