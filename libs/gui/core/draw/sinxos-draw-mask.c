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
#include "sinxos/gui/core/draw/sinxos-draw-mask.h"
#include "sinxos/gui/core/sinxos-gui-refresh.h"


void sinxos_draw_mask_rect_dsc_init(sinxos_draw_mask_rect_dsc_t * dsc)
{
    memset(dsc, 0, sizeof(sinxos_draw_mask_rect_dsc_t));
}

void sinxos_draw_mask_rect(sinxos_layer_t * layer, const sinxos_draw_mask_rect_dsc_t * dsc)
{
    if(!sinxos_color_format_has_alpha(layer->color_format)) {
        SINXOS_LOG_WARN("Only layers with alpha channel can be masked");
        return;
    }
    ;

    sinxos_draw_task_t * t = sinxos_draw_add_task(layer, &layer->buf_area);

    t->draw_dsc = malloc(sizeof(*dsc));
    memcpy(t->draw_dsc, dsc, sizeof(*dsc));
    t->type = SINXOS_DRAW_TASK_TYPE_MASK_RECTANGLE;

    sinxos_draw_dsc_base_t * base_dsc = t->draw_dsc;
    base_dsc->layer = layer;

    if(base_dsc->obj && sinxos_obj_has_flag(base_dsc->obj, SINXOS_OBJ_FLAG_SEND_DRAW_TASK_EVENTS)) {
        /*Disable sending GUI_EVENT_DRAW_TASK_ADDED first to avoid triggering recursive
         *event calls due draw task adds in the event*/
        sinxos_obj_remove_flag(base_dsc->obj, SINXOS_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);
        sinxos_obj_send_event(dsc->base.obj, GUI_EVENT_DRAW_TASK_ADDED, t);
        sinxos_obj_add_flag(base_dsc->obj, SINXOS_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);
    }

    sinxos_draw_finalize_task_creation(layer, t);
    ;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/
