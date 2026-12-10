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

#include "sinxos/gui/controls/ltd-gridnav.h"
#include "sinxos/assert.h"
#include "sinxos/math/math.h"

#ifdef CONFIG_USE_GRIDNAV

typedef struct {
    ltd_gridnav_ctrl_t ctrl;
    ltd_obj_t * focused_obj;
} ltd_gridnav_dsc_t;

typedef enum {
    FIND_LEFT,
    FIND_RIGHT,
    FIND_TOP,
    FIND_BOTTOM,
    FIND_NEXT_ROW_FIRST_ITEM,
    FIND_PREV_ROW_LAST_ITEM,
    FIND_FIRST_ROW,
    FIND_LAST_ROW,
} find_mode_t;

/**********************
 *  STATIC PROTOTYPES
 **********************/
static void gridnav_event_cb(ltd_event_t * e);
static ltd_obj_t * find_chid(ltd_obj_t * obj, ltd_obj_t * start_child, find_mode_t mode);
static ltd_obj_t * find_first_focusable(ltd_obj_t * obj);
static ltd_obj_t * find_last_focusable(ltd_obj_t * obj);
static bool obj_is_focuable(ltd_obj_t * obj);
static int32_t get_x_center(ltd_obj_t * obj);
static int32_t get_y_center(ltd_obj_t * obj);

/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

void ltd_gridnav_add(ltd_obj_t * obj, ltd_gridnav_ctrl_t ctrl)
{
    ltd_gridnav_remove(obj); /*Be sure to not add gridnav twice*/

    ltd_gridnav_dsc_t * dsc = malloc(sizeof(ltd_gridnav_dsc_t));
    assert(dsc);
    dsc->ctrl = ctrl;
    dsc->focused_obj = NULL;
    ltd_obj_add_event_cb(obj, gridnav_event_cb, GUI_EVENT_ALL, dsc);

    ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_SCROLL_WITH_ARROW);
}

void ltd_gridnav_remove(ltd_obj_t * obj)
{
    ltd_event_t * event_dsc = NULL;
    uint32_t event_cnt = ltd_obj_get_event_count(obj);
    uint32_t i;
    for(i = 0; i < event_cnt; i++) {
        event_dsc = ltd_obj_get_event_dsc(obj, i);
        if(ltd_event_dsc_get_cb(event_dsc) == gridnav_event_cb) {
            free(ltd_event_dsc_get_user_data(event_dsc));
            ltd_obj_remove_event(obj, i);
            break;
        }
    }

}

void ltd_gridnav_set_focused(ltd_obj_t * cont, ltd_obj_t * to_focus, ltd_anim_enable_t anim_en)
{
    assert(to_focus);

    uint32_t i;
    uint32_t event_cnt = ltd_obj_get_event_count(cont);
    ltd_gridnav_dsc_t * dsc = NULL;
    for(i = 0; i < event_cnt; i++) {
        ltd_event_t * event_dsc = ltd_obj_get_event_dsc(cont, i);
        if(ltd_event_dsc_get_cb(event_dsc) == gridnav_event_cb) {
            dsc = ltd_event_dsc_get_user_data(event_dsc);
            break;
        }
    }

    if(dsc == NULL) {
        LTD_LOG_WARN("`cont` is not a gridnav container");
        return;
    }

    if(obj_is_focuable(to_focus) == false) {
        LTD_LOG_WARN("The object to focus is not focusable");
        return;
    }

    if(dsc->focused_obj) {
        ltd_obj_remove_state(dsc->focused_obj, LTD_STATE_FOCUSED | LTD_STATE_FOCUS_KEY);
    }

    ltd_obj_add_state(to_focus, LTD_STATE_FOCUSED | LTD_STATE_FOCUS_KEY);
    ltd_obj_scroll_to_view(to_focus, anim_en);
    dsc->focused_obj = to_focus;

}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void gridnav_event_cb(ltd_event_t * e)
{
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_gridnav_dsc_t * dsc = ltd_event_get_user_data(e);
    ltd_gui_event_code_t code = ltd_event_get_code(e);

    if(code == GUI_EVENT_KEY) {
        uint32_t child_cnt = ltd_obj_get_child_count(obj);
        if(child_cnt == 0) return;

        if(dsc->focused_obj == NULL) dsc->focused_obj = find_first_focusable(obj);
        if(dsc->focused_obj == NULL) return;

        uint32_t key = ltd_event_get_key(e);
        ltd_obj_t * guess = NULL;

        if(key == LTD_KEY_RIGHT) {
            if((dsc->ctrl & LTD_GRIDNAV_CTRL_SCROLL_FIRST) && ltd_obj_has_flag(dsc->focused_obj, LTD_OBJ_FLAG_SCROLLABLE) &&
               ltd_obj_get_scroll_right(dsc->focused_obj) > 0) {
                int32_t d = ltd_obj_get_width(dsc->focused_obj) / 4;
                if(d <= 0) d = 1;
                ltd_obj_scroll_by_bounded(dsc->focused_obj, -d, 0, LTD_ANIM_ON);
            }
            else {
                guess = find_chid(obj, dsc->focused_obj, FIND_RIGHT);
                if(guess == NULL) {
                    if(dsc->ctrl & LTD_GRIDNAV_CTRL_ROLLOVER) {
                        guess = find_chid(obj, dsc->focused_obj, FIND_NEXT_ROW_FIRST_ITEM);
                        if(guess == NULL) guess = find_first_focusable(obj);
                    }
                    else {
                        ltd_group_focus_next(ltd_obj_get_group(obj));
                    }
                }
            }
        }
        else if(key == LTD_KEY_LEFT) {
            if((dsc->ctrl & LTD_GRIDNAV_CTRL_SCROLL_FIRST) && ltd_obj_has_flag(dsc->focused_obj, LTD_OBJ_FLAG_SCROLLABLE) &&
               ltd_obj_get_scroll_left(dsc->focused_obj) > 0) {
                int32_t d = ltd_obj_get_width(dsc->focused_obj) / 4;
                if(d <= 0) d = 1;
                ltd_obj_scroll_by_bounded(dsc->focused_obj, d, 0, LTD_ANIM_ON);
            }
            else {
                guess = find_chid(obj, dsc->focused_obj, FIND_LEFT);
                if(guess == NULL) {
                    if(dsc->ctrl & LTD_GRIDNAV_CTRL_ROLLOVER) {
                        guess = find_chid(obj, dsc->focused_obj, FIND_PREV_ROW_LAST_ITEM);
                        if(guess == NULL) guess = find_last_focusable(obj);
                    }
                    else {
                        ltd_group_focus_prev(ltd_obj_get_group(obj));
                    }
                }
            }
        }
        else if(key == LTD_KEY_DOWN) {
            if((dsc->ctrl & LTD_GRIDNAV_CTRL_SCROLL_FIRST) && ltd_obj_has_flag(dsc->focused_obj, LTD_OBJ_FLAG_SCROLLABLE) &&
               ltd_obj_get_scroll_bottom(dsc->focused_obj) > 0) {
                int32_t d = ltd_obj_get_height(dsc->focused_obj) / 4;
                if(d <= 0) d = 1;
                ltd_obj_scroll_by_bounded(dsc->focused_obj, 0, -d, LTD_ANIM_ON);
            }
            else {
                guess = find_chid(obj, dsc->focused_obj, FIND_BOTTOM);
                if(guess == NULL) {
                    if(dsc->ctrl & LTD_GRIDNAV_CTRL_ROLLOVER) {
                        guess = find_chid(obj, dsc->focused_obj, FIND_FIRST_ROW);
                    }
                    else {
                        ltd_group_focus_next(ltd_obj_get_group(obj));
                    }
                }
            }
        }
        else if(key == LTD_KEY_UP) {
            if((dsc->ctrl & LTD_GRIDNAV_CTRL_SCROLL_FIRST) && ltd_obj_has_flag(dsc->focused_obj, LTD_OBJ_FLAG_SCROLLABLE) &&
               ltd_obj_get_scroll_top(dsc->focused_obj) > 0) {
                int32_t d = ltd_obj_get_height(dsc->focused_obj) / 4;
                if(d <= 0) d = 1;
                ltd_obj_scroll_by_bounded(dsc->focused_obj, 0, d, LTD_ANIM_ON);
            }
            else {
                guess = find_chid(obj, dsc->focused_obj, FIND_TOP);
                if(guess == NULL) {
                    if(dsc->ctrl & LTD_GRIDNAV_CTRL_ROLLOVER) {
                        guess = find_chid(obj, dsc->focused_obj, FIND_LAST_ROW);
                    }
                    else {
                        ltd_group_focus_prev(ltd_obj_get_group(obj));
                    }
                }
            }
        }
        else {
            if(ltd_group_get_focused(ltd_obj_get_group(obj)) == obj) {
                ltd_obj_send_event(dsc->focused_obj, GUI_EVENT_KEY, &key);
            }
        }

        if(guess && guess != dsc->focused_obj) {
            ltd_obj_remove_state(dsc->focused_obj, LTD_STATE_FOCUSED | LTD_STATE_FOCUS_KEY);
            ltd_obj_add_state(guess, LTD_STATE_FOCUSED | LTD_STATE_FOCUS_KEY);
            ltd_obj_scroll_to_view(guess, LTD_ANIM_ON);
            dsc->focused_obj = guess;
        }
    }
    else if(code == GUI_EVENT_FOCUSED) {
        if(dsc->focused_obj == NULL)  dsc->focused_obj = find_first_focusable(obj);
        if(dsc->focused_obj) {
            ltd_obj_add_state(dsc->focused_obj, LTD_STATE_FOCUSED | LTD_STATE_FOCUS_KEY);
            ltd_obj_remove_state(dsc->focused_obj, LTD_STATE_PRESSED); /*Be sure the focuses obj is not stuck in pressed state*/
            ltd_obj_scroll_to_view(dsc->focused_obj, LTD_ANIM_OFF);
        }
    }
    else if(code == GUI_EVENT_DEFOCUSED) {
        if(dsc->focused_obj) {
            ltd_obj_remove_state(dsc->focused_obj, LTD_STATE_FOCUSED | LTD_STATE_FOCUS_KEY);
        }
    }
    else if(code == GUI_EVENT_CHILD_CREATED) {
        ltd_obj_t * child = ltd_event_get_target(e);
        if(ltd_obj_get_parent(child) == obj) {
            if(dsc->focused_obj == NULL) {
                dsc->focused_obj = child;
                if(ltd_obj_has_state(obj, LTD_STATE_FOCUSED)) {
                    ltd_obj_add_state(child, LTD_STATE_FOCUSED | LTD_STATE_FOCUS_KEY);
                    ltd_obj_scroll_to_view(child, LTD_ANIM_OFF);
                }
            }
        }
    }
    else if(code == GUI_EVENT_CHILD_DELETED) {
        /*This event bubble, so be sure this object's child was deleted.
         *As we don't know which object was deleted we can't make the next focused.
         *So make the first object focused*/
        ltd_obj_t * target = ltd_event_get_target(e);
        if(target == obj) {
            dsc->focused_obj = find_first_focusable(obj);
        }
    }
    else if(code == GUI_EVENT_DELETE) {
        ltd_gridnav_remove(obj);
    }
    else if(code == GUI_EVENT_PRESSED || code == GUI_EVENT_PRESSING || code == GUI_EVENT_PRESS_LOST ||
            code == GUI_EVENT_SHORT_CLICKED || code == GUI_EVENT_LONG_PRESSED || code == GUI_EVENT_LONG_PRESSED_REPEAT ||
            code == GUI_EVENT_CLICKED || code == GUI_EVENT_RELEASED) {
        if(ltd_group_get_focused(ltd_obj_get_group(obj)) == obj) {
            /*Forward press/release related event too*/
            ltd_indev_type_t t = ltd_indev_get_type(ltd_indev_active());
            if(t == LTD_INDEV_TYPE_ENCODER || t == LTD_INDEV_TYPE_KEYPAD) {
                ltd_obj_send_event(dsc->focused_obj, code, ltd_indev_active());
            }
        }
    }
}

static ltd_obj_t * find_chid(ltd_obj_t * obj, ltd_obj_t * start_child, find_mode_t mode)
{
    int32_t x_start = get_x_center(start_child);
    int32_t y_start = get_y_center(start_child);
    uint32_t child_cnt = ltd_obj_get_child_count(obj);
    ltd_obj_t * guess = NULL;
    int32_t x_err_guess = LTD_COORD_MAX;
    int32_t y_err_guess = LTD_COORD_MAX;
    int32_t h_half = ltd_obj_get_height(start_child) / 2;
    int32_t h_max = ltd_obj_get_height(obj) + ltd_obj_get_scroll_top(obj) + ltd_obj_get_scroll_bottom(obj);
    uint32_t i;
    for(i = 0; i < child_cnt; i++) {
        ltd_obj_t * child = ltd_obj_get_child(obj, i);
        if(child == start_child) continue;
        if(obj_is_focuable(child) == false) continue;

        int32_t x_err = 0;
        int32_t y_err = 0;
        switch(mode) {
            case FIND_LEFT:
                x_err = get_x_center(child) - x_start;
                y_err = get_y_center(child) - y_start;
                if(x_err >= 0) continue;    /*It's on the right*/
                if(fabsf(y_err) > h_half) continue;    /*Too far*/
                break;
            case FIND_RIGHT:
                x_err = get_x_center(child) - x_start;
                y_err = get_y_center(child) - y_start;
                if(x_err <= 0) continue;    /*It's on the left*/
                if(fabsf(y_err) > h_half) continue;    /*Too far*/
                break;
            case FIND_TOP:
                x_err = get_x_center(child) - x_start;
                y_err = get_y_center(child) - y_start;
                if(y_err >= 0) continue;    /*It's on the bottom*/
                break;
            case FIND_BOTTOM:
                x_err = get_x_center(child) - x_start;
                y_err = get_y_center(child) - y_start;
                if(y_err <= 0) continue;    /*It's on the top*/
                break;
            case FIND_NEXT_ROW_FIRST_ITEM:
                y_err = get_y_center(child) - y_start;
                if(y_err <= 0) continue;    /*It's on the top*/
                x_err = ltd_obj_get_x(child);
                break;
            case FIND_PREV_ROW_LAST_ITEM:
                y_err = get_y_center(child) - y_start;
                if(y_err >= 0) continue;    /*It's on the bottom*/
                x_err = obj->coords.x2 - child->coords.x2;
                break;
            case FIND_FIRST_ROW:
                x_err = get_x_center(child) - x_start;
                y_err = ltd_obj_get_y(child);
                break;
            case FIND_LAST_ROW:
                x_err = get_x_center(child) - x_start;
                y_err = h_max - ltd_obj_get_y(child);
        }

        if(guess == NULL ||
           (y_err * y_err + x_err * x_err < y_err_guess * y_err_guess + x_err_guess * x_err_guess)) {
            guess = child;
            x_err_guess  = x_err;
            y_err_guess  = y_err;
        }
    }
    return guess;
}

static ltd_obj_t * find_first_focusable(ltd_obj_t * obj)
{
    uint32_t child_cnt = ltd_obj_get_child_count(obj);
    uint32_t i;
    for(i = 0; i < child_cnt; i++) {
        ltd_obj_t * child = ltd_obj_get_child(obj, i);
        if(obj_is_focuable(child)) return child;

    }
    return NULL;
}

static ltd_obj_t * find_last_focusable(ltd_obj_t * obj)
{
    uint32_t child_cnt = ltd_obj_get_child_count(obj);
    int32_t i;
    for(i = child_cnt - 1; i >= 0; i--) {
        ltd_obj_t * child = ltd_obj_get_child(obj, i);
        if(obj_is_focuable(child)) return child;
    }
    return NULL;
}

static bool obj_is_focuable(ltd_obj_t * obj)
{
    if(ltd_obj_has_flag(obj, LTD_OBJ_FLAG_HIDDEN)) return false;
    if(ltd_obj_has_flag(obj, LTD_OBJ_FLAG_CLICKABLE | LTD_OBJ_FLAG_CLICK_FOCUSABLE)) return true;
    else return false;
}

static int32_t get_x_center(ltd_obj_t * obj)
{
    return obj->coords.x1 + ltd_area_get_width(&obj->coords) / 2;
}

static int32_t get_y_center(ltd_obj_t * obj)
{
    return obj->coords.y1 + ltd_area_get_height(&obj->coords) / 2;
}

#endif /*CONFIG_USE_GRIDNAV*/
