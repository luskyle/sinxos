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
#include "sinxos/gui/core/draw/ltd-draw-mask.h"
#include "sinxos/gui/core/ltd-gui-refresh.h"


void ltd_draw_mask_rect_dsc_init(ltd_draw_mask_rect_dsc_t * dsc)
{
    memset(dsc, 0, sizeof(ltd_draw_mask_rect_dsc_t));
}

void ltd_draw_mask_rect(ltd_layer_t * layer, const ltd_draw_mask_rect_dsc_t * dsc)
{
    if(!ltd_color_format_has_alpha(layer->color_format)) {
        LTD_LOG_WARN("Only layers with alpha channel can be masked");
        return;
    }
    ;

    ltd_draw_task_t * t = ltd_draw_add_task(layer, &layer->buf_area);

    t->draw_dsc = malloc(sizeof(*dsc));
    memcpy(t->draw_dsc, dsc, sizeof(*dsc));
    t->type = LTD_DRAW_TASK_TYPE_MASK_RECTANGLE;

    ltd_draw_dsc_base_t * base_dsc = t->draw_dsc;
    base_dsc->layer = layer;

    if(base_dsc->obj && ltd_obj_has_flag(base_dsc->obj, LTD_OBJ_FLAG_SEND_DRAW_TASK_EVENTS)) {
        /*Disable sending GUI_EVENT_DRAW_TASK_ADDED first to avoid triggering recursive
         *event calls due draw task adds in the event*/
        ltd_obj_remove_flag(base_dsc->obj, LTD_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);
        ltd_obj_send_event(dsc->base.obj, GUI_EVENT_DRAW_TASK_ADDED, t);
        ltd_obj_add_flag(base_dsc->obj, LTD_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);
    }

    ltd_draw_finalize_task_creation(layer, t);
    ;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/
