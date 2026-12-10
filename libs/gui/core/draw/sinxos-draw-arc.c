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

#include "sinxos/gui/core/draw/sinxos-draw-arc.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/gui/events/sinxos-obj-event.h"

void sinxos_draw_arc_dsc_init(sinxos_draw_arc_dsc_t * dsc)
{
    memset(dsc, 0, sizeof(sinxos_draw_arc_dsc_t));
    dsc->width = 1;
    dsc->opa = SINXOS_OPA_COVER;
    dsc->color = sinxos_color_black();
}

void sinxos_draw_arc(sinxos_layer_t * layer, const sinxos_draw_arc_dsc_t * dsc)
{
    if(dsc->opa <= SINXOS_OPA_MIN) return;
    if(dsc->width == 0) return;
    if(dsc->start_angle == dsc->end_angle) return;

    ;
    sinxos_area_t a;
    a.x1 = dsc->center.x - dsc->radius;
    a.y1 = dsc->center.y - dsc->radius;
    a.x2 = dsc->center.x + dsc->radius - 1;
    a.y2 = dsc->center.y + dsc->radius - 1;
    sinxos_draw_task_t * t = sinxos_draw_add_task(layer, &a);

    t->draw_dsc = malloc(sizeof(*dsc));
    memcpy(t->draw_dsc, dsc, sizeof(*dsc));
    t->type = SINXOS_DRAW_TASK_TYPE_ARC;

    sinxos_draw_finalize_task_creation(layer, t);

    ;
}

void sinxos_draw_arc_get_area(int32_t x, int32_t y, uint16_t radius,  sinxos_value_precise_t start_angle,
                          sinxos_value_precise_t end_angle,
                          int32_t w, bool rounded, sinxos_area_t * area)
{
    int32_t rout = radius;
    int32_t start_angle_int = (int32_t) start_angle;
    int32_t end_angle_int = (int32_t) end_angle;

    /*Special case: full arc invalidation */
    if(end_angle_int == start_angle_int + 360) {
        area->x1 = x - rout;
        area->y1 = y - rout;
        area->x2 = x + rout;
        area->y2 = y + rout;
        return;
    }

    if(start_angle_int > 360) start_angle_int -= 360;
    if(end_angle_int > 360) end_angle_int -= 360;

    int32_t rin = radius - w;
    int32_t extra_area = rounded ? w / 2 + 1 : 0;
    uint8_t start_quarter = start_angle_int / 90;
    uint8_t end_quarter = end_angle_int / 90;

    /*360 deg still counts as quarter 3 (360 / 90 would be 4)*/
    if(start_quarter == 4) start_quarter = 3;
    if(end_quarter == 4) end_quarter = 3;

    if(start_quarter == end_quarter && start_angle_int <= end_angle_int) {
        if(start_quarter == 0) {
            area->y1 = y + ((trigo_sin(start_angle_int) * rin) >> TRIGO_SHIFT) - extra_area;
            area->x2 = x + ((trigo_sin(start_angle_int + 90) * rout) >> TRIGO_SHIFT) + extra_area;

            area->y2 = y + ((trigo_sin(end_angle_int) * rout) >> TRIGO_SHIFT) + extra_area;
            area->x1 = x + ((trigo_sin(end_angle_int + 90) * rin) >> TRIGO_SHIFT) - extra_area;
        }
        else if(start_quarter == 1) {
            area->y2 = y + ((trigo_sin(start_angle_int) * rout) >> TRIGO_SHIFT) + extra_area;
            area->x2 = x + ((trigo_sin(start_angle_int + 90) * rin) >> TRIGO_SHIFT) + extra_area;

            area->y1 = y + ((trigo_sin(end_angle_int) * rin) >> TRIGO_SHIFT) - extra_area;
            area->x1 = x + ((trigo_sin(end_angle_int + 90) * rout) >> TRIGO_SHIFT) - extra_area;
        }
        else if(start_quarter == 2) {
            area->x1 = x + ((trigo_sin(start_angle_int + 90) * rout) >> TRIGO_SHIFT) - extra_area;
            area->y2 = y + ((trigo_sin(start_angle_int) * rin) >> TRIGO_SHIFT) + extra_area;

            area->y1 = y + ((trigo_sin(end_angle_int) * rout) >> TRIGO_SHIFT) - extra_area;
            area->x2 = x + ((trigo_sin(end_angle_int + 90) * rin) >> TRIGO_SHIFT) + extra_area;
        }
        else if(start_quarter == 3) {
            area->x1 = x + ((trigo_sin(start_angle_int + 90) * rin) >> TRIGO_SHIFT) - extra_area;
            area->y1 = y + ((trigo_sin(start_angle_int) * rout) >> TRIGO_SHIFT) - extra_area;

            area->x2 = x + ((trigo_sin(end_angle_int + 90) * rout) >> TRIGO_SHIFT) + extra_area;
            area->y2 = y + ((trigo_sin(end_angle_int) * rin) >> TRIGO_SHIFT) + extra_area;
        }
    }
    else if(start_quarter == 0 && end_quarter == 1) {
        area->x1 = x + ((trigo_sin(end_angle_int + 90) * rout) >> TRIGO_SHIFT) - extra_area;
        area->y1 = y + ((MIN2(trigo_sin(end_angle_int),
                                trigo_sin(start_angle_int))  * rin) >> TRIGO_SHIFT) - extra_area;
        area->x2 = x + ((trigo_sin(start_angle_int + 90) * rout) >> TRIGO_SHIFT) + extra_area;
        area->y2 = y + rout + extra_area;
    }
    else if(start_quarter == 1 && end_quarter == 2) {
        area->x1 = x - rout - extra_area;
        area->y1 = y + ((trigo_sin(end_angle_int) * rout) >> TRIGO_SHIFT) - extra_area;
        area->x2 = x + ((MAX2(trigo_sin(start_angle_int + 90),
                                trigo_sin(end_angle_int + 90)) * rin) >> TRIGO_SHIFT) + extra_area;
        area->y2 = y + ((trigo_sin(start_angle_int) * rout) >> TRIGO_SHIFT) + extra_area;
    }
    else if(start_quarter == 2 && end_quarter == 3) {
        area->x1 = x + ((trigo_sin(start_angle_int + 90) * rout) >> TRIGO_SHIFT) - extra_area;
        area->y1 = y - rout - extra_area;
        area->x2 = x + ((trigo_sin(end_angle_int + 90) * rout) >> TRIGO_SHIFT) + extra_area;
        area->y2 = y + (MAX2(trigo_sin(end_angle_int) * rin,
                               trigo_sin(start_angle_int) * rin) >> TRIGO_SHIFT) + extra_area;
    }
    else if(start_quarter == 3 && end_quarter == 0) {
        area->x1 = x + ((MIN2(trigo_sin(end_angle_int + 90),
                                trigo_sin(start_angle_int + 90)) * rin) >> TRIGO_SHIFT) - extra_area;
        area->y1 = y + ((trigo_sin(start_angle_int) * rout) >> TRIGO_SHIFT) - extra_area;
        area->x2 = x + rout + extra_area;
        area->y2 = y + ((trigo_sin(end_angle_int) * rout) >> TRIGO_SHIFT) + extra_area;

    }
    else {
        area->x1 = x - rout;
        area->y1 = y - rout;
        area->x2 = x + rout;
        area->y2 = y + rout;
    }
}

/**********************
 *   STATIC FUNCTIONS
 **********************/
