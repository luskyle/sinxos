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

#include "sinxos/gui/input/ltd-indev.h"
#include "sinxos/gui/input/ltd-indev-scroll.h"


#define ELASTIC_SLOWNESS_FACTOR 4   /*Scrolling on elastic parts are slower by this factor*/


static ltd_obj_t* find_scroll_obj(ltd_indev_t * indev);
static void init_scroll_limits(ltd_indev_t * indev);
static int32_t find_snap_point_x(const ltd_obj_t * obj, int32_t min, int32_t max, int32_t ofs);
static int32_t find_snap_point_y(const ltd_obj_t * obj, int32_t min, int32_t max, int32_t ofs);
static void scroll_limit_diff(ltd_indev_t * indev, int32_t * diff_x, int32_t * diff_y);
static int32_t scroll_throw_predict_y(ltd_indev_t * indev);
static int32_t scroll_throw_predict_x(ltd_indev_t * indev);
static int32_t elastic_diff(ltd_obj_t * scroll_obj, int32_t diff, int32_t scroll_start, int32_t scroll_end, ltd_dir_t dir);

/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

void _ltd_indev_scroll_handler(ltd_indev_t * indev)
{
    if(indev->pointer.vect.x == 0 && indev->pointer.vect.y == 0) {
        return;
    }

    ltd_obj_t * scroll_obj = indev->pointer.scroll_obj;
    /*If there is no scroll object yet try to find one*/
    if(scroll_obj == NULL) {
        scroll_obj = find_scroll_obj(indev);
        if(scroll_obj == NULL) return;

        init_scroll_limits(indev);

        ltd_obj_send_event(scroll_obj, GUI_EVENT_SCROLL_BEGIN, NULL);
        if(indev->reset_query) return;
    }

    /*Set new position or scroll if the vector is not zero*/
    int16_t angle = 0;
    int16_t scale_x = 256;
    int16_t scale_y = 256;
    ltd_obj_t * parent = scroll_obj;
    while(parent) {
        angle += ltd_obj_get_style_transform_rotation(parent, 0);
        int32_t zoom_act_x = ltd_obj_get_style_transform_scale_x_safe(parent, 0);
        int32_t zoom_act_y = ltd_obj_get_style_transform_scale_y_safe(parent, 0);
        scale_x = (scale_x * zoom_act_x) >> 8;
        scale_y = (scale_y * zoom_act_y) >> 8;
        parent = ltd_obj_get_parent(parent);
    }

    if(angle != 0 || scale_x != LTD_SCALE_NONE || scale_y != LTD_SCALE_NONE) {
        angle = -angle;
        scale_x = (256 * 256) / scale_x;
        scale_y = (256 * 256) / scale_y;
        ltd_point_t pivot = { 0, 0 };
        ltd_point_transform(&indev->pointer.vect, angle, scale_x, scale_y, &pivot, false);
    }

    int32_t diff_x = 0;
    int32_t diff_y = 0;
    if(indev->pointer.scroll_dir == LTD_DIR_HOR) {
        int32_t sr = ltd_obj_get_scroll_right(scroll_obj);
        int32_t sl = ltd_obj_get_scroll_left(scroll_obj);
        diff_x = elastic_diff(scroll_obj, indev->pointer.vect.x, sl, sr, LTD_DIR_HOR);
    }
    else {
        int32_t st = ltd_obj_get_scroll_top(scroll_obj);
        int32_t sb = ltd_obj_get_scroll_bottom(scroll_obj);
        diff_y = elastic_diff(scroll_obj, indev->pointer.vect.y, st, sb, LTD_DIR_VER);
    }

    ltd_dir_t scroll_dir = ltd_obj_get_scroll_dir(scroll_obj);
    if((scroll_dir & LTD_DIR_LEFT)   == 0 && diff_x > 0) diff_x = 0;
    if((scroll_dir & LTD_DIR_RIGHT)  == 0 && diff_x < 0) diff_x = 0;
    if((scroll_dir & LTD_DIR_TOP)    == 0 && diff_y > 0) diff_y = 0;
    if((scroll_dir & LTD_DIR_BOTTOM) == 0 && diff_y < 0) diff_y = 0;

    /*Respect the scroll limit area*/
    scroll_limit_diff(indev, &diff_x, &diff_y);

    _ltd_obj_scroll_by_raw(scroll_obj, diff_x, diff_y);
    if(indev->reset_query) return;
    indev->pointer.scroll_sum.x += diff_x;
    indev->pointer.scroll_sum.y += diff_y;
}

void _ltd_indev_scroll_throw_handler(ltd_indev_t * indev)
{
    ltd_obj_t * scroll_obj = indev->pointer.scroll_obj;
    if(scroll_obj == NULL) return;
    if(indev->pointer.scroll_dir == LTD_DIR_NONE) return;

    int32_t scroll_throw = indev->scroll_throw;

    if(ltd_obj_has_flag(scroll_obj, LTD_OBJ_FLAG_SCROLL_MOMENTUM) == false) {
        indev->pointer.scroll_throw_vect.y = 0;
        indev->pointer.scroll_throw_vect.x = 0;
    }

    ltd_scroll_snap_t align_x = ltd_obj_get_scroll_snap_x(scroll_obj);
    ltd_scroll_snap_t align_y = ltd_obj_get_scroll_snap_y(scroll_obj);

    if(indev->pointer.scroll_dir == LTD_DIR_VER) {
        indev->pointer.scroll_throw_vect.x = 0;
        /*If no snapping "throw"*/
        if(align_y == LTD_SCROLL_SNAP_NONE) {
            indev->pointer.scroll_throw_vect.y =
                indev->pointer.scroll_throw_vect.y * (100 - scroll_throw) / 100;

            int32_t sb = ltd_obj_get_scroll_bottom(scroll_obj);
            int32_t st = ltd_obj_get_scroll_top(scroll_obj);

            indev->pointer.scroll_throw_vect.y = elastic_diff(scroll_obj, indev->pointer.scroll_throw_vect.y, st, sb,
                                                              LTD_DIR_VER);

            _ltd_obj_scroll_by_raw(scroll_obj, 0,  indev->pointer.scroll_throw_vect.y);
            if(indev->reset_query) return;
        }
        /*With snapping find the nearest snap point and scroll there*/
        else {
            int32_t diff_y = scroll_throw_predict_y(indev);
            indev->pointer.scroll_throw_vect.y = 0;
            scroll_limit_diff(indev, NULL, &diff_y);
            int32_t y = find_snap_point_y(scroll_obj, LTD_COORD_MIN, LTD_COORD_MAX, diff_y);
            ltd_obj_scroll_by(scroll_obj, 0, diff_y + y, LTD_ANIM_ON);
            if(indev->reset_query) return;
        }
    }
    else if(indev->pointer.scroll_dir == LTD_DIR_HOR) {
        indev->pointer.scroll_throw_vect.y = 0;
        /*If no snapping "throw"*/
        if(align_x == LTD_SCROLL_SNAP_NONE) {
            indev->pointer.scroll_throw_vect.x =
                indev->pointer.scroll_throw_vect.x * (100 - scroll_throw) / 100;

            int32_t sl = ltd_obj_get_scroll_left(scroll_obj);
            int32_t sr = ltd_obj_get_scroll_right(scroll_obj);

            indev->pointer.scroll_throw_vect.x = elastic_diff(scroll_obj, indev->pointer.scroll_throw_vect.x, sl, sr,
                                                              LTD_DIR_HOR);

            _ltd_obj_scroll_by_raw(scroll_obj, indev->pointer.scroll_throw_vect.x, 0);
            if(indev->reset_query) return;
        }
        /*With snapping find the nearest snap point and scroll there*/
        else {
            int32_t diff_x = scroll_throw_predict_x(indev);
            indev->pointer.scroll_throw_vect.x = 0;
            scroll_limit_diff(indev, &diff_x, NULL);
            int32_t x = find_snap_point_x(scroll_obj, LTD_COORD_MIN, LTD_COORD_MAX, diff_x);
            ltd_obj_scroll_by(scroll_obj, x + diff_x, 0, LTD_ANIM_ON);
            if(indev->reset_query) return;
        }
    }

    /*Check if the scroll has finished*/
    if(indev->pointer.scroll_throw_vect.x == 0 && indev->pointer.scroll_throw_vect.y == 0) {
        /*Revert if scrolled in*/
        /*If vertically scrollable and not controlled by snap*/
        if(align_y == LTD_SCROLL_SNAP_NONE) {
            int32_t st = ltd_obj_get_scroll_top(scroll_obj);
            int32_t sb = ltd_obj_get_scroll_bottom(scroll_obj);
            if(st > 0 || sb > 0) {
                if(st < 0) {
                    ltd_obj_scroll_by(scroll_obj, 0, st, LTD_ANIM_ON);
                    if(indev->reset_query) return;
                }
                else if(sb < 0) {
                    ltd_obj_scroll_by(scroll_obj, 0, -sb, LTD_ANIM_ON);
                    if(indev->reset_query) return;
                }
            }
        }

        /*If horizontally scrollable and not controlled by snap*/
        if(align_x == LTD_SCROLL_SNAP_NONE) {
            int32_t sl = ltd_obj_get_scroll_left(scroll_obj);
            int32_t sr = ltd_obj_get_scroll_right(scroll_obj);
            if(sl > 0 || sr > 0) {
                if(sl < 0) {
                    ltd_obj_scroll_by(scroll_obj, sl, 0, LTD_ANIM_ON);
                    if(indev->reset_query) return;
                }
                else if(sr < 0) {
                    ltd_obj_scroll_by(scroll_obj, -sr, 0, LTD_ANIM_ON);
                    if(indev->reset_query) return;
                }
            }
        }

        ltd_obj_send_event(scroll_obj, GUI_EVENT_SCROLL_END, indev);
        if(indev->reset_query) return;

        indev->pointer.scroll_dir = LTD_DIR_NONE;
        indev->pointer.scroll_obj = NULL;
    }
}

int32_t ltd_indev_scroll_throw_predict(ltd_indev_t * indev, ltd_dir_t dir)
{
    if(indev == NULL) return 0;
    int32_t v;
    switch(dir) {
        case LTD_DIR_VER:
            v = indev->pointer.scroll_throw_vect_ori.y;
            break;
        case LTD_DIR_HOR:
            v = indev->pointer.scroll_throw_vect_ori.x;
            break;
        default:
            return 0;
    }

    int32_t scroll_throw = indev->scroll_throw;
    int32_t sum = 0;
    while(v) {
        sum += v;
        v = v * (100 - scroll_throw) / 100;
    }

    return sum;
}

void ltd_indev_scroll_get_snap_dist(ltd_obj_t * obj, ltd_point_t * p)
{
    p->x = find_snap_point_x(obj, obj->coords.x1, obj->coords.x2, 0);
    p->y = find_snap_point_y(obj, obj->coords.y1, obj->coords.y2, 0);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static ltd_obj_t * find_scroll_obj(ltd_indev_t * indev)
{
    ltd_obj_t * obj_candidate = NULL;
    ltd_dir_t dir_candidate = LTD_DIR_NONE;
    int32_t scroll_limit = indev->scroll_limit;

    /*Go until find a scrollable object in the current direction
     *More precisely:
     * 1. Check the pressed object and all of its ancestors and try to find an object which is scrollable
     * 2. Scrollable means it has some content out of its area
     * 3. If an object can be scrolled into the current direction then use it ("real match"")
     * 4. If can be scrolled on the current axis (hor/ver) save it as candidate (at least show an elastic scroll effect)
     * 5. Use the last candidate. Always the "deepest" parent or the object from point 3*/
    ltd_obj_t * obj_act = indev->pointer.act_obj;

    /*Decide if it's a horizontal or vertical scroll*/
    bool hor_en = false;
    bool ver_en = false;
    indev->pointer.scroll_sum.x += indev->pointer.vect.x;
    indev->pointer.scroll_sum.y += indev->pointer.vect.y;

    while(obj_act) {
        /*Get the transformed scroll_sum with this object*/
        int16_t angle = 0;
        int32_t scale_x = 256;
        int32_t scale_y = 256;
        ltd_point_t pivot = { 0, 0 };
        ltd_obj_t * parent = obj_act;
        while(parent) {
            angle += ltd_obj_get_style_transform_rotation(parent, 0);
            int32_t zoom_act_x = ltd_obj_get_style_transform_scale_x_safe(parent, 0);
            int32_t zoom_act_y = ltd_obj_get_style_transform_scale_y_safe(parent, 0);
            scale_x = (scale_x * zoom_act_x) >> 8;
            scale_y = (scale_y * zoom_act_y) >> 8;
            parent = ltd_obj_get_parent(parent);
        }

        ltd_point_t obj_scroll_sum = indev->pointer.scroll_sum;
        if(angle != 0 || scale_x != LTD_SCALE_NONE || scale_y != LTD_SCALE_NONE) {
            angle = -angle;
            scale_x = (256 * 256) / scale_x;
            scale_y = (256 * 256) / scale_y;
            ltd_point_transform(&obj_scroll_sum, angle, scale_x, scale_y, &pivot, false);
        }

        if(LTD_ABS(obj_scroll_sum.x) > LTD_ABS(obj_scroll_sum.y)) {
            hor_en = true;
        }
        else {
            ver_en = true;
        }

        if(ltd_obj_has_flag(obj_act, LTD_OBJ_FLAG_SCROLLABLE) == false) {
            /*If this object don't want to chain the scroll to the parent stop searching*/
            if(ltd_obj_has_flag(obj_act, LTD_OBJ_FLAG_SCROLL_CHAIN_HOR) == false && hor_en) break;
            if(ltd_obj_has_flag(obj_act, LTD_OBJ_FLAG_SCROLL_CHAIN_VER) == false && ver_en) break;

            obj_act = ltd_obj_get_parent(obj_act);
            continue;
        }

        /*Consider both up-down or left/right scrollable according to the current direction*/
        bool up_en = ver_en;
        bool down_en = ver_en;
        bool left_en = hor_en;
        bool right_en = hor_en;

        /*The object might have disabled some directions.*/
        ltd_dir_t scroll_dir = ltd_obj_get_scroll_dir(obj_act);
        if((scroll_dir & LTD_DIR_LEFT) == 0) left_en = false;
        if((scroll_dir & LTD_DIR_RIGHT) == 0) right_en = false;
        if((scroll_dir & LTD_DIR_TOP) == 0) up_en = false;
        if((scroll_dir & LTD_DIR_BOTTOM) == 0) down_en = false;

        /*The object is scrollable to a direction if its content overflow in that direction.*/
        int32_t st = ltd_obj_get_scroll_top(obj_act);
        int32_t sb = ltd_obj_get_scroll_bottom(obj_act);
        int32_t sl = ltd_obj_get_scroll_left(obj_act);
        int32_t sr = ltd_obj_get_scroll_right(obj_act);

        /*If this object is scrollable into the current scroll direction then save it as a candidate.
         *It's important only to be scrollable on the current axis (hor/ver) because if the scroll
         *is propagated to this object it can show at least elastic scroll effect.
         *But if not hor/ver scrollable do not scroll it at all (so it's not a good candidate)*/
        if((st > 0 || sb > 0)  &&
           ((up_en    && obj_scroll_sum.y >=   scroll_limit) ||
            (down_en  && obj_scroll_sum.y <= - scroll_limit))) {
            obj_candidate = obj_act;
            dir_candidate = LTD_DIR_VER;
        }

        if((sl > 0 || sr > 0)  &&
           ((left_en   && obj_scroll_sum.x >=   scroll_limit) ||
            (right_en  && obj_scroll_sum.x <= - scroll_limit))) {
            obj_candidate = obj_act;
            dir_candidate = LTD_DIR_HOR;
        }

        if(st <= 0) up_en = false;
        if(sb <= 0) down_en = false;
        if(sl <= 0) left_en = false;
        if(sr <= 0) right_en = false;

        /*If the object really can be scrolled into the current direction then use it.*/
        if((left_en  && obj_scroll_sum.x >=   scroll_limit) ||
           (right_en && obj_scroll_sum.x <= - scroll_limit) ||
           (up_en    && obj_scroll_sum.y >=   scroll_limit) ||
           (down_en  && obj_scroll_sum.y <= - scroll_limit)) {
            indev->pointer.scroll_dir = hor_en ? LTD_DIR_HOR : LTD_DIR_VER;
            break;
        }

        /*If this object don't want to chain the scroll to the parent stop searching*/
        if(ltd_obj_has_flag(obj_act, LTD_OBJ_FLAG_SCROLL_CHAIN_HOR) == false && hor_en) break;
        if(ltd_obj_has_flag(obj_act, LTD_OBJ_FLAG_SCROLL_CHAIN_VER) == false && ver_en) break;

        /*Try the parent*/
        obj_act = ltd_obj_get_parent(obj_act);
    }

    /*Use the last candidate*/
    if(obj_candidate) {
        indev->pointer.scroll_dir = dir_candidate;
        indev->pointer.scroll_obj = obj_candidate;
        indev->pointer.scroll_sum.x = 0;
        indev->pointer.scroll_sum.y = 0;
    }

    return obj_candidate;
}

static void init_scroll_limits(ltd_indev_t * indev)
{
    ltd_obj_t * obj = indev->pointer.scroll_obj;
    /*If there no STOP allow scrolling anywhere*/
    if(ltd_obj_has_flag(obj, LTD_OBJ_FLAG_SCROLL_ONE) == false) {
        ltd_area_set(&indev->pointer.scroll_area, LTD_COORD_MIN, LTD_COORD_MIN, LTD_COORD_MAX, LTD_COORD_MAX);
    }
    /*With STOP limit the scrolling to the perv and next snap point*/
    else {
        switch(ltd_obj_get_scroll_snap_y(obj)) {
            case LTD_SCROLL_SNAP_START:
                indev->pointer.scroll_area.y1 = find_snap_point_y(obj, obj->coords.y1 + 1, LTD_COORD_MAX, 0);
                indev->pointer.scroll_area.y2 = find_snap_point_y(obj, LTD_COORD_MIN, obj->coords.y1 - 1, 0);
                break;
            case LTD_SCROLL_SNAP_END:
                indev->pointer.scroll_area.y1 = find_snap_point_y(obj, obj->coords.y2, LTD_COORD_MAX, 0);
                indev->pointer.scroll_area.y2 = find_snap_point_y(obj, LTD_COORD_MIN, obj->coords.y2, 0);
                break;
            case LTD_SCROLL_SNAP_CENTER: {
                    int32_t y_mid = obj->coords.y1 + ltd_area_get_height(&obj->coords) / 2;
                    indev->pointer.scroll_area.y1 = find_snap_point_y(obj, y_mid + 1, LTD_COORD_MAX, 0);
                    indev->pointer.scroll_area.y2 = find_snap_point_y(obj, LTD_COORD_MIN, y_mid - 1, 0);
                    break;
                }
            default:
                indev->pointer.scroll_area.y1 = LTD_COORD_MIN;
                indev->pointer.scroll_area.y2 = LTD_COORD_MAX;
                break;
        }

        switch(ltd_obj_get_scroll_snap_x(obj)) {
            case LTD_SCROLL_SNAP_START:
                indev->pointer.scroll_area.x1 = find_snap_point_x(obj, obj->coords.x1, LTD_COORD_MAX, 0);
                indev->pointer.scroll_area.x2 = find_snap_point_x(obj, LTD_COORD_MIN, obj->coords.x1, 0);
                break;
            case LTD_SCROLL_SNAP_END:
                indev->pointer.scroll_area.x1 = find_snap_point_x(obj, obj->coords.x2, LTD_COORD_MAX, 0);
                indev->pointer.scroll_area.x2 = find_snap_point_x(obj, LTD_COORD_MIN, obj->coords.x2, 0);
                break;
            case LTD_SCROLL_SNAP_CENTER: {
                    int32_t x_mid = obj->coords.x1 + ltd_area_get_width(&obj->coords) / 2;
                    indev->pointer.scroll_area.x1 = find_snap_point_x(obj, x_mid + 1, LTD_COORD_MAX, 0);
                    indev->pointer.scroll_area.x2 = find_snap_point_x(obj, LTD_COORD_MIN, x_mid - 1, 0);
                    break;
                }
            default:
                indev->pointer.scroll_area.x1 = LTD_COORD_MIN;
                indev->pointer.scroll_area.x2 = LTD_COORD_MAX;
                break;
        }
    }

    /*Allow scrolling on the edges. It will be reverted to the edge due to snapping anyway*/
    if(indev->pointer.scroll_area.x1 == 0) indev->pointer.scroll_area.x1 = LTD_COORD_MIN;
    if(indev->pointer.scroll_area.x2 == 0) indev->pointer.scroll_area.x2 = LTD_COORD_MAX;
    if(indev->pointer.scroll_area.y1 == 0) indev->pointer.scroll_area.y1 = LTD_COORD_MIN;
    if(indev->pointer.scroll_area.y2 == 0) indev->pointer.scroll_area.y2 = LTD_COORD_MAX;
}

/**
 * Search for snap point in the `min` - `max` range.
 * @param obj the object on which snap point should be found
 * @param min ignore snap points smaller than this. (Absolute coordinate)
 * @param max ignore snap points greater than this. (Absolute coordinate)
 * @param ofs offset to snap points. Useful the get a snap point in an imagined case
 *            what if children are already moved by this value
 * @return the distance of the snap point.
 */
static int32_t find_snap_point_x(const ltd_obj_t * obj, int32_t min, int32_t max, int32_t ofs)
{
    ltd_scroll_snap_t align = ltd_obj_get_scroll_snap_x(obj);
    if(align == LTD_SCROLL_SNAP_NONE) return 0;

    int32_t dist = LTD_COORD_MAX;

    int32_t pad_left = ltd_obj_get_style_pad_left(obj, LTD_PART_MAIN);
    int32_t pad_right = ltd_obj_get_style_pad_right(obj, LTD_PART_MAIN);

    uint32_t i;
    uint32_t child_cnt = ltd_obj_get_child_count(obj);
    for(i = 0; i < child_cnt; i++) {
        ltd_obj_t * child = obj->spec_attr->children[i];
        if(ltd_obj_has_flag_any(child, LTD_OBJ_FLAG_HIDDEN | LTD_OBJ_FLAG_FLOATING)) continue;
        if(ltd_obj_has_flag(child, LTD_OBJ_FLAG_SNAPPABLE)) {
            int32_t x_child = 0;
            int32_t x_parent = 0;
            switch(align) {
                case LTD_SCROLL_SNAP_START:
                    x_child = child->coords.x1;
                    x_parent = obj->coords.x1 + pad_left;
                    break;
                case LTD_SCROLL_SNAP_END:
                    x_child = child->coords.x2;
                    x_parent = obj->coords.x2 - pad_right;
                    break;
                case LTD_SCROLL_SNAP_CENTER:
                    x_child = child->coords.x1 + ltd_area_get_width(&child->coords) / 2;
                    x_parent = obj->coords.x1 + pad_left + (ltd_area_get_width(&obj->coords) - pad_left - pad_right) / 2;
                    break;
                default:
                    continue;
            }

            x_child += ofs;
            if(x_child >= min && x_child <= max) {
                int32_t x = x_child -  x_parent;
                if(LTD_ABS(x) < LTD_ABS(dist)) dist = x;
            }
        }
    }

    return dist == LTD_COORD_MAX ? 0 : -dist;
}

/**
 * Search for snap point in the `min` - `max` range.
 * @param obj the object on which snap point should be found
 * @param min ignore snap points smaller than this. (Absolute coordinate)
 * @param max ignore snap points greater than this. (Absolute coordinate)
 * @param ofs offset to snap points. Useful to get a snap point in an imagined case
 *            what if children are already moved by this value
 * @return the distance of the snap point.
 */
static int32_t find_snap_point_y(const ltd_obj_t * obj, int32_t min, int32_t max, int32_t ofs)
{
    ltd_scroll_snap_t align = ltd_obj_get_scroll_snap_y(obj);
    if(align == LTD_SCROLL_SNAP_NONE) return 0;

    int32_t dist = LTD_COORD_MAX;

    int32_t pad_top = ltd_obj_get_style_pad_top(obj, LTD_PART_MAIN);
    int32_t pad_bottom = ltd_obj_get_style_pad_bottom(obj, LTD_PART_MAIN);

    uint32_t i;
    uint32_t child_cnt = ltd_obj_get_child_count(obj);
    for(i = 0; i < child_cnt; i++) {
        ltd_obj_t * child = obj->spec_attr->children[i];
        if(ltd_obj_has_flag_any(child, LTD_OBJ_FLAG_HIDDEN | LTD_OBJ_FLAG_FLOATING)) continue;
        if(ltd_obj_has_flag(child, LTD_OBJ_FLAG_SNAPPABLE)) {
            int32_t y_child = 0;
            int32_t y_parent = 0;
            switch(align) {
                case LTD_SCROLL_SNAP_START:
                    y_child = child->coords.y1;
                    y_parent = obj->coords.y1 + pad_top;
                    break;
                case LTD_SCROLL_SNAP_END:
                    y_child = child->coords.y2;
                    y_parent = obj->coords.y2 - pad_bottom;
                    break;
                case LTD_SCROLL_SNAP_CENTER:
                    y_child = child->coords.y1 + ltd_area_get_height(&child->coords) / 2;
                    y_parent = obj->coords.y1 + pad_top + (ltd_area_get_height(&obj->coords) - pad_top - pad_bottom) / 2;
                    break;
                default:
                    continue;
            }

            y_child += ofs;
            if(y_child >= min && y_child <= max) {
                int32_t y = y_child -  y_parent;
                if(LTD_ABS(y) < LTD_ABS(dist)) dist = y;
            }
        }
    }

    return dist == LTD_COORD_MAX ? 0 : -dist;
}

static void scroll_limit_diff(ltd_indev_t * indev, int32_t * diff_x, int32_t * diff_y)
{
    if(diff_y) {
        if(indev->pointer.scroll_sum.y + *diff_y < indev->pointer.scroll_area.y1) {
            *diff_y = indev->pointer.scroll_area.y1 - indev->pointer.scroll_sum.y;
        }

        if(indev->pointer.scroll_sum.y + *diff_y > indev->pointer.scroll_area.y2) {
            *diff_y = indev->pointer.scroll_area.y2 - indev->pointer.scroll_sum.y;
        }
    }

    if(diff_x) {
        if(indev->pointer.scroll_sum.x + *diff_x < indev->pointer.scroll_area.x1) {
            *diff_x = indev->pointer.scroll_area.x1 - indev->pointer.scroll_sum.x;
        }

        if(indev->pointer.scroll_sum.x + *diff_x > indev->pointer.scroll_area.x2) {
            *diff_x = indev->pointer.scroll_area.x2 - indev->pointer.scroll_sum.x;
        }
    }
}

static int32_t scroll_throw_predict_y(ltd_indev_t * indev)
{
    int32_t y = indev->pointer.scroll_throw_vect.y;
    int32_t move = 0;

    int32_t scroll_throw = indev->scroll_throw;

    while(y) {
        move += y;
        y = y * (100 - scroll_throw) / 100;
    }
    return move;
}

static int32_t scroll_throw_predict_x(ltd_indev_t * indev)
{
    int32_t x = indev->pointer.scroll_throw_vect.x;
    int32_t move = 0;

    int32_t scroll_throw = indev->scroll_throw;

    while(x) {
        move += x;
        x = x * (100 - scroll_throw) / 100;
    }
    return move;
}

static int32_t elastic_diff(ltd_obj_t * scroll_obj, int32_t diff, int32_t scroll_start, int32_t scroll_end,
                            ltd_dir_t dir)
{
    if(ltd_obj_has_flag(scroll_obj, LTD_OBJ_FLAG_SCROLL_ELASTIC)) {
        /*If there is snapping in the current direction don't use the elastic factor because
         *it's natural that the first and last items are scrolled (snapped) in.*/
        ltd_scroll_snap_t snap;
        snap = dir == LTD_DIR_HOR ? ltd_obj_get_scroll_snap_x(scroll_obj) : ltd_obj_get_scroll_snap_y(scroll_obj);

        ltd_obj_t * act_obj = ltd_indev_get_active_obj();
        int32_t snap_point = 0;
        int32_t act_obj_point = 0;

        if(dir == LTD_DIR_HOR) {
            int32_t pad_left = ltd_obj_get_style_pad_left(scroll_obj, LTD_PART_MAIN);
            int32_t pad_right = ltd_obj_get_style_pad_right(scroll_obj, LTD_PART_MAIN);

            switch(snap) {
                case LTD_SCROLL_SNAP_CENTER:
                    snap_point = pad_left + (ltd_area_get_width(&scroll_obj->coords) - pad_left - pad_right) / 2 + scroll_obj->coords.x1;
                    act_obj_point = ltd_area_get_width(&act_obj->coords) / 2 + act_obj->coords.x1;
                    break;
                case LTD_SCROLL_SNAP_START:
                    snap_point = scroll_obj->coords.x1 + pad_left;
                    act_obj_point = act_obj->coords.x1;
                    break;
                case LTD_SCROLL_SNAP_END:
                    snap_point = scroll_obj->coords.x2 - pad_right;
                    act_obj_point = act_obj->coords.x2;
                    break;
            }
        }
        else {
            int32_t pad_top = ltd_obj_get_style_pad_top(scroll_obj, LTD_PART_MAIN);
            int32_t pad_bottom = ltd_obj_get_style_pad_bottom(scroll_obj, LTD_PART_MAIN);

            switch(snap) {
                case LTD_SCROLL_SNAP_CENTER:
                    snap_point = pad_top + (ltd_area_get_height(&scroll_obj->coords) - pad_top - pad_bottom) / 2 + scroll_obj->coords.y1;
                    act_obj_point = ltd_area_get_height(&act_obj->coords) / 2 + act_obj->coords.y1;
                    break;
                case LTD_SCROLL_SNAP_START:
                    snap_point = scroll_obj->coords.y1 + pad_top;
                    act_obj_point = act_obj->coords.y1;
                    break;
                case LTD_SCROLL_SNAP_END:
                    snap_point = scroll_obj->coords.y2 - pad_bottom;
                    act_obj_point = act_obj->coords.y2;
                    break;
            }
        }

        if(scroll_end < 0) {
            if(snap != LTD_SCROLL_SNAP_NONE && act_obj_point > snap_point) return diff;

            /*Rounding*/
            if(diff < 0) diff -= ELASTIC_SLOWNESS_FACTOR / 2;
            if(diff > 0) diff += ELASTIC_SLOWNESS_FACTOR / 2;
            return diff / ELASTIC_SLOWNESS_FACTOR;
        }
        else if(scroll_start < 0) {
            if(snap != LTD_SCROLL_SNAP_NONE && act_obj_point < snap_point) return diff;

            /*Rounding*/
            if(diff < 0) diff -= ELASTIC_SLOWNESS_FACTOR / 2;
            if(diff > 0) diff += ELASTIC_SLOWNESS_FACTOR / 2;
            return diff / ELASTIC_SLOWNESS_FACTOR;
        }
    }
    else {
        /*Scroll back to the boundary if required*/
        if(scroll_end + diff < 0) diff = - scroll_end;
        if(scroll_start - diff < 0) diff = scroll_start;
    }

    return diff;
}
