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

#include "sinxos/gui/core/draw/ltd-draw.h"
#include "sinxos/gui/core/draw/sw/ltd-draw-sw.h"
#include "sinxos/gui/core/ltd-display-private.h"
#include "sinxos/gui/ltd-gui-global.h"
#include "sinxos/gui/core/ltd-gui-refresh.h"
#include "sinxos/string.h"


#define _draw_info LTD_GLOBAL_DEFAULT()->draw_info

static bool is_independent(ltd_layer_t * layer, ltd_draw_task_t * t_check);

static inline uint32_t get_layer_size_kb(uint32_t size_byte)
{
    return size_byte < 1024 ? 1 : size_byte >> 10;
}

void ltd_draw_init(void)
{
}

void ltd_draw_deinit(void)
{
    ltd_draw_unit_t * u = _draw_info.unit_head;
    while(u) {
        ltd_draw_unit_t * cur_unit = u;
        u = u->next;

        if(cur_unit->delete_cb) cur_unit->delete_cb(cur_unit);
        free(cur_unit);
    }
    _draw_info.unit_head = NULL;
}

void * ltd_draw_create_unit(size_t size)
{
    ltd_draw_unit_t * new_unit = calloc(1, size);

    new_unit->next = _draw_info.unit_head;
    _draw_info.unit_head = new_unit;

    return new_unit;
}

ltd_draw_task_t * ltd_draw_add_task(ltd_layer_t * layer, const ltd_area_t * coords)
{
    ;
    ltd_draw_task_t * new_task = calloc(1, sizeof(ltd_draw_task_t));

    new_task->area = *coords;
    new_task->_real_area = *coords;
    new_task->clip_area = layer->_clip_area;
    new_task->state = LTD_DRAW_TASK_STATE_QUEUED;

    /*Find the tail*/
    if(layer->draw_task_head == NULL) {
        layer->draw_task_head = new_task;
    }
    else {
        ltd_draw_task_t * tail = layer->draw_task_head;
        while(tail->next) tail = tail->next;

        tail->next = new_task;
    }

    ;
    return new_task;
}

void ltd_draw_finalize_task_creation(ltd_layer_t * layer, ltd_draw_task_t * t)
{
    ;
    ltd_draw_dsc_base_t * base_dsc = t->draw_dsc;
    base_dsc->layer = layer;

    ltd_draw_global_info_t * info = &_draw_info;

    /*Send GUI_EVENT_DRAW_TASK_ADDED and dispatch only on the "main" draw_task
     *and not on the draw tasks added in the event.
     *Sending GUI_EVENT_DRAW_TASK_ADDED events might cause recursive event sends and besides
     *dispatching might remove the "main" draw task while it's still being used in the event*/

    if(info->task_running == false) {
        if(base_dsc->obj && ltd_obj_has_flag(base_dsc->obj, LTD_OBJ_FLAG_SEND_DRAW_TASK_EVENTS)) {
            info->task_running = true;
            ltd_obj_send_event(base_dsc->obj, GUI_EVENT_DRAW_TASK_ADDED, t);
            info->task_running = false;
        }

        /*Let the draw units set their preference score*/
        t->preference_score = 100;
        t->preferred_draw_unit_id = 0;
        ltd_draw_unit_t * u = info->unit_head;
        while(u) {
            if(u->evaluate_cb) u->evaluate_cb(u, t);
            u = u->next;
        }

        ltd_draw_dispatch();
    }
    else {
        /*Let the draw units set their preference score*/
        t->preference_score = 100;
        t->preferred_draw_unit_id = 0;
        ltd_draw_unit_t * u = info->unit_head;
        while(u) {
            if(u->evaluate_cb) u->evaluate_cb(u, t);
            u = u->next;
        }
    }
    ;
}

void ltd_draw_dispatch(void)
{
    ;
    bool render_running = false;
    ltd_display_t * disp = ltd_display_get_next(NULL);
    while(disp) {
        ltd_layer_t * layer = disp->layer_head;
        while(layer) {
            if(ltd_draw_dispatch_layer(disp, layer))
                render_running = true;
            layer = layer->next;
        }
        if(!render_running) {
            ltd_draw_dispatch_request();
        }
        disp = ltd_display_get_next(disp);
    }
    ;
}

bool ltd_draw_dispatch_layer(ltd_display_t * disp, ltd_layer_t * layer)
{
    ;
    /*Remove the finished tasks first*/
    ltd_draw_task_t * t_prev = NULL;
    ltd_draw_task_t * t = layer->draw_task_head;
    while(t) {
        ltd_draw_task_t * t_next = t->next;
        if(t->state == LTD_DRAW_TASK_STATE_READY) {
            if(t_prev) t_prev->next = t->next;      /*Remove by it by assigning the next task to the previous*/
            else layer->draw_task_head = t_next;    /*If it was the head, set the next as head*/

            /*If it was layer drawing free the layer too*/
            if(t->type == LTD_DRAW_TASK_TYPE_LAYER) {
                ltd_draw_image_dsc_t * draw_image_dsc = t->draw_dsc;
                ltd_layer_t * layer_drawn = (ltd_layer_t *)draw_image_dsc->src;

                if(layer_drawn->draw_buf) {
                    int32_t h = ltd_area_get_height(&layer_drawn->buf_area);
                    int32_t w = ltd_area_get_width(&layer_drawn->buf_area);
                    uint32_t layer_size_byte = h * ltd_draw_buf_width_to_stride(w, layer_drawn->color_format);

                    _draw_info.used_memory_for_layers_kb -= get_layer_size_kb(layer_size_byte);
                    LTD_LOG_INFO("Layer memory used: %" PRIu32 " kB\n", _draw_info.used_memory_for_layers_kb);
                    ltd_draw_buf_destroy(layer_drawn->draw_buf);
                    layer_drawn->draw_buf = NULL;
                }

                /*Remove the layer from  the display's*/
                if(disp) {
                    ltd_layer_t * l2 = disp->layer_head;
                    while(l2) {
                        if(l2->next == layer_drawn) {
                            l2->next = layer_drawn->next;
                            break;
                        }
                        l2 = l2->next;
                    }

                    if(disp->layer_deinit) disp->layer_deinit(disp, layer_drawn);
                    free(layer_drawn);
                }
            }
            if(t->type == LTD_DRAW_TASK_TYPE_LABEL) {
                ltd_draw_label_dsc_t * draw_label_dsc = t->draw_dsc;
                if(draw_label_dsc->text_local) {
                    free((void *)draw_label_dsc->text);
                    draw_label_dsc->text = NULL;
                }
            }

            free(t->draw_dsc);
            free(t);
        }
        else {
            t_prev = t;
        }
        t = t_next;
    }

    bool render_running = false;

    /*This layer is ready, enable blending its buffer*/
    if(layer->parent && layer->all_tasks_added && layer->draw_task_head == NULL) {
        /*Find a draw task with TYPE_LAYER in the layer where the src is this layer*/
        ltd_draw_task_t * t_src = layer->parent->draw_task_head;
        while(t_src) {
            if(t_src->type == LTD_DRAW_TASK_TYPE_LAYER && t_src->state == LTD_DRAW_TASK_STATE_WAITING) {
                ltd_draw_image_dsc_t * draw_dsc = t_src->draw_dsc;
                if(draw_dsc->src == layer) {
                    t_src->state = LTD_DRAW_TASK_STATE_QUEUED;
                    ltd_draw_dispatch_request();
                    break;
                }
            }
            t_src = t_src->next;
        }
    }
    /*Assign draw tasks to the draw_units*/
    else {
        /*Find a draw unit which is not busy and can take at least one task*/
        /*Let all draw units to pick draw tasks*/
        ltd_draw_unit_t * u = _draw_info.unit_head;
        while(u) {
            int32_t taken_cnt = u->dispatch_cb(u, layer);
            if(taken_cnt >= 0) render_running = true;
            u = u->next;
        }
    }

    ;
    return render_running;
}

void ltd_draw_dispatch_wait_for_request(void)
{
    while(!_draw_info.dispatch_req);
    _draw_info.dispatch_req = 0;
}

void ltd_draw_dispatch_request(void)
{
    _draw_info.dispatch_req = 1;
}

ltd_draw_task_t * ltd_draw_get_next_available_task(ltd_layer_t * layer, ltd_draw_task_t * t_prev, uint8_t draw_unit_id)
{
    ;
    /*If the first task is screen sized, there cannot be independent areas*/
    if(layer->draw_task_head) {
        int32_t hor_res = ltd_display_get_horizontal_resolution(ltd_refresh_get_display());
        int32_t ver_res = ltd_display_get_vertical_resolution(ltd_refresh_get_display());
        ltd_draw_task_t * t = layer->draw_task_head;
        if(t->state != LTD_DRAW_TASK_STATE_QUEUED &&
           t->area.x1 <= 0 && t->area.x2 >= hor_res - 1 &&
           t->area.y1 <= 0 && t->area.y2 >= ver_res - 1) {
            ;
            return NULL;
        }
    }

    ltd_draw_task_t * t = t_prev ? t_prev->next : layer->draw_task_head;
    while(t) {
        /*Find a queued and independent task*/
        if(t->state == LTD_DRAW_TASK_STATE_QUEUED &&
           (t->preferred_draw_unit_id == LTD_DRAW_UNIT_ID_ANY || t->preferred_draw_unit_id == draw_unit_id) &&
           is_independent(layer, t)) {
            ;
            return t;
        }
        t = t->next;
    }

    ;
    return NULL;
}

uint32_t ltd_draw_get_dependent_count(ltd_draw_task_t * t_check)
{
    if(t_check == NULL) return 0;
    if(t_check->next == NULL) return 0;

    ;
    uint32_t cnt = 0;

    ltd_draw_task_t * t = t_check->next;
    while(t) {
        if((t->state == LTD_DRAW_TASK_STATE_QUEUED || t->state == LTD_DRAW_TASK_STATE_WAITING) &&
           _ltd_area_is_on(&t_check->area, &t->area)) {
            cnt++;
        }

        t = t->next;
    }
    ;
    return cnt;
}

ltd_layer_t * ltd_draw_layer_create(ltd_layer_t * parent_layer, ltd_color_format_t color_format, const ltd_area_t * area)
{
    ltd_display_t * disp = ltd_refresh_get_display();
    ltd_layer_t * new_layer = calloc(1, sizeof(ltd_layer_t));
    assert(new_layer);
    if(new_layer == NULL) return NULL;

    new_layer->parent = parent_layer;
    new_layer->_clip_area = *area;
    new_layer->buf_area = *area;
    new_layer->color_format = color_format;

    if(disp->layer_head) {
        ltd_layer_t * tail = disp->layer_head;
        while(tail->next) tail = tail->next;
        tail->next = new_layer;
    }
    else {
        disp->layer_head = new_layer;
    }

    return new_layer;
}

void * ltd_draw_layer_alloc_buf(ltd_layer_t * layer)
{
    /*If the buffer of the layer is already allocated return it*/
    if(layer->draw_buf != NULL) {
        return layer->draw_buf->data;
    }

    /*If the buffer of the layer is not allocated yet, allocate it now*/
    int32_t w = ltd_area_get_width(&layer->buf_area);
    int32_t h = ltd_area_get_height(&layer->buf_area);

    layer->draw_buf = ltd_draw_buf_create(w, h, layer->color_format, 0);

    if(layer->draw_buf == NULL) {
        LTD_LOG_WARN("Allocating layer buffer failed. Try later");
        return NULL;
    }

    if(ltd_color_format_has_alpha(layer->color_format)) {
        ltd_area_t a;
        a.x1 = 0;
        a.y1 = 0;
        a.x2 = w - 1;
        a.y2 = h - 1;
        ltd_draw_buf_clear(layer->draw_buf, &a);
    }

    return layer->draw_buf->data;
}

void * ltd_draw_layer_go_to_xy(ltd_layer_t * layer, int32_t x, int32_t y)
{
    return ltd_draw_buf_goto_xy(layer->draw_buf, x, y);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

/**
 * Check if there are older draw task overlapping the area of `t_check`
 * @param layer      the draw ctx to search in
 * @param t_check       check this task if it overlaps with the older ones
 * @return              true: `t_check` is not overlapping with older tasks so it's independent
 */
static bool is_independent(ltd_layer_t * layer, ltd_draw_task_t * t_check)
{
    ;
    ltd_draw_task_t * t = layer->draw_task_head;

    /*If t_check is outside of the older tasks then it's independent*/
    while(t && t != t_check) {
        if(t->state != LTD_DRAW_TASK_STATE_READY) {
            ltd_area_t a;
            if(_ltd_area_intersect(&a, &t->_real_area, &t_check->_real_area)) {
                ;
                return false;
            }
        }
        t = t->next;
    }
    ;

    return true;
}
