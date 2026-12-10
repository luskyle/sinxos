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

#include "kernel/core/sinxos-dummy-tick.h"
#include "kernel/core/sinxos-timer.h"
#include "sinxos/math/math.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/sinxos-display-private.h"
#include "sinxos/gui/sinxos-gui-global.h"
#include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/gui/core/sinxos-group.h"
#include "sinxos/gui/core/sinxos-gui-refresh.h"
#include "sinxos/gui/core/misc/sinxos-profiler.h"
#include "sinxos/gui/input/sinxos-indev.h"
#include "sinxos/gui/input/sinxos-indev-scroll.h"
#include "sinxos/gui/sinxos-gui.h"

/*********************
 *      DEFINES
 *********************/
/*Drag threshold in pixels*/
#define SINXOS_INDEV_DEF_SCROLL_LIMIT         10

/*Drag throw slow-down in [%]. Greater value -> faster slow-down*/
#define LV_INDEV_DEF_SCROLL_THROW         10

/*Long press time in milliseconds.
 *Time to send `LV_EVENT_LONG_PRESSSED`)*/
#define LV_INDEV_DEF_LONG_PRESS_TIME      400

/*Repeated trigger period in long press [ms]
 *Time between `GUI_EVENT_LONG_PRESSED_REPEAT*/
#define LV_INDEV_DEF_LONG_PRESS_REP_TIME  100

/*Gesture threshold in pixels*/
#define SINXOS_INDEV_DEF_GESTURE_LIMIT        50

/*Gesture min velocity at release before swipe (pixels)*/
#define LV_INDEV_DEF_GESTURE_MIN_VELOCITY 3

#if LV_INDEV_DEF_SCROLL_THROW <= 0
    #warning "LV_INDEV_DRAG_THROW must be greater than 0"
#endif

#define indev_act SINXOS_GLOBAL_DEFAULT()->indev_active
#define indev_obj_act SINXOS_GLOBAL_DEFAULT()->indev_obj_active
#define indev_ll_head &(SINXOS_GLOBAL_DEFAULT()->indev_ll)

/**********************
 *      TYPEDEFS
 **********************/

/**********************
 *  STATIC PROTOTYPES
 **********************/
static void indev_pointer_proc(sinxos_indev_t * i, sinxos_indev_data_t * data);
static void indev_keypad_proc(sinxos_indev_t * i, sinxos_indev_data_t * data);
static void indev_encoder_proc(sinxos_indev_t * i, sinxos_indev_data_t * data);
static void indev_button_proc(sinxos_indev_t * i, sinxos_indev_data_t * data);
static void indev_proc_press(sinxos_indev_t * indev);
static void indev_proc_release(sinxos_indev_t * indev);
static sinxos_obj_t * pointer_search_obj(sinxos_display_t * disp, sinxos_point_t * p);
static void indev_proc_reset_query_handler(sinxos_indev_t * indev);
static void indev_click_focus(sinxos_indev_t * indev);
static void indev_gesture(sinxos_indev_t * indev);
static bool indev_reset_check(sinxos_indev_t * indev);
static void indev_read_core(sinxos_indev_t * indev, sinxos_indev_data_t * data);
static void indev_reset_core(sinxos_indev_t * indev, sinxos_obj_t * obj);
static bool send_event(sinxos_gui_event_code_t code, void * param);

static void indev_scroll_throw_anim_start(sinxos_indev_t * indev);
static void indev_scroll_throw_anim_cb(void * var, int32_t v);
static void indev_scroll_throw_anim_completed_cb(sinxos_anim_t * anim);
static inline void indev_scroll_throw_anim_reset(sinxos_indev_t * indev)
{
    if(indev) {
        indev->pointer.scroll_throw_vect.x = 0;
        indev->pointer.scroll_throw_vect.y = 0;
        indev->scroll_throw_anim = NULL;
    }
}

/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/
#ifdef CONFIG_USE_LOG
    #define SINXOS_TRACE_INDEV(...) SINXOS_LOG_TRACE(__VA_ARGS__)
#else
    #define SINXOS_TRACE_INDEV(...)
#endif

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

sinxos_indev_t * sinxos_indev_create(void)
{
    sinxos_display_t * disp = sinxos_display_get_default();
    if(disp == NULL) {
        SINXOS_LOG_WARN("no display was created so far");
    }

    sinxos_indev_t * indev = sinxos_ll_ins_head(indev_ll_head);
    assert(indev);
    if(!indev) {
        return NULL;
    }

    memset(indev, 0, sizeof(sinxos_indev_t));
    indev->reset_query  = 1;
    indev->read_timer = sinxos_timer_create(sinxos_indev_read_timer_cb, CONFIG_REFRESH_PERIOD, indev);

    indev->disp                 = sinxos_display_get_default();
    indev->type                 = SINXOS_INDEV_TYPE_NONE;
    indev->mode                 = SINXOS_INDEV_MODE_TIMER;
    indev->scroll_limit         = SINXOS_INDEV_DEF_SCROLL_LIMIT;
    indev->scroll_throw         = LV_INDEV_DEF_SCROLL_THROW;
    indev->long_press_time      = LV_INDEV_DEF_LONG_PRESS_TIME;
    indev->long_press_repeat_time  = LV_INDEV_DEF_LONG_PRESS_REP_TIME;
    indev->gesture_limit        = SINXOS_INDEV_DEF_GESTURE_LIMIT;
    indev->gesture_min_velocity = LV_INDEV_DEF_GESTURE_MIN_VELOCITY;
    return indev;
}

void sinxos_indev_delete(sinxos_indev_t * indev)
{
    assert(indev);

    sinxos_indev_send_event(indev, GUI_EVENT_DELETE, NULL);
    sinxos_event_remove_all(&(indev->event_list));

    /*Clean up the read timer first*/
    if(indev->read_timer) sinxos_timer_delete(indev->read_timer);

    /*Remove the input device from the list*/
    sinxos_ll_remove(indev_ll_head, indev);
    /*Free the memory of the input device*/
    free(indev);
}

sinxos_indev_t * sinxos_indev_get_next(sinxos_indev_t * indev)
{
    if(indev == NULL)
        return sinxos_ll_get_head(indev_ll_head);
    else
        return sinxos_ll_get_next(indev_ll_head, indev);
}

void indev_read_core(sinxos_indev_t * indev, sinxos_indev_data_t * data)
{
    ;
    memset(data, 0, sizeof(sinxos_indev_data_t));

    /* For touchpad sometimes users don't set the last pressed coordinate on release.
     * So be sure a coordinates are initialized to the last point */
    if(indev->type == SINXOS_INDEV_TYPE_POINTER) {
        data->point.x = indev->pointer.last_raw_point.x;
        data->point.y = indev->pointer.last_raw_point.y;
    }
    /*Similarly set at least the last key in case of the user doesn't set it on release*/
    else if(indev->type == SINXOS_INDEV_TYPE_KEYPAD) {
        data->key = indev->keypad.last_key;
    }
    /*For compatibility assume that used button was enter (encoder push)*/
    else if(indev->type == SINXOS_INDEV_TYPE_ENCODER) {
        data->key = SINXOS_KEY_ENTER;
    }

    if(indev->read_cb) {
        SINXOS_TRACE_INDEV("calling indev_read_cb");
        indev->read_cb(indev, data);
    }
    else {
        SINXOS_LOG_WARN("indev_read_cb is not registered");
    }
    ;
}

void sinxos_indev_read_timer_cb(sinxos_timer_t * timer)
{
    sinxos_indev_read(timer->user_data);
}

void sinxos_indev_read(sinxos_indev_t * indev_p)
{
    if(!indev_p) return;

    SINXOS_TRACE_INDEV("begin");

    indev_act = indev_p;

    /*Read and process all indevs*/
    if(indev_p->disp == NULL) return; /*Not assigned to any displays*/

    /*Handle reset query before processing the point*/
    indev_proc_reset_query_handler(indev_p);

    if(indev_p->disabled ||
       indev_p->disp->prev_scr != NULL) return; /*Input disabled or screen animation active*/

    bool continue_reading;
    sinxos_indev_data_t data;

    do {
        /*Read the data*/
        indev_read_core(indev_p, &data);
        continue_reading = indev_p->mode != SINXOS_INDEV_MODE_EVENT && data.continue_reading;

        /*The active object might be deleted even in the read function*/
        indev_proc_reset_query_handler(indev_p);
        indev_obj_act = NULL;

        indev_p->state = data.state;

        /*Save the last activity time*/
        if(indev_p->state == SINXOS_INDEV_STATE_PRESSED) {
            indev_p->disp->last_activity_time = sinxos_tick_get();
        }
        else if(indev_p->type == SINXOS_INDEV_TYPE_ENCODER && data.enc_diff) {
            indev_p->disp->last_activity_time = sinxos_tick_get();
        }

        if(indev_p->type == SINXOS_INDEV_TYPE_POINTER) {
            indev_pointer_proc(indev_p, &data);
        }
        else if(indev_p->type == SINXOS_INDEV_TYPE_KEYPAD) {
            indev_keypad_proc(indev_p, &data);
        }
        else if(indev_p->type == SINXOS_INDEV_TYPE_ENCODER) {
            indev_encoder_proc(indev_p, &data);
        }
        else if(indev_p->type == SINXOS_INDEV_TYPE_BUTTON) {
            indev_button_proc(indev_p, &data);
        }
        /*Handle reset query if it happened in during processing*/
        indev_proc_reset_query_handler(indev_p);
    } while(continue_reading);

    /*End of indev processing, so no act indev*/
    indev_act     = NULL;
    indev_obj_act = NULL;

    SINXOS_TRACE_INDEV("finished");
    ;
}

void sinxos_indev_enable(sinxos_indev_t * indev, bool en)
{
    uint8_t enable = en ? 0 : 1;

    if(indev) {
        indev->disabled = enable;
    }
    else {
        sinxos_indev_t * i = sinxos_indev_get_next(NULL);
        while(i) {
            i->disabled = enable;
            i = sinxos_indev_get_next(i);
        }
    }
}

sinxos_indev_t * sinxos_indev_active(void)
{
    return indev_act;
}

void sinxos_indev_set_type(sinxos_indev_t * indev, sinxos_indev_type_t indev_type)
{
    if(indev == NULL) return;

    indev->type = indev_type;
    indev->reset_query = 1;
}

void sinxos_indev_set_read_cb(sinxos_indev_t * indev, sinxos_indev_read_cb_t read_cb)
{
    if(indev == NULL) return;

    indev->read_cb = read_cb;
}

void sinxos_indev_set_user_data(sinxos_indev_t * indev, void * user_data)
{
    if(indev == NULL) return;
    indev->user_data = user_data;
}

void sinxos_indev_set_driver_data(sinxos_indev_t * indev, void * driver_data)
{
    if(indev == NULL) return;
    indev->driver_data = driver_data;
}

sinxos_indev_read_cb_t sinxos_indev_get_read_cb(sinxos_indev_t * indev)
{
    if(!indev) {
        SINXOS_LOG_WARN("sinxos_indev_get_read_cb: indev was NULL");
        return NULL;
    }

    return indev->read_cb;
}

sinxos_indev_type_t sinxos_indev_get_type(const sinxos_indev_t * indev)
{
    if(indev == NULL) return SINXOS_INDEV_TYPE_NONE;

    return indev->type;
}

sinxos_indev_state_t sinxos_indev_get_state(const sinxos_indev_t * indev)
{
    if(indev == NULL) return SINXOS_INDEV_STATE_RELEASED;

    return indev->state;
}

sinxos_group_t * sinxos_indev_get_group(const sinxos_indev_t * indev)
{
    if(indev == NULL) return NULL;

    return indev->group;
}

sinxos_display_t * sinxos_indev_get_display(const sinxos_indev_t * indev)
{
    if(indev == NULL) return NULL;

    return indev->disp;
}

void sinxos_indev_set_display(sinxos_indev_t * indev, sinxos_display_t * disp)
{
    if(indev == NULL) return;

    indev->disp = disp;
}

void * sinxos_indev_get_user_data(const sinxos_indev_t * indev)
{
    if(indev == NULL) return NULL;
    return indev->user_data;
}

void * sinxos_indev_get_driver_data(const sinxos_indev_t * indev)
{
    if(indev == NULL) return NULL;

    return indev->driver_data;
}

void sinxos_indev_reset(sinxos_indev_t * indev, sinxos_obj_t * obj)
{
    if(indev) {
        indev_reset_core(indev, obj);
    }
    else {
        sinxos_indev_t * i = sinxos_indev_get_next(NULL);
        while(i) {
            indev_reset_core(i, obj);
            i = sinxos_indev_get_next(i);
        }
        indev_obj_act = NULL;
    }
}

void sinxos_indev_reset_long_press(sinxos_indev_t * indev)
{
    indev->long_pr_sent         = 0;
    indev->longpr_rep_timestamp = sinxos_tick_get();
    indev->pr_timestamp         = sinxos_tick_get();
}

void sinxos_indev_set_cursor(sinxos_indev_t * indev, sinxos_obj_t * cur_obj)
{
    if(indev->type != SINXOS_INDEV_TYPE_POINTER) return;

    indev->cursor = cur_obj;
    sinxos_obj_set_parent(indev->cursor, sinxos_display_get_layer_sys(indev->disp));
    sinxos_obj_set_pos(indev->cursor, indev->pointer.act_point.x, indev->pointer.act_point.y);
    sinxos_obj_remove_flag(indev->cursor, SINXOS_OBJ_FLAG_CLICKABLE);
    sinxos_obj_add_flag(indev->cursor, SINXOS_OBJ_FLAG_IGNORE_LAYOUT | SINXOS_OBJ_FLAG_FLOATING);
}

void sinxos_indev_set_group(sinxos_indev_t * indev, sinxos_group_t * group)
{
    if(indev->type == SINXOS_INDEV_TYPE_KEYPAD || indev->type == SINXOS_INDEV_TYPE_ENCODER) {
        indev->group = group;
    }
}

void sinxos_indev_set_button_points(sinxos_indev_t * indev, const sinxos_point_t points[])
{
    if(indev->type == SINXOS_INDEV_TYPE_BUTTON) {
        indev->btn_points = points;
    }
}

void sinxos_indev_get_point(const sinxos_indev_t * indev, sinxos_point_t * point)
{
    if(indev == NULL) {
        point->x = 0;
        point->y = 0;
        return;
    }
    if(indev->type != SINXOS_INDEV_TYPE_POINTER && indev->type != SINXOS_INDEV_TYPE_BUTTON) {
        point->x = -1;
        point->y = -1;
    }
    else {
        point->x = indev->pointer.act_point.x;
        point->y = indev->pointer.act_point.y;
    }
}

sinxos_dir_t sinxos_indev_get_gesture_dir(const sinxos_indev_t * indev)
{
    return indev->pointer.gesture_dir;
}

uint32_t sinxos_indev_get_key(const sinxos_indev_t * indev)
{
    if(indev->type != SINXOS_INDEV_TYPE_KEYPAD)
        return 0;
    else
        return indev->keypad.last_key;
}

sinxos_dir_t sinxos_indev_get_scroll_dir(const sinxos_indev_t * indev)
{
    if(indev == NULL) return false;
    if(indev->type != SINXOS_INDEV_TYPE_POINTER && indev->type != SINXOS_INDEV_TYPE_BUTTON) return false;
    return indev->pointer.scroll_dir;
}

sinxos_obj_t * sinxos_indev_get_scroll_obj(const sinxos_indev_t * indev)
{
    if(indev == NULL) return NULL;
    if(indev->type != SINXOS_INDEV_TYPE_POINTER && indev->type != SINXOS_INDEV_TYPE_BUTTON) return NULL;
    return indev->pointer.scroll_obj;
}

void sinxos_indev_get_vect(const sinxos_indev_t * indev, sinxos_point_t * point)
{
    point->x = 0;
    point->y = 0;

    if(indev == NULL) return;

    if(indev->type == SINXOS_INDEV_TYPE_POINTER || indev->type == SINXOS_INDEV_TYPE_BUTTON) {
        point->x = indev->pointer.vect.x;
        point->y = indev->pointer.vect.y;
    }
}

void sinxos_indev_wait_release(sinxos_indev_t * indev)
{
    if(indev == NULL)return;
    indev->wait_until_release = 1;
}

sinxos_obj_t * sinxos_indev_get_active_obj(void)
{
    return indev_obj_act;
}

sinxos_timer_t * sinxos_indev_get_read_timer(sinxos_indev_t * indev)
{
    if(!indev) {
        SINXOS_LOG_WARN("sinxos_indev_get_read_timer: indev was NULL");
        return NULL;
    }

    return indev->read_timer;
}

sinxos_indev_mode_t sinxos_indev_get_mode(sinxos_indev_t * indev)
{
    if(indev) return indev->mode;
    return SINXOS_INDEV_MODE_NONE;
}

void sinxos_indev_set_mode(sinxos_indev_t * indev, sinxos_indev_mode_t mode)
{
    if(!indev || indev->mode == mode)
        return;

    indev->mode = mode;
    if(indev->read_timer) {
        if(mode == SINXOS_INDEV_MODE_EVENT) {
            sinxos_timer_pause(indev->read_timer);
        }
        else if(mode == SINXOS_INDEV_MODE_TIMER) {
            /* use default timer mode*/
            sinxos_timer_set_cb(indev->read_timer, sinxos_indev_read_timer_cb);
            sinxos_timer_resume(indev->read_timer);
        }
    }
}

sinxos_obj_t * sinxos_indev_search_obj(sinxos_obj_t * obj, sinxos_point_t * point)
{
    sinxos_obj_t * found_p = NULL;

    /*If this obj is hidden the children are hidden too so return immediately*/
    if(sinxos_obj_has_flag(obj, SINXOS_OBJ_FLAG_HIDDEN)) return NULL;

    sinxos_point_t p_trans = *point;
    sinxos_obj_transform_point(obj, &p_trans, false, true);

    bool hit_test_ok = sinxos_obj_hit_test(obj, &p_trans);

    /*If the point is on this object check its children too*/
    sinxos_area_t obj_coords = obj->coords;
    if(sinxos_obj_has_flag(obj, SINXOS_OBJ_FLAG_OVERFLOW_VISIBLE)) {
        int32_t ext_draw_size = _sinxos_obj_get_ext_draw_size(obj);
        sinxos_area_increase(&obj_coords, ext_draw_size, ext_draw_size);
    }
    if(_sinxos_area_is_point_on(&obj_coords, &p_trans, 0)) {
        int32_t i;
        uint32_t child_cnt = sinxos_obj_get_child_count(obj);

        /*If a child matches use it*/
        for(i = child_cnt - 1; i >= 0; i--) {
            sinxos_obj_t * child = obj->spec_attr->children[i];
            found_p = sinxos_indev_search_obj(child, &p_trans);
            if(found_p) return found_p;
        }
    }

    /*If not return earlier for a clicked child and this obj's hittest was ok use it
     *else return NULL*/
    if(hit_test_ok) return obj;
    else return NULL;
}

void sinxos_indev_add_event_cb(sinxos_indev_t * indev, sinxos_event_cb_t event_cb, sinxos_gui_event_code_t filter, void * user_data)
{
    assert(indev);

    _sinxos_event_add(&indev->event_list, event_cb, filter, user_data);
}

uint32_t sinxos_indev_get_event_count(sinxos_indev_t * indev)
{
    assert(indev);
    return sinxos_event_get_count(&indev->event_list);
}

sinxos_event_t * sinxos_indev_get_event_dsc(sinxos_indev_t * indev, uint32_t index)
{
    assert(indev);
    return sinxos_event_get_dsc(&indev->event_list, index);
}

bool sinxos_indev_remove_event(sinxos_indev_t * indev, uint32_t index)
{
    assert(indev);

    return sinxos_event_remove(&indev->event_list, index);
}

uint32_t sinxos_indev_remove_event_cb_with_user_data(sinxos_indev_t * indev, sinxos_event_cb_t event_cb, void * user_data)
{
    assert(indev);

    uint32_t event_cnt = sinxos_indev_get_event_count(indev);
    uint32_t removed_count = 0;
    int32_t i;

    for(i = event_cnt - 1; i >= 0; i--) {
        sinxos_event_t * dsc = sinxos_indev_get_event_dsc(indev, i);
        if(dsc && dsc->cb == event_cb && dsc->user_data == user_data) {
            sinxos_indev_remove_event(indev, i);
            removed_count ++;
        }
    }

    return removed_count;
}

bool sinxos_indev_send_event(sinxos_indev_t * indev, sinxos_gui_event_code_t code, void * param)
{

    sinxos_event_t e;
    memset(&e, 0, sizeof(e));
    e.code = code;
    e.current_target = indev;
    e.original_target = indev;
    e.param = param;
    bool res;
    res = sinxos_event_send(&indev->event_list, &e, true);
    if(res != true) return res;

    res = sinxos_event_send(&indev->event_list, &e, false);
    if(res != true) return res;

    return res;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

/**
 * Process a new point from SINXOS_INDEV_TYPE_POINTER input device
 * @param i pointer to an input device
 * @param data pointer to the data read from the input device
 */
static void indev_pointer_proc(sinxos_indev_t * i, sinxos_indev_data_t * data)
{
    sinxos_display_t * disp = i->disp;
    /*Save the raw points so they can be used again in indev_read_core*/
    i->pointer.last_raw_point.x = data->point.x;
    i->pointer.last_raw_point.y = data->point.y;

    if(disp->rotation == SINXOS_DISPLAY_ROTATION_180 || disp->rotation == SINXOS_DISPLAY_ROTATION_270) {
        data->point.x = disp->hor_res - data->point.x - 1;
        data->point.y = disp->ver_res - data->point.y - 1;
    }
    if(disp->rotation == SINXOS_DISPLAY_ROTATION_90 || disp->rotation == SINXOS_DISPLAY_ROTATION_270) {
        int32_t tmp = data->point.y;
        data->point.y = data->point.x;
        data->point.x = disp->ver_res - tmp - 1;
    }

    /*Simple sanity check*/
    if(data->point.x < 0) {
        SINXOS_LOG_WARN("X is %d which is smaller than zero", (int)data->point.x);
    }
    if(data->point.x >= sinxos_display_get_horizontal_resolution(i->disp)) {
        SINXOS_LOG_WARN("X is %d which is greater than hor. res", (int)data->point.x);
    }
    if(data->point.y < 0) {
        SINXOS_LOG_WARN("Y is %d which is smaller than zero", (int)data->point.y);
    }
    if(data->point.y >= sinxos_display_get_vertical_resolution(i->disp)) {
        SINXOS_LOG_WARN("Y is %d which is greater than ver. res", (int)data->point.y);
    }

    /*Move the cursor if set and moved*/
    if(i->cursor != NULL &&
       (i->pointer.last_point.x != data->point.x || i->pointer.last_point.y != data->point.y)) {
        sinxos_obj_set_pos(i->cursor, data->point.x, data->point.y);
    }

    i->pointer.act_point.x = data->point.x;
    i->pointer.act_point.y = data->point.y;

    if(i->state == SINXOS_INDEV_STATE_PRESSED) {
        indev_proc_press(i);
    }
    else {
        indev_proc_release(i);
    }

    i->pointer.last_point.x = i->pointer.act_point.x;
    i->pointer.last_point.y = i->pointer.act_point.y;
}

/**
 * Process a new point from SINXOS_INDEV_TYPE_KEYPAD input device
 * @param i pointer to an input device
 * @param data pointer to the data read from the input device
 */
static void indev_keypad_proc(sinxos_indev_t * i, sinxos_indev_data_t * data)
{
    if(data->state == SINXOS_INDEV_STATE_PRESSED && i->wait_until_release) return;

    if(i->wait_until_release) {
        i->wait_until_release      = 0;
        i->pr_timestamp            = 0;
        i->long_pr_sent            = 0;
        i->keypad.last_state = SINXOS_INDEV_STATE_RELEASED; /*To skip the processing of release*/
    }

    sinxos_group_t * g = i->group;
    if(g == NULL) return;

    indev_obj_act = sinxos_group_get_focused(g);
    if(indev_obj_act == NULL) return;

    bool dis = sinxos_obj_has_state(indev_obj_act, SINXOS_STATE_DISABLED);

    /*Save the last key to compare it with the current latter on RELEASE*/
    uint32_t prev_key = i->keypad.last_key;

    /*Save the last key.
     *It must be done here else `sinxos_indev_get_key` will return the last key in events*/
    i->keypad.last_key = data->key;

    /*Save the previous state so we can detect state changes below and also set the last state now
     *so if any event handler on the way returns `false` the last state is remembered
     *for the next time*/
    uint32_t prev_state             = i->keypad.last_state;
    i->keypad.last_state = data->state;

    /*Key press happened*/
    if(data->state == SINXOS_INDEV_STATE_PRESSED && prev_state == SINXOS_INDEV_STATE_RELEASED) {
        SINXOS_LOG_INFO("%" PRIu32 " key is pressed", data->key);
        i->pr_timestamp = sinxos_tick_get();

        /*Move the focus on NEXT*/
        if(data->key == SINXOS_KEY_NEXT) {
            sinxos_group_set_editing(g, false); /*Editing is not used by KEYPAD is be sure it is disabled*/
            sinxos_group_focus_next(g);
            if(indev_reset_check(i)) return;
        }
        /*Move the focus on PREV*/
        else if(data->key == SINXOS_KEY_PREV) {
            sinxos_group_set_editing(g, false); /*Editing is not used by KEYPAD is be sure it is disabled*/
            sinxos_group_focus_prev(g);
            if(indev_reset_check(i)) return;
        }
        else if(!dis) {
            /*Simulate a press on the object if ENTER was pressed*/
            if(data->key == SINXOS_KEY_ENTER) {
                /*Send the ENTER as a normal KEY*/
                sinxos_group_send_data(g, SINXOS_KEY_ENTER);
                if(indev_reset_check(i)) return;

                if(send_event(GUI_EVENT_PRESSED, indev_act) == false) return;

            }
            else if(data->key == SINXOS_KEY_ESC) {
                /*Send the ESC as a normal KEY*/
                sinxos_group_send_data(g, SINXOS_KEY_ESC);
                if(indev_reset_check(i)) return;

                if(send_event(GUI_EVENT_CANCEL, indev_act) == false) return;
            }
            /*Just send other keys to the object (e.g. 'A' or `LV_GROUP_KEY_RIGHT`)*/
            else {
                sinxos_group_send_data(g, data->key);
                if(indev_reset_check(i)) return;
            }
        }
    }
    /*Pressing*/
    else if(!dis && data->state == SINXOS_INDEV_STATE_PRESSED && prev_state == SINXOS_INDEV_STATE_PRESSED) {

        if(data->key == SINXOS_KEY_ENTER) {
            if(send_event(GUI_EVENT_PRESSING, indev_act) == false) return;
        }

        /*Long press time has elapsed?*/
        if(i->long_pr_sent == 0 && sinxos_tick_elaps(i->pr_timestamp) > i->long_press_time) {
            i->long_pr_sent = 1;
            if(data->key == SINXOS_KEY_ENTER) {
                i->longpr_rep_timestamp = sinxos_tick_get();

                if(send_event(GUI_EVENT_LONG_PRESSED, indev_act) == false) return;
            }
        }
        /*Long press repeated time has elapsed?*/
        else if(i->long_pr_sent != 0 &&
                sinxos_tick_elaps(i->longpr_rep_timestamp) > i->long_press_repeat_time) {

            i->longpr_rep_timestamp = sinxos_tick_get();

            /*Send LONG_PRESS_REP on ENTER*/
            if(data->key == SINXOS_KEY_ENTER) {
                if(send_event(GUI_EVENT_LONG_PRESSED_REPEAT, indev_act) == false) return;
            }
            /*Move the focus on NEXT again*/
            else if(data->key == SINXOS_KEY_NEXT) {
                sinxos_group_set_editing(g, false); /*Editing is not used by KEYPAD is be sure it is disabled*/
                sinxos_group_focus_next(g);
                if(indev_reset_check(i)) return;
            }
            /*Move the focus on PREV again*/
            else if(data->key == SINXOS_KEY_PREV) {
                sinxos_group_set_editing(g, false); /*Editing is not used by KEYPAD is be sure it is disabled*/
                sinxos_group_focus_prev(g);
                if(indev_reset_check(i)) return;
            }
            /*Just send other keys again to the object (e.g. 'A' or `LV_GROUP_KEY_RIGHT)*/
            else {
                sinxos_group_send_data(g, data->key);
                if(indev_reset_check(i)) return;
            }
        }
    }
    /*Release happened*/
    else if(!dis && data->state == SINXOS_INDEV_STATE_RELEASED && prev_state == SINXOS_INDEV_STATE_PRESSED) {
        SINXOS_LOG_INFO("%" PRIu32 " key is released", data->key);
        /*The user might clear the key when it was released. Always release the pressed key*/
        data->key = prev_key;
        if(data->key == SINXOS_KEY_ENTER) {

            if(send_event(GUI_EVENT_RELEASED, indev_act) == false) return;

            if(i->long_pr_sent == 0) {
                if(send_event(GUI_EVENT_SHORT_CLICKED, indev_act) == false) return;
            }

            if(send_event(GUI_EVENT_CLICKED, indev_act) == false) return;

        }
        i->pr_timestamp = 0;
        i->long_pr_sent = 0;
    }
    indev_obj_act = NULL;
}

/**
 * Process a new point from SINXOS_INDEV_TYPE_ENCODER input device
 * @param i pointer to an input device
 * @param data pointer to the data read from the input device
 */
static void indev_encoder_proc(sinxos_indev_t * i, sinxos_indev_data_t * data)
{
    if(data->state == SINXOS_INDEV_STATE_PRESSED && i->wait_until_release) return;

    if(i->wait_until_release) {
        i->wait_until_release      = 0;
        i->pr_timestamp            = 0;
        i->long_pr_sent            = 0;
        i->keypad.last_state = SINXOS_INDEV_STATE_RELEASED; /*To skip the processing of release*/
    }

    /*Save the last keys before anything else.
     *They need to be already saved if the function returns for any reason*/
    sinxos_indev_state_t last_state     = i->keypad.last_state;
    i->keypad.last_state = data->state;
    i->keypad.last_key   = data->key;

    sinxos_group_t * g = i->group;
    if(g == NULL) return;

    indev_obj_act = sinxos_group_get_focused(g);
    if(indev_obj_act == NULL) return;

    /*Process the steps they are valid only with released button*/
    if(data->state != SINXOS_INDEV_STATE_RELEASED) {
        data->enc_diff = 0;
    }

    const bool is_disabled = sinxos_obj_has_state(indev_obj_act, SINXOS_STATE_DISABLED);

    /*Button press happened*/
    if(data->state == SINXOS_INDEV_STATE_PRESSED && last_state == SINXOS_INDEV_STATE_RELEASED) {
        SINXOS_LOG_INFO("pressed");

        i->pr_timestamp = sinxos_tick_get();

        if(data->key == SINXOS_KEY_ENTER) {
            bool editable_or_scrollable = sinxos_obj_is_editable(indev_obj_act) ||
                                          sinxos_obj_has_flag(indev_obj_act, SINXOS_OBJ_FLAG_SCROLLABLE);
            if(sinxos_group_get_editing(g) == true || editable_or_scrollable == false) {

                if(!is_disabled) {
                    if(send_event(GUI_EVENT_PRESSED, indev_act) == false) return;
                }
            }
        }
        else if(data->key == SINXOS_KEY_LEFT) {
            /*emulate encoder left*/
            data->enc_diff--;
        }
        else if(data->key == SINXOS_KEY_RIGHT) {
            /*emulate encoder right*/
            data->enc_diff++;
        }
        else if(data->key == SINXOS_KEY_ESC) {
            /*Send the ESC as a normal KEY*/
            sinxos_group_send_data(g, SINXOS_KEY_ESC);
            if(indev_reset_check(i)) return;

            if(!is_disabled) {
                if(send_event(GUI_EVENT_CANCEL, indev_act) == false) return;
            }
        }
        /*Just send other keys to the object (e.g. 'A' or `LV_GROUP_KEY_RIGHT`)*/
        else {
            sinxos_group_send_data(g, data->key);
            if(indev_reset_check(i)) return;
        }
    }
    /*Pressing*/
    else if(data->state == SINXOS_INDEV_STATE_PRESSED && last_state == SINXOS_INDEV_STATE_PRESSED) {
        /*Long press*/
        if(i->long_pr_sent == 0 && sinxos_tick_elaps(i->pr_timestamp) > i->long_press_time) {

            i->long_pr_sent = 1;
            i->longpr_rep_timestamp = sinxos_tick_get();

            if(data->key == SINXOS_KEY_ENTER) {
                bool editable_or_scrollable = sinxos_obj_is_editable(indev_obj_act) ||
                                              sinxos_obj_has_flag(indev_obj_act, SINXOS_OBJ_FLAG_SCROLLABLE);

                /*On enter long press toggle edit mode.*/
                if(editable_or_scrollable) {
                    /*Don't leave edit mode if there is only one object (nowhere to navigate)*/
                    if(sinxos_group_get_obj_count(g) > 1) {
                        SINXOS_LOG_INFO("toggling edit mode");
                        sinxos_group_set_editing(g, sinxos_group_get_editing(g) ? false : true); /*Toggle edit mode on long press*/
                        sinxos_obj_remove_state(indev_obj_act, SINXOS_STATE_PRESSED);    /*Remove the pressed state manually*/
                    }
                }
                /*If not editable then just send a long press event*/
                else {
                    if(!is_disabled) {
                        if(send_event(GUI_EVENT_LONG_PRESSED, indev_act) == false) return;
                    }
                }
            }

            i->long_pr_sent = 1;
        }
        /*Long press repeated time has elapsed?*/
        else if(i->long_pr_sent != 0 && sinxos_tick_elaps(i->longpr_rep_timestamp) > i->long_press_repeat_time) {

            i->longpr_rep_timestamp = sinxos_tick_get();

            if(data->key == SINXOS_KEY_ENTER) {
                if(!is_disabled) {
                    if(send_event(GUI_EVENT_LONG_PRESSED_REPEAT, indev_act) == false) return;
                }
            }
            else if(data->key == SINXOS_KEY_LEFT) {
                /*emulate encoder left*/
                data->enc_diff--;
            }
            else if(data->key == SINXOS_KEY_RIGHT) {
                /*emulate encoder right*/
                data->enc_diff++;
            }
            else {
                sinxos_group_send_data(g, data->key);
                if(indev_reset_check(i)) return;
            }

        }

    }
    /*Release happened*/
    else if(data->state == SINXOS_INDEV_STATE_RELEASED && last_state == SINXOS_INDEV_STATE_PRESSED) {
        SINXOS_LOG_INFO("released");

        if(data->key == SINXOS_KEY_ENTER) {
            bool editable_or_scrollable = sinxos_obj_is_editable(indev_obj_act) ||
                                          sinxos_obj_has_flag(indev_obj_act, SINXOS_OBJ_FLAG_SCROLLABLE);

            /*The button was released on a non-editable object. Just send enter*/
            if(editable_or_scrollable == false) {
                if(!is_disabled) {
                    if(send_event(GUI_EVENT_RELEASED, indev_act) == false) return;
                }

                if(i->long_pr_sent == 0 && !is_disabled) {
                    if(send_event(GUI_EVENT_SHORT_CLICKED, indev_act) == false) return;
                }

                if(!is_disabled) {
                    if(send_event(GUI_EVENT_CLICKED, indev_act) == false) return;
                }

            }
            /*An object is being edited and the button is released.*/
            else if(sinxos_group_get_editing(g)) {
                /*Ignore long pressed enter release because it comes from mode switch*/
                if(!i->long_pr_sent || sinxos_group_get_obj_count(g) <= 1) {
                    if(!is_disabled) {
                        if(send_event(GUI_EVENT_RELEASED, indev_act) == false) return;
                        if(send_event(GUI_EVENT_SHORT_CLICKED, indev_act) == false) return;
                        if(send_event(GUI_EVENT_CLICKED, indev_act) == false) return;
                    }

                    sinxos_group_send_data(g, SINXOS_KEY_ENTER);
                    if(indev_reset_check(i)) return;
                }
                else {
                    sinxos_obj_remove_state(indev_obj_act, SINXOS_STATE_PRESSED);    /*Remove the pressed state manually*/
                }
            }
            /*If the focused object is editable and now in navigate mode then on enter switch edit
               mode*/
            else if(!i->long_pr_sent) {
                SINXOS_LOG_INFO("entering edit mode");
                sinxos_group_set_editing(g, true); /*Set edit mode*/
            }
        }

        i->pr_timestamp = 0;
        i->long_pr_sent = 0;
    }
    indev_obj_act = NULL;

    /*if encoder steps or simulated steps via left/right keys*/
    if(data->enc_diff != 0) {
        /*In edit mode send LEFT/RIGHT keys*/
        if(sinxos_group_get_editing(g)) {
            SINXOS_LOG_INFO("rotated by %+d (edit)", data->enc_diff);
            int32_t s;
            if(data->enc_diff < 0) {
                for(s = 0; s < -data->enc_diff; s++) {
                    sinxos_group_send_data(g, SINXOS_KEY_LEFT);
                    if(indev_reset_check(i)) return;
                }
            }
            else if(data->enc_diff > 0) {
                for(s = 0; s < data->enc_diff; s++) {
                    sinxos_group_send_data(g, SINXOS_KEY_RIGHT);
                    if(indev_reset_check(i)) return;
                }
            }
        }
        /*In navigate mode focus on the next/prev objects*/
        else {
            SINXOS_LOG_INFO("rotated by %+d (nav)", data->enc_diff);
            int32_t s;
            if(data->enc_diff < 0) {
                for(s = 0; s < -data->enc_diff; s++) {
                    sinxos_group_focus_prev(g);
                    if(indev_reset_check(i)) return;
                }
            }
            else if(data->enc_diff > 0) {
                for(s = 0; s < data->enc_diff; s++) {
                    sinxos_group_focus_next(g);
                    if(indev_reset_check(i)) return;
                }
            }
        }
    }
}

/**
 * Process new points from an input device. indev->state.pressed has to be set
 * @param indev pointer to an input device state
 * @param x x coordinate of the next point
 * @param y y coordinate of the next point
 */
static void indev_button_proc(sinxos_indev_t * i, sinxos_indev_data_t * data)
{
    /*Die gracefully if i->btn_points is NULL*/
    if(i->btn_points == NULL) {
        SINXOS_LOG_WARN("btn_points is NULL");
        return;
    }

    int32_t x = i->btn_points[data->btn_id].x;
    int32_t y = i->btn_points[data->btn_id].y;

    if(SINXOS_INDEV_STATE_RELEASED != data->state) {
        if(data->state == SINXOS_INDEV_STATE_PRESSED) {
            SINXOS_LOG_INFO("button %" PRIu32 " is pressed (x:%d y:%d)", data->btn_id, (int)x, (int)y);
        }
        else {
            SINXOS_LOG_INFO("button %" PRIu32 " is released (x:%d y:%d)", data->btn_id, (int)x, (int)y);
        }
    }

    /*If a new point comes always make a release*/
    if(data->state == SINXOS_INDEV_STATE_PRESSED) {
        if(i->pointer.last_point.x != x ||
           i->pointer.last_point.y != y) {
            indev_proc_release(i);
        }
    }

    if(indev_reset_check(i)) return;

    /*Save the new points*/
    i->pointer.act_point.x = x;
    i->pointer.act_point.y = y;

    if(data->state == SINXOS_INDEV_STATE_PRESSED) indev_proc_press(i);
    else indev_proc_release(i);

    if(indev_reset_check(i)) return;

    i->pointer.last_point.x = i->pointer.act_point.x;
    i->pointer.last_point.y = i->pointer.act_point.y;
}

/**
 * Process the pressed state of SINXOS_INDEV_TYPE_POINTER input devices
 * @param indev pointer to an input device 'proc'
 */
static void indev_proc_press(sinxos_indev_t * indev)
{
    SINXOS_LOG_INFO("pressed at x:%d y:%d", (int)indev->pointer.act_point.x,
                (int)indev->pointer.act_point.y);
    indev_obj_act = indev->pointer.act_obj;

    if(indev->wait_until_release != 0) return;

    sinxos_display_t * disp = indev_act->disp;
    bool new_obj_searched = false;

    /*If there is no last object then search*/
    if(indev_obj_act == NULL) {
        indev_obj_act = pointer_search_obj(disp, &indev->pointer.act_point);
        new_obj_searched = true;
    }
    /*If there is an active object it's not scrolled and not protected also search*/
    else if(indev->pointer.scroll_obj == NULL &&
            sinxos_obj_has_flag(indev_obj_act, SINXOS_OBJ_FLAG_PRESS_LOCK) == false) {
        indev_obj_act = pointer_search_obj(disp, &indev->pointer.act_point);
        new_obj_searched = true;
    }

    /*The last object might have scroll throw. Stop it manually*/
    if(new_obj_searched && indev->pointer.last_obj) {

        /*Attempt to stop scroll throw animation firstly*/
        if(!indev->scroll_throw_anim || !sinxos_anim_delete(indev, indev_scroll_throw_anim_cb)) {
            indev_scroll_throw_anim_reset(indev);
        }

        _sinxos_indev_scroll_throw_handler(indev);
        if(indev_reset_check(indev)) return;
    }

    /*If a new object was found reset some variables and send a pressed event handler*/
    if(indev_obj_act != indev->pointer.act_obj) {
        indev->pointer.last_point.x = indev->pointer.act_point.x;
        indev->pointer.last_point.y = indev->pointer.act_point.y;

        /*If a new object found the previous was lost, so send a PRESS_LOST event*/
        if(indev->pointer.act_obj != NULL) {
            /*Save the obj because in special cases `act_obj` can change in the event */
            sinxos_obj_t * last_obj = indev->pointer.act_obj;

            sinxos_obj_send_event(last_obj, GUI_EVENT_PRESS_LOST, indev_act);
            if(indev_reset_check(indev)) return;

            /*Do nothing until release and a new press*/
            sinxos_indev_reset(indev, NULL);
            sinxos_indev_wait_release(indev);
            return;
        }

        indev->pointer.act_obj  = indev_obj_act; /*Save the pressed object*/
        indev->pointer.last_obj = indev_obj_act;

        if(indev_obj_act != NULL) {

            /*Save the time when the obj pressed to count long press time.*/
            indev->pr_timestamp                 = sinxos_tick_get();
            indev->long_pr_sent                 = 0;
            indev->pointer.scroll_sum.x     = 0;
            indev->pointer.scroll_sum.y     = 0;
            indev->pointer.scroll_dir = SINXOS_DIR_NONE;
            indev->pointer.gesture_dir = SINXOS_DIR_NONE;
            indev->pointer.gesture_sent   = 0;
            indev->pointer.gesture_sum.x  = 0;
            indev->pointer.gesture_sum.y  = 0;
            indev->pointer.vect.x         = 0;
            indev->pointer.vect.y         = 0;

            const bool is_disabled = sinxos_obj_has_state(indev_obj_act, SINXOS_STATE_DISABLED);
            if(!is_disabled) {
                if(send_event(GUI_EVENT_PRESSED, indev_act) == false) return;
            }

            if(indev_act->wait_until_release) return;

            /*Handle focus*/
            indev_click_focus(indev_act);
            if(indev_reset_check(indev)) return;

        }
    }

    /*Calculate the vector and apply a low pass filter: new value = 0.5 * old_value + 0.5 * new_value*/
    indev->pointer.vect.x = indev->pointer.act_point.x - indev->pointer.last_point.x;
    indev->pointer.vect.y = indev->pointer.act_point.y - indev->pointer.last_point.y;

    indev->pointer.scroll_throw_vect.x = (indev->pointer.scroll_throw_vect.x + indev->pointer.vect.x) / 2;
    indev->pointer.scroll_throw_vect.y = (indev->pointer.scroll_throw_vect.y + indev->pointer.vect.y) / 2;

    indev->pointer.scroll_throw_vect_ori = indev->pointer.scroll_throw_vect;

    if(indev_obj_act) {
        const bool is_disabled = sinxos_obj_has_state(indev_obj_act, SINXOS_STATE_DISABLED);

        if(!is_disabled) {
            if(send_event(GUI_EVENT_PRESSING, indev_act) == false) return;
        }

        if(indev_act->wait_until_release) return;

        _sinxos_indev_scroll_handler(indev);
        if(indev_reset_check(indev)) return;
        indev_gesture(indev);
        if(indev_reset_check(indev)) return;

        if(indev->mode == SINXOS_INDEV_MODE_EVENT && indev->read_timer && sinxos_timer_get_paused(indev->read_timer)) {
            sinxos_timer_resume(indev->read_timer);
        }

        /*If there is no scrolling then check for long press time*/
        if(indev->pointer.scroll_obj == NULL && indev->long_pr_sent == 0) {
            /*Send a long press event if enough time elapsed*/
            if(sinxos_tick_elaps(indev->pr_timestamp) > indev_act->long_press_time) {
                if(!is_disabled) {
                    if(send_event(GUI_EVENT_LONG_PRESSED, indev_act) == false) return;
                }
                /*Mark it to do not send the event again*/
                indev->long_pr_sent = 1;

                /*Save the long press time stamp for the long press repeat handler*/
                indev->longpr_rep_timestamp = sinxos_tick_get();
            }
        }

        if(indev->pointer.scroll_obj == NULL && indev->long_pr_sent == 1) {
            if(sinxos_tick_elaps(indev->longpr_rep_timestamp) > indev_act->long_press_repeat_time) {
                if(!is_disabled) {
                    if(send_event(GUI_EVENT_LONG_PRESSED_REPEAT, indev_act) == false) return;
                }
                indev->longpr_rep_timestamp = sinxos_tick_get();
            }
        }
    }
}

/**
 * Process the released state of SINXOS_INDEV_TYPE_POINTER input devices
 * @param proc pointer to an input device 'proc'
 */
static void indev_proc_release(sinxos_indev_t * indev)
{
    if(indev->wait_until_release) {
        sinxos_obj_send_event(indev->pointer.act_obj, GUI_EVENT_PRESS_LOST, indev_act);
        if(indev_reset_check(indev)) return;

        indev->pointer.act_obj  = NULL;
        indev->pointer.last_obj = NULL;
        indev->pr_timestamp           = 0;
        indev->longpr_rep_timestamp   = 0;
        indev->wait_until_release     = 0;
    }
    indev_obj_act = indev->pointer.act_obj;
    sinxos_obj_t * scroll_obj = indev->pointer.scroll_obj;

    if(indev->mode == SINXOS_INDEV_MODE_EVENT && indev->read_timer && !sinxos_timer_get_paused(indev->read_timer)) {
        sinxos_timer_pause(indev->read_timer);
    }

    if(indev_obj_act) {
        SINXOS_LOG_INFO("released");

        const bool is_disabled = sinxos_obj_has_state(indev_obj_act, SINXOS_STATE_DISABLED);

        if(!is_disabled) {
            if(send_event(GUI_EVENT_RELEASED, indev_act) == false) return;
        }

        if(!is_disabled) {
            if(scroll_obj == NULL) {
                if(indev->long_pr_sent == 0) {
                    if(send_event(GUI_EVENT_SHORT_CLICKED, indev_act) == false) return;
                }
                if(send_event(GUI_EVENT_CLICKED, indev_act) == false) return;
            }
            else {
                if(send_event(GUI_EVENT_SCROLL_THROW_BEGIN, indev_act) == false) return;
            }
        }
        indev->pointer.act_obj = NULL;
        indev->pr_timestamp          = 0;
        indev->longpr_rep_timestamp  = 0;

        /*Get the transformed vector with this object*/
        if(scroll_obj) {
            int16_t angle = 0;
            int16_t scale_x = 256;
            int16_t scale_y = 256;
            sinxos_point_t pivot = { 0, 0 };
            sinxos_obj_t * parent = scroll_obj;
            while(parent) {
                angle += sinxos_obj_get_style_transform_rotation(parent, 0);
                int32_t zoom_act_x = sinxos_obj_get_style_transform_scale_x_safe(parent, 0);
                int32_t zoom_act_y = sinxos_obj_get_style_transform_scale_y_safe(parent, 0);
                scale_x = (scale_x * zoom_act_x) >> 8;
                scale_y = (scale_x * zoom_act_y) >> 8;
                parent = sinxos_obj_get_parent(parent);
            }

            if(angle != 0 || scale_y != SINXOS_SCALE_NONE || scale_x != SINXOS_SCALE_NONE) {
                angle = -angle;
                scale_x = (256 * 256) / scale_x;
                scale_y = (256 * 256) / scale_y;
                sinxos_point_transform(&indev->pointer.scroll_throw_vect, angle, scale_x, scale_y, &pivot, false);
                sinxos_point_transform(&indev->pointer.scroll_throw_vect_ori, angle, scale_x, scale_y, &pivot, false);
            }
        }

    }

    if(scroll_obj) {
        if(!indev->scroll_throw_anim) {
            indev_scroll_throw_anim_start(indev);
        }

        if(indev_reset_check(indev)) return;
    }
}

static sinxos_obj_t * pointer_search_obj(sinxos_display_t * disp, sinxos_point_t * p)
{
    indev_obj_act = sinxos_indev_search_obj(sinxos_display_get_layer_sys(disp), p);
    if(indev_obj_act) return indev_obj_act;

    indev_obj_act = sinxos_indev_search_obj(sinxos_display_get_layer_top(disp), p);
    if(indev_obj_act) return indev_obj_act;

    /* Search the object in the active screen */
    indev_obj_act = sinxos_indev_search_obj(sinxos_display_get_screen_active(disp), p);
    if(indev_obj_act) return indev_obj_act;

    indev_obj_act = sinxos_indev_search_obj(sinxos_display_get_layer_bottom(disp), p);
    return indev_obj_act;
}

/**
 * Process a new point from SINXOS_INDEV_TYPE_BUTTON input device
 * @param i pointer to an input device
 * @param data pointer to the data read from the input device
 * Reset input device if a reset query has been sent to it
 * @param indev pointer to an input device
 */
static void indev_proc_reset_query_handler(sinxos_indev_t * indev)
{
    if(indev->reset_query) {
        indev->pointer.act_obj           = NULL;
        indev->pointer.last_obj          = NULL;
        indev->pointer.scroll_obj          = NULL;
        indev->long_pr_sent                    = 0;
        indev->pr_timestamp                    = 0;
        indev->longpr_rep_timestamp            = 0;
        indev->pointer.scroll_sum.x        = 0;
        indev->pointer.scroll_sum.y        = 0;
        indev->pointer.scroll_dir = SINXOS_DIR_NONE;
        indev->pointer.scroll_throw_vect.x = 0;
        indev->pointer.scroll_throw_vect.y = 0;
        indev->pointer.gesture_sum.x     = 0;
        indev->pointer.gesture_sum.y     = 0;
        indev->reset_query                     = 0;
        indev_obj_act                               = NULL;
    }
}

/**
 * Handle focus/defocus on click for POINTER input devices
 * @param proc pointer to the state of the indev
 */
static void indev_click_focus(sinxos_indev_t * indev)
{
    /*Handle click focus*/
    if(sinxos_obj_has_flag(indev_obj_act, SINXOS_OBJ_FLAG_CLICK_FOCUSABLE) == false) {
        return;
    }

    sinxos_group_t * g_act = sinxos_obj_get_group(indev_obj_act);
    sinxos_group_t * g_prev = indev->pointer.last_pressed ? sinxos_obj_get_group(indev->pointer.last_pressed) : NULL;

    /*If both the last and act. obj. are in the same group (or have no group)*/
    if(g_act == g_prev) {
        /*The objects are in a group*/
        if(g_act) {
            sinxos_group_focus_obj(indev_obj_act);
            if(indev_reset_check(indev)) return;
        }
        /*The object are not in group*/
        else {
            if(indev->pointer.last_pressed != indev_obj_act) {
                sinxos_obj_send_event(indev->pointer.last_pressed, GUI_EVENT_DEFOCUSED, indev_act);
                if(indev_reset_check(indev)) return;

                sinxos_obj_send_event(indev_obj_act, GUI_EVENT_FOCUSED, indev_act);
                if(indev_reset_check(indev)) return;
            }
        }
    }
    /*The object are not in the same group (in different groups or one has no group)*/
    else {
        /*If the prev. obj. is not in a group then defocus it.*/
        if(g_prev == NULL && indev->pointer.last_pressed) {
            sinxos_obj_send_event(indev->pointer.last_pressed, GUI_EVENT_DEFOCUSED, indev_act);
            if(indev_reset_check(indev)) return;
        }
        /*Focus on a non-group object*/
        else {
            if(indev->pointer.last_pressed) {
                /*If the prev. object also wasn't in a group defocus it*/
                if(g_prev == NULL) {
                    sinxos_obj_send_event(indev->pointer.last_pressed, GUI_EVENT_DEFOCUSED, indev_act);
                    if(indev_reset_check(indev)) return;
                }
                /*If the prev. object also was in a group at least "LEAVE" it instead of defocus*/
                else {
                    sinxos_obj_send_event(indev->pointer.last_pressed, GUI_EVENT_LEAVE, indev_act);
                    if(indev_reset_check(indev)) return;
                }
            }
        }

        /*Focus to the act. in its group*/
        if(g_act) {
            sinxos_group_focus_obj(indev_obj_act);
            if(indev_reset_check(indev)) return;
        }
        else {
            sinxos_obj_send_event(indev_obj_act, GUI_EVENT_FOCUSED, indev_act);
            if(indev_reset_check(indev)) return;
        }
    }
    indev->pointer.last_pressed = indev_obj_act;
}

/**
* Handle the gesture of indev_proc_p->pointer.act_obj
* @param indev pointer to an input device state
*/
void indev_gesture(sinxos_indev_t * indev)
{
    if(indev->pointer.scroll_obj) return;
    if(indev->pointer.gesture_sent) return;

    sinxos_obj_t * gesture_obj = indev->pointer.act_obj;

    /*If gesture parent is active check recursively the gesture attribute*/
    while(gesture_obj && sinxos_obj_has_flag(gesture_obj, SINXOS_OBJ_FLAG_GESTURE_BUBBLE)) {
        gesture_obj = sinxos_obj_get_parent(gesture_obj);
    }

    if(gesture_obj == NULL) return;

    if((SINXOS_ABS(indev->pointer.vect.x) < indev_act->gesture_min_velocity) &&
       (SINXOS_ABS(indev->pointer.vect.y) < indev_act->gesture_min_velocity)) {
        indev->pointer.gesture_sum.x = 0;
        indev->pointer.gesture_sum.y = 0;
    }

    /*Count the movement by gesture*/
    indev->pointer.gesture_sum.x += indev->pointer.vect.x;
    indev->pointer.gesture_sum.y += indev->pointer.vect.y;

    if((SINXOS_ABS(indev->pointer.gesture_sum.x) > indev_act->gesture_limit) ||
       (SINXOS_ABS(indev->pointer.gesture_sum.y) > indev_act->gesture_limit)) {

        indev->pointer.gesture_sent = 1;

        if(SINXOS_ABS(indev->pointer.gesture_sum.x) > SINXOS_ABS(indev->pointer.gesture_sum.y)) {
            if(indev->pointer.gesture_sum.x > 0)
                indev->pointer.gesture_dir = SINXOS_DIR_RIGHT;
            else
                indev->pointer.gesture_dir = SINXOS_DIR_LEFT;
        }
        else {
            if(indev->pointer.gesture_sum.y > 0)
                indev->pointer.gesture_dir = SINXOS_DIR_BOTTOM;
            else
                indev->pointer.gesture_dir = SINXOS_DIR_TOP;
        }

        sinxos_obj_send_event(gesture_obj, GUI_EVENT_GESTURE, indev_act);
        if(indev_reset_check(indev)) return;

        sinxos_indev_send_event(indev_act, GUI_EVENT_LONG_PRESSED, gesture_obj);
        if(indev_reset_check(indev_act)) return;
    }
}

/**
 * Checks if the reset_query flag has been set. If so, perform necessary global indev cleanup actions
 * @param proc pointer to an input device 'proc'
 * @return true if indev query should be immediately truncated.
 */
static bool indev_reset_check(sinxos_indev_t * indev)
{
    if(indev->reset_query) {
        indev_obj_act = NULL;
    }

    return indev->reset_query;
}

/**
 * Reset the indev and send event to active obj and scroll obj
 * @param indev pointer to an input device
 * @param obj pointer to obj
*/
static void indev_reset_core(sinxos_indev_t * indev, sinxos_obj_t * obj)
{
    sinxos_obj_t * act_obj = NULL;
    sinxos_obj_t * scroll_obj = NULL;

    indev->reset_query = 1;
    if(indev_act == indev) indev_obj_act = NULL;
    if(indev->type == SINXOS_INDEV_TYPE_POINTER || indev->type == SINXOS_INDEV_TYPE_KEYPAD) {
        if(obj == NULL || indev->pointer.last_pressed == obj) {
            indev->pointer.last_pressed = NULL;
        }
        if(obj == NULL || indev->pointer.act_obj == obj) {
            if(indev->pointer.act_obj) {
                /* Avoid recursive calls */
                act_obj = indev->pointer.act_obj;
                indev->pointer.act_obj = NULL;
                sinxos_obj_send_event(act_obj, GUI_EVENT_INDEV_RESET, indev);
                sinxos_indev_send_event(indev, GUI_EVENT_INDEV_RESET, act_obj);
                act_obj = NULL;
            }
        }
        if(obj == NULL || indev->pointer.last_obj == obj) {
            indev->pointer.last_obj = NULL;
        }
        if(obj == NULL || indev->pointer.scroll_obj == obj) {
            if(indev->pointer.scroll_obj) {
                /* Avoid recursive calls */
                scroll_obj = indev->pointer.scroll_obj;
                indev->pointer.scroll_obj = NULL;
                sinxos_obj_send_event(scroll_obj, GUI_EVENT_INDEV_RESET, indev);
                sinxos_indev_send_event(indev, GUI_EVENT_INDEV_RESET, act_obj);
                scroll_obj = NULL;
            }
        }
    }
}

static bool send_event(sinxos_gui_event_code_t code, void * param)
{
    sinxos_obj_send_event(indev_obj_act, code, param);
    if(indev_reset_check(indev_act)) return false;

    if(code == GUI_EVENT_PRESSED ||
       code == GUI_EVENT_CLICKED ||
       code == GUI_EVENT_RELEASED ||
       code == GUI_EVENT_LONG_PRESSED ||
       code == GUI_EVENT_LONG_PRESSED_REPEAT) {
        sinxos_indev_send_event(indev_act, code, indev_obj_act);
        if(indev_reset_check(indev_act)) return false;
    }

    return true;
}

static void indev_scroll_throw_anim_cb(void * var, int32_t v)
{
    assert(var);
    sinxos_indev_t * indev = (sinxos_indev_t *)var;

    _sinxos_indev_scroll_throw_handler(indev);

    if(indev->pointer.scroll_dir == SINXOS_DIR_NONE || indev->pointer.scroll_obj == NULL) {
        if(indev->scroll_throw_anim) {
            SINXOS_LOG_INFO("stop animation");
            sinxos_anim_delete(indev, indev_scroll_throw_anim_cb);
        }
    }
}

static void indev_scroll_throw_anim_completed_cb(sinxos_anim_t * anim)
{
    if(anim) {
        indev_scroll_throw_anim_reset((sinxos_indev_t *)anim->var);
    }
}

static void indev_scroll_throw_anim_start(sinxos_indev_t * indev)
{
    assert(indev);

    sinxos_anim_t a;
    sinxos_anim_init(&a);
    sinxos_anim_set_var(&a, indev);
    sinxos_anim_set_duration(&a, 1024);
    sinxos_anim_set_values(&a, 0, 1024);
    sinxos_anim_set_exec_cb(&a, indev_scroll_throw_anim_cb);
    sinxos_anim_set_completed_cb(&a, indev_scroll_throw_anim_completed_cb);
    sinxos_anim_set_deleted_cb(&a, indev_scroll_throw_anim_completed_cb);
    sinxos_anim_set_repeat_count(&a, CONFIG_ANIM_REPEAT_INFINITE);

    indev->scroll_throw_anim = sinxos_anim_start(&a);
}
