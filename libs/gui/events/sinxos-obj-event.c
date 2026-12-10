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

#include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/gui/events/sinxos-sdl-event.h"


#define MY_CLASS &sinxos_obj_class


static bool event_send_core(sinxos_event_t * e);
static bool event_is_bubbled(sinxos_event_t * e);


#ifdef CONFIG_USE_LOG
    #define SINXOS_TRACE_EVENT(...) SINXOS_LOG_TRACE(__VA_ARGS__)
#else
    #define SINXOS_TRACE_EVENT(...)
#endif


bool sinxos_obj_send_event(sinxos_obj_t * obj, sinxos_gui_event_code_t event_code, void * param)
{
    if(obj == NULL) return true;

    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_event_t e;
    e.current_target = obj;
    e.original_target = obj;
    e.code = event_code;
    e.user_data = NULL;
    e.param = param;
    e.deleted = 0;
    e.stop_bubbling = 0;
    e.stop_processing = 0;

    _sinxos_event_push(&e);

    /*Send the event*/
    bool res = event_send_core(&e);

    /*Remove this element from the list*/
    _sinxos_event_pop(&e);

    return res;
}

bool sinxos_obj_event_base(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    const sinxos_obj_class_t * base;
    if(class_p == NULL) base = ((sinxos_obj_t *)e->current_target)->class_p;
    else base = class_p->base_class;

    /*Find a base in which call the ancestor's event handler_cb if set*/
    while(base && base->event_cb == NULL) base = base->base_class;

    if(base == NULL) return true;
    if(base->event_cb == NULL) return true;

#ifdef CONFIG_USE_SDL

    // sinxos_sdl_event event = {
    //     .code = GUI_EVENT_TYPE_ANY,
    //     .data1 = NULL
    // };
    // sinxos_sdl_event_send(&event);

    e->user_data = NULL;
    base->event_cb(base, e);
#else
    /*Call the actual event callback*/
    e->user_data = NULL;
    base->event_cb(base, e);
#endif

    bool res = true;
    /*Stop if the object is deleted*/
    if(e->deleted) res = false;

    return res;
}

void sinxos_obj_add_event_cb(sinxos_obj_t * obj, sinxos_event_cb_t event_cb, sinxos_gui_event_code_t filter,
                         void * user_data)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_obj_allocate_spec_attr(obj);

    _sinxos_event_add(&obj->spec_attr->event_list, event_cb, filter, user_data);
}

uint32_t sinxos_obj_get_event_count(sinxos_obj_t * obj)
{
    assert(obj);
    if(obj->spec_attr == NULL) return 0;
    return sinxos_event_get_count(&obj->spec_attr->event_list);
}

sinxos_event_t * sinxos_obj_get_event_dsc(sinxos_obj_t * obj, uint32_t index)
{
    assert(obj);
    if(obj->spec_attr == NULL) return NULL;
    return sinxos_event_get_dsc(&obj->spec_attr->event_list, index);
}

bool sinxos_obj_remove_event(sinxos_obj_t * obj, uint32_t index)
{
    assert(obj);
    if(obj->spec_attr == NULL) return false;
    return sinxos_event_remove(&obj->spec_attr->event_list, index);
}

bool sinxos_obj_remove_event_cb(sinxos_obj_t * obj, sinxos_event_cb_t event_cb)
{
    assert(obj);

    uint32_t event_cnt = sinxos_obj_get_event_count(obj);
    uint32_t i;
    for(i = 0; i < event_cnt; i++) {
        sinxos_event_t * dsc = sinxos_obj_get_event_dsc(obj, i);
        if(dsc->cb == event_cb) {
            sinxos_obj_remove_event(obj, i);
            return true;
        }
    }

    return false;
}

uint32_t sinxos_obj_remove_event_cb_with_user_data(sinxos_obj_t * obj, sinxos_event_cb_t event_cb, void * user_data)
{
    assert(obj);

    uint32_t event_cnt = sinxos_obj_get_event_count(obj);
    uint32_t removed_count = 0;
    int32_t i;

    for(i = event_cnt - 1; i >= 0; i--) {
        sinxos_event_t * dsc = sinxos_obj_get_event_dsc(obj, i);
        if(dsc && dsc->cb == event_cb && dsc->user_data == user_data) {
            sinxos_obj_remove_event(obj, i);
            removed_count ++;
        }
    }

    return removed_count;
}

sinxos_obj_t * sinxos_event_get_current_target_obj(sinxos_event_t * e)
{
    return sinxos_event_get_current_target(e);
}

sinxos_obj_t * sinxos_event_get_target_obj(sinxos_event_t * e)
{
    return sinxos_event_get_target(e);
}

sinxos_indev_t * sinxos_event_get_indev(sinxos_event_t * e)
{

    if(e->code == GUI_EVENT_PRESSED ||
       e->code == GUI_EVENT_PRESSING ||
       e->code == GUI_EVENT_PRESS_LOST ||
       e->code == GUI_EVENT_SHORT_CLICKED ||
       e->code == GUI_EVENT_LONG_PRESSED ||
       e->code == GUI_EVENT_LONG_PRESSED_REPEAT ||
       e->code == GUI_EVENT_CLICKED ||
       e->code == GUI_EVENT_RELEASED ||
       e->code == GUI_EVENT_SCROLL_BEGIN ||
       e->code == GUI_EVENT_SCROLL_END ||
       e->code == GUI_EVENT_SCROLL ||
       e->code == GUI_EVENT_GESTURE ||
       e->code == GUI_EVENT_KEY ||
       e->code == GUI_EVENT_FOCUSED ||
       e->code == GUI_EVENT_DEFOCUSED ||
       e->code == GUI_EVENT_LEAVE) {
        return sinxos_event_get_param(e);
    }
    else {
        SINXOS_LOG_WARN("Not interpreted with this event code");
        return NULL;
    }
}

sinxos_layer_t * sinxos_event_get_layer(sinxos_event_t * e)
{
    if(e->code == GUI_EVENT_DRAW_MAIN ||
       e->code == GUI_EVENT_DRAW_MAIN_BEGIN ||
       e->code == GUI_EVENT_DRAW_MAIN_END ||
       e->code == GUI_EVENT_DRAW_POST ||
       e->code == GUI_EVENT_DRAW_POST_BEGIN ||
       e->code == GUI_EVENT_DRAW_POST_END) {
        return sinxos_event_get_param(e);
    }
    else {
        SINXOS_LOG_WARN("Not interpreted with this event code");
        return NULL;
    }
}

const sinxos_area_t * sinxos_event_get_old_size(sinxos_event_t * e)
{
    if(e->code == GUI_EVENT_SIZE_CHANGED) {
        return sinxos_event_get_param(e);
    }
    else {
        SINXOS_LOG_WARN("Not interpreted with this event code");
        return NULL;
    }
}

uint32_t sinxos_event_get_key(sinxos_event_t * e)
{
    if(e->code == GUI_EVENT_KEY) {
        uint32_t * k = sinxos_event_get_param(e);
        if(k) return *k;
        else return 0;
    }
    else {
        SINXOS_LOG_WARN("Not interpreted with this event code");
        return 0;
    }
}

sinxos_anim_t * sinxos_event_get_scroll_anim(sinxos_event_t * e)
{
    if(e->code == GUI_EVENT_SCROLL_BEGIN) {
        return sinxos_event_get_param(e);
    }
    else {
        SINXOS_LOG_WARN("Not interpreted with this event code");
        return NULL;
    }
}

void sinxos_event_set_ext_draw_size(sinxos_event_t * e, int32_t size)
{
    if(e->code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {
        int32_t * cur_size = sinxos_event_get_param(e);
        *cur_size = MAX2(*cur_size, size);
    }
    else {
        SINXOS_LOG_WARN("Not interpreted with this event code");
    }
}

sinxos_point_t * sinxos_event_get_self_size_info(sinxos_event_t * e)
{
    if(e->code == GUI_EVENT_GET_SELF_SIZE) {
        return sinxos_event_get_param(e);
    }
    else {
        SINXOS_LOG_WARN("Not interpreted with this event code");
        return 0;
    }
}

const sinxos_area_t * sinxos_event_get_cover_area(sinxos_event_t * e)
{
    if(e->code == GUI_EVENT_COVER_CHECK) {
        sinxos_cover_check_info_t * p = sinxos_event_get_param(e);
        return p->area;
    }
    else {
        SINXOS_LOG_WARN("Not interpreted with this event code");
        return NULL;
    }
}

void sinxos_event_set_cover_res(sinxos_event_t * e, sinxos_cover_res_t res)
{
    if(e->code == GUI_EVENT_COVER_CHECK) {
        sinxos_cover_check_info_t * p = sinxos_event_get_param(e);
        if(res > p->res) p->res = res;  /*Save only "stronger" results*/
    }
    else {
        SINXOS_LOG_WARN("Not interpreted with this event code");
    }
}

sinxos_draw_task_t * sinxos_event_get_draw_task(sinxos_event_t * e)
{
    if(e->code == GUI_EVENT_DRAW_TASK_ADDED) {
        return sinxos_event_get_param(e);
    }
    else {
        SINXOS_LOG_WARN("Not interpreted with this event code");
        return NULL;
    }

}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static bool event_send_core(sinxos_event_t * e)
{
    SINXOS_TRACE_EVENT("Sending event %d to %p with %p param", e->code, (void *)e->original_target, e->param);

    /*Call the input device's feedback callback if set*/
    sinxos_indev_t * indev_act = sinxos_indev_active();
    if(indev_act) {
        if(e->stop_processing) return true;
        if(e->deleted) return false;
    }

    sinxos_obj_t * target = e->current_target;
    bool res = true;
    sinxos_event_list_t * list = target->spec_attr ?  &target->spec_attr->event_list : NULL;

    res = sinxos_event_send(list, e, true);
    if(res != true) return res;

    res = sinxos_obj_event_base(NULL, e);
    if(res != true) return res;

    res = sinxos_event_send(list, e, false);
    if(res != true) return res;

    sinxos_obj_t * parent = sinxos_obj_get_parent(e->current_target);
    if(parent && event_is_bubbled(e)) {
        e->current_target = parent;
        res = event_send_core(e);
        if(res != true) return res;
    }

    return res;
}

static bool event_is_bubbled(sinxos_event_t * e)
{
    if(e->stop_bubbling) return false;

    /*Event codes that always bubble*/
    switch(e->code) {
        case GUI_EVENT_CHILD_CREATED:
        case GUI_EVENT_CHILD_DELETED:
            return true;
        default:
            break;
    }

    /*Check other codes only if bubbling is enabled*/
    if(sinxos_obj_has_flag(e->current_target, SINXOS_OBJ_FLAG_EVENT_BUBBLE) == false) return false;

    switch(e->code) {
        case GUI_EVENT_COVER_CHECK:
        case GUI_EVENT_REFR_EXT_DRAW_SIZE:
        case GUI_EVENT_DRAW_MAIN_BEGIN:
        case GUI_EVENT_DRAW_MAIN:
        case GUI_EVENT_DRAW_MAIN_END:
        case GUI_EVENT_DRAW_POST_BEGIN:
        case GUI_EVENT_DRAW_POST:
        case GUI_EVENT_DRAW_POST_END:
        case GUI_EVENT_DRAW_TASK_ADDED:
        case GUI_EVENT_REFRESH:
        case GUI_EVENT_DELETE:
        case GUI_EVENT_CHILD_CREATED:
        case GUI_EVENT_CHILD_DELETED:
        case GUI_EVENT_CHILD_CHANGED:
        case GUI_EVENT_SIZE_CHANGED:
        case GUI_EVENT_STYLE_CHANGED:
        case GUI_EVENT_GET_SELF_SIZE:
            return false;
        default:
            return true;
    }
}
