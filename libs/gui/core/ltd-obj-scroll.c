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

#include "sinxos/gui/core/ltd-display.h"
#include "sinxos/gui/core/ltd-obj-scroll.h"
#include "sinxos/gui/core/ltd-obj.h"
#include "sinxos/gui/input/ltd-indev-scroll.h"


#define MY_CLASS &ltd_obj_class
#define SCROLL_ANIM_TIME_MIN    200    /*ms*/
#define SCROLL_ANIM_TIME_MAX    400    /*ms*/
#define SCROLLBAR_MIN_SIZE      (LTD_DPX(10))


static void scroll_x_anim(void * obj, int32_t v);
static void scroll_y_anim(void * obj, int32_t v);
static void scroll_completed_completed_cb(ltd_anim_t * a);
static void scroll_area_into_view(const ltd_area_t * area, ltd_obj_t * child, ltd_point_t * scroll_value, ltd_anim_enable_t anim_en);


void ltd_obj_set_scrollbar_mode(ltd_obj_t * obj, ltd_scrollbar_mode_t mode)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_obj_allocate_spec_attr(obj);

    if(obj->spec_attr->scrollbar_mode == mode) return;
    obj->spec_attr->scrollbar_mode = mode;
    ltd_obj_invalidate(obj);
}

void ltd_obj_set_scroll_dir(ltd_obj_t * obj, ltd_dir_t dir)
{
    ltd_obj_allocate_spec_attr(obj);

    if(dir != obj->spec_attr->scroll_dir) {
        obj->spec_attr->scroll_dir = dir;
    }
}

void ltd_obj_set_scroll_snap_x(ltd_obj_t * obj, ltd_scroll_snap_t align)
{
    ltd_obj_allocate_spec_attr(obj);
    obj->spec_attr->scroll_snap_x = align;
}

void ltd_obj_set_scroll_snap_y(ltd_obj_t * obj, ltd_scroll_snap_t align)
{
    ltd_obj_allocate_spec_attr(obj);
    obj->spec_attr->scroll_snap_y = align;
}

/*=====================
 * Getter functions
 *====================*/

ltd_scrollbar_mode_t ltd_obj_get_scrollbar_mode(const ltd_obj_t * obj)
{
    if(obj->spec_attr) return obj->spec_attr->scrollbar_mode;
    else return LTD_SCROLLBAR_MODE_AUTO;
}

ltd_dir_t ltd_obj_get_scroll_dir(const ltd_obj_t * obj)
{
    if(obj->spec_attr) return obj->spec_attr->scroll_dir;
    else return LTD_DIR_ALL;
}

ltd_scroll_snap_t ltd_obj_get_scroll_snap_x(const ltd_obj_t * obj)
{
    if(obj->spec_attr) return obj->spec_attr->scroll_snap_x;
    else return LTD_SCROLL_SNAP_NONE;
}

ltd_scroll_snap_t ltd_obj_get_scroll_snap_y(const ltd_obj_t * obj)
{
    if(obj->spec_attr) return obj->spec_attr->scroll_snap_y;
    else return LTD_SCROLL_SNAP_NONE;
}

int32_t ltd_obj_get_scroll_x(const ltd_obj_t * obj)
{
    if(obj->spec_attr == NULL) return 0;
    return -obj->spec_attr->scroll.x;
}

int32_t ltd_obj_get_scroll_y(const ltd_obj_t * obj)
{
    if(obj->spec_attr == NULL) return 0;
    return -obj->spec_attr->scroll.y;
}

int32_t ltd_obj_get_scroll_top(ltd_obj_t * obj)
{
    if(obj->spec_attr == NULL) return 0;
    return -obj->spec_attr->scroll.y;
}

int32_t ltd_obj_get_scroll_bottom(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    int32_t child_res = LTD_COORD_MIN;
    uint32_t i;
    uint32_t child_cnt = ltd_obj_get_child_count(obj);
    for(i = 0; i < child_cnt; i++) {
        ltd_obj_t * child = obj->spec_attr->children[i];
        if(ltd_obj_has_flag_any(child,  LTD_OBJ_FLAG_HIDDEN | LTD_OBJ_FLAG_FLOATING)) continue;

        int32_t tmp_y = child->coords.y2 + ltd_obj_get_style_margin_bottom(child, LTD_PART_MAIN);
        child_res = MAX2(child_res, tmp_y);
    }

    int32_t space_top = ltd_obj_get_style_space_top(obj, LTD_PART_MAIN);
    int32_t space_bottom = ltd_obj_get_style_space_bottom(obj, LTD_PART_MAIN);

    if(child_res != LTD_COORD_MIN) {
        child_res -= (obj->coords.y2 - space_bottom);
    }

    int32_t self_h = ltd_obj_get_self_height(obj);
    self_h = self_h - (ltd_obj_get_height(obj) - space_top - space_bottom);
    self_h -= ltd_obj_get_scroll_y(obj);
    return MAX2(child_res, self_h);
}

int32_t ltd_obj_get_scroll_left(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    /*Normally can't scroll the object out on the left.
     *So simply use the current scroll position as "left size"*/
    if(ltd_obj_get_style_base_dir(obj, LTD_PART_MAIN) != LTD_BASE_DIR_RTL) {
        if(obj->spec_attr == NULL) return 0;
        return -obj->spec_attr->scroll.x;
    }

    /*With RTL base direction scrolling the left is normal so find the left most coordinate*/
    int32_t space_right = ltd_obj_get_style_space_right(obj, LTD_PART_MAIN);
    int32_t space_left = ltd_obj_get_style_space_left(obj, LTD_PART_MAIN);

    int32_t child_res = 0;

    uint32_t i;
    int32_t x1 = LTD_COORD_MAX;
    uint32_t child_cnt = ltd_obj_get_child_count(obj);
    for(i = 0; i < child_cnt; i++) {
        ltd_obj_t * child = obj->spec_attr->children[i];
        if(ltd_obj_has_flag_any(child,  LTD_OBJ_FLAG_HIDDEN | LTD_OBJ_FLAG_FLOATING)) continue;

        int32_t tmp_x = child->coords.x1 - ltd_obj_get_style_margin_left(child, LTD_PART_MAIN);
        x1 = MIN2(x1, tmp_x);
    }

    if(x1 != LTD_COORD_MAX) {
        child_res = x1;
        child_res = (obj->coords.x1 + space_left) - child_res;
    }
    else {
        child_res = LTD_COORD_MIN;
    }

    int32_t self_w = ltd_obj_get_self_width(obj);
    self_w = self_w - (ltd_obj_get_width(obj) - space_right - space_left);
    self_w += ltd_obj_get_scroll_x(obj);

    return MAX2(child_res, self_w);
}

int32_t ltd_obj_get_scroll_right(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    /*With RTL base dir can't scroll to the object out on the right.
     *So simply use the current scroll position as "right size"*/
    if(ltd_obj_get_style_base_dir(obj, LTD_PART_MAIN) == LTD_BASE_DIR_RTL) {
        if(obj->spec_attr == NULL) return 0;
        return obj->spec_attr->scroll.x;
    }

    /*With other base direction (LTR) scrolling to the right is normal so find the right most coordinate*/
    int32_t child_res = LTD_COORD_MIN;
    uint32_t i;
    uint32_t child_cnt = ltd_obj_get_child_count(obj);
    for(i = 0; i < child_cnt; i++) {
        ltd_obj_t * child = obj->spec_attr->children[i];
        if(ltd_obj_has_flag_any(child,  LTD_OBJ_FLAG_HIDDEN | LTD_OBJ_FLAG_FLOATING)) continue;

        int32_t tmp_x = child->coords.x2 + ltd_obj_get_style_margin_right(child, LTD_PART_MAIN);
        child_res = MAX2(child_res, tmp_x);
    }

    int32_t space_right = ltd_obj_get_style_space_right(obj, LTD_PART_MAIN);
    int32_t space_left = ltd_obj_get_style_space_left(obj, LTD_PART_MAIN);

    if(child_res != LTD_COORD_MIN) {
        child_res -= (obj->coords.x2 - space_right);
    }

    int32_t self_w;
    self_w = ltd_obj_get_self_width(obj);
    self_w = self_w - (ltd_obj_get_width(obj) - space_right - space_left);
    self_w -= ltd_obj_get_scroll_x(obj);
    return MAX2(child_res, self_w);
}

void ltd_obj_get_scroll_end(ltd_obj_t * obj, ltd_point_t * end)
{
    ltd_anim_t * a;
    a = ltd_anim_get(obj, scroll_x_anim);
    end->x = a ? -a->end_value : ltd_obj_get_scroll_x(obj);

    a = ltd_anim_get(obj, scroll_y_anim);
    end->y = a ? -a->end_value : ltd_obj_get_scroll_y(obj);
}

/*=====================
 * Other functions
 *====================*/

void ltd_obj_scroll_by_bounded(ltd_obj_t * obj, int32_t dx, int32_t dy, ltd_anim_enable_t anim_en)
{
    if(dx == 0 && dy == 0) return;

    /*We need to know the final sizes for bound check*/
    ltd_obj_update_layout(obj);

    /*Don't let scroll more than naturally possible by the size of the content*/
    int32_t x_current = -ltd_obj_get_scroll_x(obj);
    int32_t x_bounded = x_current + dx;

    if(ltd_obj_get_style_base_dir(obj, LTD_PART_MAIN) != LTD_BASE_DIR_RTL) {
        if(x_bounded > 0) x_bounded = 0;
        if(x_bounded < 0) {
            int32_t  scroll_max = ltd_obj_get_scroll_left(obj) + ltd_obj_get_scroll_right(obj);
            if(scroll_max < 0) scroll_max = 0;

            if(x_bounded < -scroll_max) x_bounded = -scroll_max;
        }
    }
    else {
        if(x_bounded < 0) x_bounded = 0;
        if(x_bounded > 0) {
            int32_t  scroll_max = ltd_obj_get_scroll_left(obj) + ltd_obj_get_scroll_right(obj);
            if(scroll_max < 0) scroll_max = 0;

            if(x_bounded > scroll_max) x_bounded = scroll_max;
        }
    }

    /*Don't let scroll more than naturally possible by the size of the content*/
    int32_t y_current = -ltd_obj_get_scroll_y(obj);
    int32_t y_bounded = y_current + dy;

    if(y_bounded > 0) y_bounded = 0;
    if(y_bounded < 0) {
        int32_t  scroll_max = ltd_obj_get_scroll_top(obj) + ltd_obj_get_scroll_bottom(obj);
        if(scroll_max < 0) scroll_max = 0;
        if(y_bounded < -scroll_max) y_bounded = -scroll_max;
    }

    dx = x_bounded - x_current;
    dy = y_bounded - y_current;
    if(dx || dy) {
        ltd_obj_scroll_by(obj, dx, dy, anim_en);
    }
}

void ltd_obj_scroll_by(ltd_obj_t * obj, int32_t dx, int32_t dy, ltd_anim_enable_t anim_en)
{
    if(dx == 0 && dy == 0) return;
    if(anim_en == LTD_ANIM_ON) {
        ltd_display_t * d = ltd_obj_get_display(obj);
        ltd_anim_t a;
        ltd_anim_init(&a);
        ltd_anim_set_var(&a, obj);
        ltd_anim_set_completed_cb(&a, scroll_completed_completed_cb);

        if(dx) {
            uint32_t t = ltd_anim_speed_clamped((ltd_display_get_horizontal_resolution(d)) >> 1, SCROLL_ANIM_TIME_MIN,
                                               SCROLL_ANIM_TIME_MAX);
            ltd_anim_set_duration(&a, t);
            int32_t sx = ltd_obj_get_scroll_x(obj);
            ltd_anim_set_values(&a, -sx, -sx + dx);
            ltd_anim_set_exec_cb(&a, scroll_x_anim);
            ltd_anim_set_path_cb(&a, ltd_anim_path_ease_out);

            bool res;
            res = ltd_obj_send_event(obj, GUI_EVENT_SCROLL_BEGIN, &a);
            if(res != true) return;
            ltd_anim_start(&a);
        }

        if(dy) {
            uint32_t t = ltd_anim_speed_clamped((ltd_display_get_vertical_resolution(d)) >> 1, SCROLL_ANIM_TIME_MIN,
                                               SCROLL_ANIM_TIME_MAX);
            ltd_anim_set_duration(&a, t);
            int32_t sy = ltd_obj_get_scroll_y(obj);
            ltd_anim_set_values(&a, -sy, -sy + dy);
            ltd_anim_set_exec_cb(&a,  scroll_y_anim);
            ltd_anim_set_path_cb(&a, ltd_anim_path_ease_out);

            bool res;
            res = ltd_obj_send_event(obj, GUI_EVENT_SCROLL_BEGIN, &a);
            if(res != true) return;
            ltd_anim_start(&a);
        }
    }
    else {
        /*Remove pending animations*/
        ltd_anim_delete(obj, scroll_y_anim);
        ltd_anim_delete(obj, scroll_x_anim);

        bool res;
        res = ltd_obj_send_event(obj, GUI_EVENT_SCROLL_BEGIN, NULL);
        if(res != true) return;

        res = _ltd_obj_scroll_by_raw(obj, dx, dy);
        if(res != true) return;

        res = ltd_obj_send_event(obj, GUI_EVENT_SCROLL_END, NULL);
        if(res != true) return;
    }
}

void ltd_obj_scroll_to(ltd_obj_t * obj, int32_t x, int32_t y, ltd_anim_enable_t anim_en)
{
    ltd_obj_scroll_to_x(obj, x, anim_en);
    ltd_obj_scroll_to_y(obj, y, anim_en);
}

void ltd_obj_scroll_to_x(ltd_obj_t * obj, int32_t x, ltd_anim_enable_t anim_en)
{
    ltd_anim_delete(obj, scroll_x_anim);

    int32_t scroll_x = ltd_obj_get_scroll_x(obj);
    int32_t diff = -x + scroll_x;

    ltd_obj_scroll_by_bounded(obj, diff, 0, anim_en);
}

void ltd_obj_scroll_to_y(ltd_obj_t * obj, int32_t y, ltd_anim_enable_t anim_en)
{
    ltd_anim_delete(obj, scroll_y_anim);

    int32_t scroll_y = ltd_obj_get_scroll_y(obj);
    int32_t diff = -y + scroll_y;

    ltd_obj_scroll_by_bounded(obj, 0, diff, anim_en);
}

void ltd_obj_scroll_to_view(ltd_obj_t * obj, ltd_anim_enable_t anim_en)
{
    /*Be sure the screens layout is correct*/
    ltd_obj_update_layout(obj);

    ltd_point_t p = {0, 0};
    scroll_area_into_view(&obj->coords, obj, &p, anim_en);
}

void ltd_obj_scroll_to_view_recursive(ltd_obj_t * obj, ltd_anim_enable_t anim_en)
{
    /*Be sure the screens layout is correct*/
    ltd_obj_update_layout(obj);

    ltd_point_t p = {0, 0};
    ltd_obj_t * child = obj;
    ltd_obj_t * parent = ltd_obj_get_parent(child);
    while(parent) {
        scroll_area_into_view(&obj->coords, child, &p, anim_en);
        child = parent;
        parent = ltd_obj_get_parent(parent);
    }
}

bool _ltd_obj_scroll_by_raw(ltd_obj_t * obj, int32_t x, int32_t y)
{
    if(x == 0 && y == 0) return true;

    ltd_obj_allocate_spec_attr(obj);

    obj->spec_attr->scroll.x += x;
    obj->spec_attr->scroll.y += y;

    ltd_obj_move_children_by(obj, x, y, true);
    bool res = ltd_obj_send_event(obj, GUI_EVENT_SCROLL, NULL);
    if(res != true) return res;
    ltd_obj_invalidate(obj);
    return true;
}

bool ltd_obj_is_scrolling(const ltd_obj_t * obj)
{
    ltd_indev_t * indev = ltd_indev_get_next(NULL);
    while(indev) {
        if(ltd_indev_get_scroll_obj(indev) == obj) return true;
        indev = ltd_indev_get_next(indev);
    }

    return false;
}

void ltd_obj_update_snap(ltd_obj_t * obj, ltd_anim_enable_t anim_en)
{
    ltd_obj_update_layout(obj);
    ltd_point_t p;
    ltd_indev_scroll_get_snap_dist(obj, &p);
    ltd_obj_scroll_by(obj, p.x, p.y, anim_en);
}

void ltd_obj_get_scrollbar_area(ltd_obj_t * obj, ltd_area_t * hor_area, ltd_area_t * ver_area)
{
    ltd_area_set(hor_area, 0, 0, -1, -1);
    ltd_area_set(ver_area, 0, 0, -1, -1);

    if(ltd_obj_has_flag(obj, LTD_OBJ_FLAG_SCROLLABLE) == false) return;

    ltd_dir_t sm = ltd_obj_get_scrollbar_mode(obj);
    if(sm == LTD_SCROLLBAR_MODE_OFF)  return;

    /*If there is no indev scrolling this object but `mode==active` return*/
    ltd_indev_t * indev = ltd_indev_get_next(NULL);
    if(sm == LTD_SCROLLBAR_MODE_ACTIVE) {
        while(indev) {
            if(ltd_indev_get_scroll_obj(indev) == obj) break;
            indev = ltd_indev_get_next(indev);
        }
        if(indev == NULL)  return;
    }

    int32_t st = ltd_obj_get_scroll_top(obj);
    int32_t sb = ltd_obj_get_scroll_bottom(obj);
    int32_t sl = ltd_obj_get_scroll_left(obj);
    int32_t sr = ltd_obj_get_scroll_right(obj);

    ltd_dir_t dir = ltd_obj_get_scroll_dir(obj);

    bool ver_draw = false;
    if((dir & LTD_DIR_VER) &&
       ((sm == LTD_SCROLLBAR_MODE_ON) ||
        (sm == LTD_SCROLLBAR_MODE_AUTO && (st > 0 || sb > 0)) ||
        (sm == LTD_SCROLLBAR_MODE_ACTIVE && ltd_indev_get_scroll_dir(indev) == LTD_DIR_VER))) {
        ver_draw = true;
    }

    bool hor_draw = false;
    if((dir & LTD_DIR_HOR) &&
       ((sm == LTD_SCROLLBAR_MODE_ON) ||
        (sm == LTD_SCROLLBAR_MODE_AUTO && (sl > 0 || sr > 0)) ||
        (sm == LTD_SCROLLBAR_MODE_ACTIVE && ltd_indev_get_scroll_dir(indev) == LTD_DIR_HOR))) {
        hor_draw = true;
    }

    if(!hor_draw && !ver_draw) return;

    bool rtl = ltd_obj_get_style_base_dir(obj, LTD_PART_SCROLLBAR) == LTD_BASE_DIR_RTL;

    int32_t top_space = ltd_obj_get_style_pad_top(obj, LTD_PART_SCROLLBAR);
    int32_t bottom_space = ltd_obj_get_style_pad_bottom(obj, LTD_PART_SCROLLBAR);
    int32_t left_space = ltd_obj_get_style_pad_left(obj, LTD_PART_SCROLLBAR);
    int32_t right_space = ltd_obj_get_style_pad_right(obj, LTD_PART_SCROLLBAR);
    int32_t thickness = ltd_obj_get_style_width(obj, LTD_PART_SCROLLBAR);

    int32_t obj_h = ltd_obj_get_height(obj);
    int32_t obj_w = ltd_obj_get_width(obj);

    /*Space required for the vertical and horizontal scrollbars*/
    int32_t ver_reg_space = ver_draw ? thickness : 0;
    int32_t hor_req_space = hor_draw ? thickness : 0;
    int32_t rem;

    if(ltd_obj_get_style_bg_opa(obj, LTD_PART_SCROLLBAR) < LTD_OPA_MIN &&
       ltd_obj_get_style_border_opa(obj, LTD_PART_SCROLLBAR) < LTD_OPA_MIN) {
        return;
    }

    /*Draw vertical scrollbar if the mode is ON or can be scrolled in this direction*/
    int32_t content_h = obj_h + st + sb;
    if(ver_draw && content_h) {
        ver_area->y1 = obj->coords.y1;
        ver_area->y2 = obj->coords.y2;
        if(rtl) {
            ver_area->x1 = obj->coords.x1 + left_space;
            ver_area->x2 = ver_area->x1 + thickness - 1;
        }
        else {
            ver_area->x2 = obj->coords.x2 - right_space;
            ver_area->x1 = ver_area->x2 - thickness + 1;
        }

        int32_t sb_h = ((obj_h - top_space - bottom_space - hor_req_space) * obj_h) / content_h;
        sb_h = MAX2(sb_h, SCROLLBAR_MIN_SIZE);
        rem = (obj_h - top_space - bottom_space - hor_req_space) -
              sb_h;  /*Remaining size from the scrollbar track that is not the scrollbar itself*/
        int32_t scroll_h = content_h - obj_h; /*The size of the content which can be really scrolled*/
        if(scroll_h <= 0) {
            ver_area->y1 = obj->coords.y1 + top_space;
            ver_area->y2 = obj->coords.y2 - bottom_space - hor_req_space - 1;
        }
        else {
            int32_t sb_y = (rem * sb) / scroll_h;
            sb_y = rem - sb_y;

            ver_area->y1 = obj->coords.y1 + sb_y + top_space;
            ver_area->y2 = ver_area->y1 + sb_h - 1;
            if(ver_area->y1 < obj->coords.y1 + top_space) {
                ver_area->y1 = obj->coords.y1 + top_space;
                if(ver_area->y1 + SCROLLBAR_MIN_SIZE > ver_area->y2) {
                    ver_area->y2 = ver_area->y1 + SCROLLBAR_MIN_SIZE;
                }
            }
            if(ver_area->y2 > obj->coords.y2 - hor_req_space - bottom_space) {
                ver_area->y2 = obj->coords.y2 - hor_req_space - bottom_space;
                if(ver_area->y2 - SCROLLBAR_MIN_SIZE < ver_area->y1) {
                    ver_area->y1 = ver_area->y2 - SCROLLBAR_MIN_SIZE;
                }
            }
        }
    }

    /*Draw horizontal scrollbar if the mode is ON or can be scrolled in this direction*/
    int32_t content_w = obj_w + sl + sr;
    if(hor_draw && content_w) {
        hor_area->y2 = obj->coords.y2 - bottom_space;
        hor_area->y1 = hor_area->y2 - thickness + 1;
        hor_area->x1 = obj->coords.x1;
        hor_area->x2 = obj->coords.x2;

        int32_t sb_w = ((obj_w - left_space - right_space - ver_reg_space) * obj_w) / content_w;
        sb_w = MAX2(sb_w, SCROLLBAR_MIN_SIZE);
        rem = (obj_w - left_space - right_space - ver_reg_space) -
              sb_w;  /*Remaining size from the scrollbar track that is not the scrollbar itself*/
        int32_t scroll_w = content_w - obj_w; /*The size of the content which can be really scrolled*/
        if(scroll_w <= 0) {
            if(rtl) {
                hor_area->x1 = obj->coords.x1 + left_space + ver_reg_space - 1;
                hor_area->x2 = obj->coords.x2 - right_space;
            }
            else {
                hor_area->x1 = obj->coords.x1 + left_space;
                hor_area->x2 = obj->coords.x2 - right_space - ver_reg_space - 1;
            }
        }
        else {
            int32_t sb_x = (rem * sr) / scroll_w;
            sb_x = rem - sb_x;

            if(rtl) {
                hor_area->x1 = obj->coords.x1 + sb_x + left_space + ver_reg_space;
                hor_area->x2 = hor_area->x1 + sb_w - 1;
                if(hor_area->x1 < obj->coords.x1 + left_space + ver_reg_space) {
                    hor_area->x1 = obj->coords.x1 + left_space + ver_reg_space;
                    if(hor_area->x1 + SCROLLBAR_MIN_SIZE > hor_area->x2) {
                        hor_area->x2 = hor_area->x1 + SCROLLBAR_MIN_SIZE;
                    }
                }
                if(hor_area->x2 > obj->coords.x2 - right_space) {
                    hor_area->x2 = obj->coords.x2 - right_space;
                    if(hor_area->x2 - SCROLLBAR_MIN_SIZE < hor_area->x1) {
                        hor_area->x1 = hor_area->x2 - SCROLLBAR_MIN_SIZE;
                    }
                }
            }
            else {
                hor_area->x1 = obj->coords.x1 + sb_x + left_space;
                hor_area->x2 = hor_area->x1 + sb_w - 1;
                if(hor_area->x1 < obj->coords.x1 + left_space) {
                    hor_area->x1 = obj->coords.x1 + left_space;
                    if(hor_area->x1 + SCROLLBAR_MIN_SIZE > hor_area->x2) {
                        hor_area->x2 = hor_area->x1 + SCROLLBAR_MIN_SIZE;
                    }
                }
                if(hor_area->x2 > obj->coords.x2 - ver_reg_space - right_space) {
                    hor_area->x2 = obj->coords.x2 - ver_reg_space - right_space;
                    if(hor_area->x2 - SCROLLBAR_MIN_SIZE < hor_area->x1) {
                        hor_area->x1 = hor_area->x2 - SCROLLBAR_MIN_SIZE;
                    }
                }
            }
        }
    }
}

void ltd_obj_scrollbar_invalidate(ltd_obj_t * obj)
{
    ltd_area_t hor_area;
    ltd_area_t ver_area;
    ltd_obj_get_scrollbar_area(obj, &hor_area, &ver_area);

    if(ltd_area_get_size(&hor_area) <= 0 && ltd_area_get_size(&ver_area) <= 0) return;

    if(ltd_area_get_size(&hor_area) > 0) ltd_obj_invalidate_area(obj, &hor_area);
    if(ltd_area_get_size(&ver_area) > 0) ltd_obj_invalidate_area(obj, &ver_area);
}

void ltd_obj_readjust_scroll(ltd_obj_t * obj, ltd_anim_enable_t anim_en)
{
    /*Be sure the bottom side is not remains scrolled in*/
    /*With snapping the content can't be scrolled in*/
    if(ltd_obj_get_scroll_snap_y(obj) == LTD_SCROLL_SNAP_NONE) {
        int32_t st = ltd_obj_get_scroll_top(obj);
        int32_t sb = ltd_obj_get_scroll_bottom(obj);
        if(sb < 0 && st > 0) {
            sb = MIN2(st, -sb);
            ltd_obj_scroll_by(obj, 0, sb, anim_en);
        }
    }

    if(ltd_obj_get_scroll_snap_x(obj) == LTD_SCROLL_SNAP_NONE) {
        int32_t sl = ltd_obj_get_scroll_left(obj);
        int32_t sr = ltd_obj_get_scroll_right(obj);
        if(ltd_obj_get_style_base_dir(obj, LTD_PART_MAIN) != LTD_BASE_DIR_RTL) {
            /*Be sure the left side is not remains scrolled in*/
            if(sr < 0 && sl > 0) {
                sr = MIN2(sl, -sr);
                ltd_obj_scroll_by(obj, sr, 0, anim_en);
            }
        }
        else {
            /*Be sure the right side is not remains scrolled in*/
            if(sl < 0 && sr > 0) {
                sr = MIN2(sr, -sl);
                ltd_obj_scroll_by(obj, sl, 0, anim_en);
            }
        }
    }
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void scroll_x_anim(void * obj, int32_t v)
{
    _ltd_obj_scroll_by_raw(obj, v + ltd_obj_get_scroll_x(obj), 0);
}

static void scroll_y_anim(void * obj, int32_t v)
{
    _ltd_obj_scroll_by_raw(obj, 0, v + ltd_obj_get_scroll_y(obj));
}

static void scroll_completed_completed_cb(ltd_anim_t * a)
{
    ltd_obj_send_event(a->var, GUI_EVENT_SCROLL_END, NULL);
}

static void scroll_area_into_view(const ltd_area_t * area, ltd_obj_t * child, ltd_point_t * scroll_value,
                                  ltd_anim_enable_t anim_en)
{
    ltd_obj_t * parent = ltd_obj_get_parent(child);
    if(!ltd_obj_has_flag(parent, LTD_OBJ_FLAG_SCROLLABLE)) return;

    ltd_dir_t scroll_dir = ltd_obj_get_scroll_dir(parent);
    int32_t snap_goal = 0;
    int32_t act = 0;
    const ltd_area_t * area_tmp;

    int32_t y_scroll = 0;
    ltd_scroll_snap_t snap_y = ltd_obj_get_scroll_snap_y(parent);
    if(snap_y != LTD_SCROLL_SNAP_NONE) area_tmp = &child->coords;
    else area_tmp = area;

    int32_t stop = ltd_obj_get_style_space_top(parent, LTD_PART_MAIN);
    int32_t sbottom = ltd_obj_get_style_space_bottom(parent, LTD_PART_MAIN);
    int32_t top_diff = parent->coords.y1 + stop - area_tmp->y1 - scroll_value->y;
    int32_t bottom_diff = -(parent->coords.y2 - sbottom - area_tmp->y2 - scroll_value->y);
    int32_t parent_h = ltd_obj_get_height(parent) - stop - sbottom;
    if((top_diff >= 0 && bottom_diff >= 0)) y_scroll = 0;
    else if(top_diff > 0) {
        y_scroll = top_diff;
        /*Do not let scrolling in*/
        int32_t st = ltd_obj_get_scroll_top(parent);
        if(st - y_scroll < 0) y_scroll = 0;
    }
    else if(bottom_diff > 0) {
        y_scroll = -bottom_diff;
        /*Do not let scrolling in*/
        int32_t sb = ltd_obj_get_scroll_bottom(parent);
        if(sb + y_scroll < 0) y_scroll = 0;
    }

    switch(snap_y) {
        case LTD_SCROLL_SNAP_START:
            snap_goal = parent->coords.y1 + stop;
            act = area_tmp->y1 + y_scroll;
            y_scroll += snap_goal - act;
            break;
        case LTD_SCROLL_SNAP_END:
            snap_goal = parent->coords.y2 - sbottom;
            act = area_tmp->y2 + y_scroll;
            y_scroll += snap_goal - act;
            break;
        case LTD_SCROLL_SNAP_CENTER:
            snap_goal = parent->coords.y1 + stop + parent_h / 2;
            act = ltd_area_get_height(area_tmp) / 2 + area_tmp->y1 + y_scroll;
            y_scroll += snap_goal - act;
            break;
    }

    int32_t x_scroll = 0;
    ltd_scroll_snap_t snap_x = ltd_obj_get_scroll_snap_x(parent);
    if(snap_x != LTD_SCROLL_SNAP_NONE) area_tmp = &child->coords;
    else area_tmp = area;

    int32_t sleft = ltd_obj_get_style_space_left(parent, LTD_PART_MAIN);
    int32_t sright = ltd_obj_get_style_space_right(parent, LTD_PART_MAIN);
    int32_t left_diff = parent->coords.x1 + sleft - area_tmp->x1 - scroll_value->x;
    int32_t right_diff = -(parent->coords.x2 - sright - area_tmp->x2 - scroll_value->x);
    if((left_diff >= 0 && right_diff >= 0)) x_scroll = 0;
    else if(left_diff > 0) {
        x_scroll = left_diff;
        /*Do not let scrolling in*/
        int32_t sl = ltd_obj_get_scroll_left(parent);
        if(sl - x_scroll < 0) x_scroll = 0;
    }
    else if(right_diff > 0) {
        x_scroll = -right_diff;
        /*Do not let scrolling in*/
        int32_t sr = ltd_obj_get_scroll_right(parent);
        if(sr + x_scroll < 0) x_scroll = 0;
    }

    int32_t parent_w = ltd_obj_get_width(parent) - sleft - sright;
    switch(snap_x) {
        case LTD_SCROLL_SNAP_START:
            snap_goal = parent->coords.x1 + sleft;
            act = area_tmp->x1 + x_scroll;
            x_scroll += snap_goal - act;
            break;
        case LTD_SCROLL_SNAP_END:
            snap_goal = parent->coords.x2 - sright;
            act = area_tmp->x2 + x_scroll;
            x_scroll += snap_goal - act;
            break;
        case LTD_SCROLL_SNAP_CENTER:
            snap_goal = parent->coords.x1 + sleft + parent_w / 2;
            act = ltd_area_get_width(area_tmp) / 2 + area_tmp->x1 + x_scroll;
            x_scroll += snap_goal - act;
            break;
    }

    /*Remove any pending scroll animations.*/
    bool y_del = ltd_anim_delete(parent, scroll_y_anim);
    bool x_del = ltd_anim_delete(parent, scroll_x_anim);
    if(y_del || x_del) {
        bool res;
        res = ltd_obj_send_event(parent, GUI_EVENT_SCROLL_END, NULL);
        if(res != true) return;
    }

    if((scroll_dir & LTD_DIR_LEFT) == 0 && x_scroll < 0) x_scroll = 0;
    if((scroll_dir & LTD_DIR_RIGHT) == 0 && x_scroll > 0) x_scroll = 0;
    if((scroll_dir & LTD_DIR_TOP) == 0 && y_scroll < 0) y_scroll = 0;
    if((scroll_dir & LTD_DIR_BOTTOM) == 0 && y_scroll > 0) y_scroll = 0;

    scroll_value->x += anim_en == LTD_ANIM_OFF ? 0 : x_scroll;
    scroll_value->y += anim_en == LTD_ANIM_OFF ? 0 : y_scroll;
    ltd_obj_scroll_by(parent, x_scroll, y_scroll, anim_en);
}
