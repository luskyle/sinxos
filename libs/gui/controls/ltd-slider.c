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

#include "sinxos/gui/controls/ltd-slider.h"
#include "sinxos/assert.h"
#include "sinxos/string.h"
#include "sinxos/math/math.h"
#include "sinxos/gui/core/ltd-group.h"
#include "sinxos/gui/core/ltd-display.h"
#include "sinxos/gui/core/draw/ltd-draw.h"
#include "sinxos/gui/controls/ltd-image.h"
#include "sinxos/stdlib.h"

#ifdef CONFIG_USE_SLIDER

#define MY_CLASS &ltd_slider_class

#define LTD_SLIDER_KNOB_COORD(is_reversed, area) (is_reversed ? area.x1 : area.x2)
#define LTD_SLIDER_KNOB_COORD_VERTICAL(is_reversed, area) (is_reversed ? area.y2 : area.y1)

static void ltd_slider_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_slider_event(const ltd_obj_class_t * class_p, ltd_event_t * e);
static void position_knob(ltd_obj_t * obj, ltd_area_t * knob_area, const int32_t knob_size, const bool hor);
static void draw_knob(ltd_event_t * e);
static bool is_slider_horizontal(ltd_obj_t * obj);
static void drag_start(ltd_obj_t * obj);
static void update_knob_pos(ltd_obj_t * obj, bool check_drag);

/**********************
 *  STATIC VARIABLES
 **********************/
const ltd_obj_class_t ltd_slider_class = {
    .constructor_cb = ltd_slider_constructor,
    .event_cb = ltd_slider_event,
    .editable = LTD_OBJ_CLASS_EDITABLE_TRUE,
    .group_def = LTD_OBJ_CLASS_GROUP_DEF_TRUE,
    .instance_size = sizeof(ltd_slider_t),
    .base_class = &ltd_bar_class,
    .name = "slider",
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

ltd_obj_t * ltd_slider_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

bool ltd_slider_is_dragged(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_slider_t * slider = (ltd_slider_t *)obj;

    return slider->dragging;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_slider_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_slider_t * slider = (ltd_slider_t *)obj;

    /*Initialize the allocated 'slider'*/
    slider->value_to_set = NULL;
    slider->dragging = 0U;
    slider->left_knob_focus = 0U;

    ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_SCROLL_CHAIN_HOR);
    ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_SCROLLABLE);
    ltd_obj_add_flag(obj, LTD_OBJ_FLAG_SCROLL_ON_FOCUS);
    ltd_obj_set_ext_click_area(obj, LTD_DPX(8));
}

static void ltd_slider_event(const ltd_obj_class_t * class_p, ltd_event_t * e)
{
    bool res;

    /*Call the ancestor's event handler*/
    res = ltd_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_slider_t * slider = (ltd_slider_t *)obj;
    ltd_slider_mode_t type = ltd_slider_get_mode(obj);

    /*Advanced hit testing: react only on dragging the knob(s)*/
    if(code == GUI_EVENT_PRESSED) {
        /*Save the pressed coordinates*/
        ltd_indev_get_point(ltd_indev_active(), &slider->pressed_point);
        ltd_obj_transform_point(obj, &slider->pressed_point, true, true);
    }
    else if(code == GUI_EVENT_PRESSING) {
        update_knob_pos(obj, true);
    }
    else if(code == GUI_EVENT_RELEASED || code == GUI_EVENT_PRESS_LOST) {
        update_knob_pos(obj, false);
        slider->dragging = false;
        slider->value_to_set = NULL;

        ltd_obj_invalidate(obj);

        /*Leave edit mode if released. (No need to wait for LONG_PRESS)*/
        ltd_group_t * g   = ltd_obj_get_group(obj);
        bool editing     = ltd_group_get_editing(g);
        ltd_indev_type_t indev_type = ltd_indev_get_type(ltd_indev_active());
        if(indev_type == LTD_INDEV_TYPE_ENCODER) {
            if(editing) {
                if(ltd_slider_get_mode(obj) == LTD_SLIDER_MODE_RANGE) {
                    if(slider->left_knob_focus == 0) slider->left_knob_focus = 1;
                    else {
                        slider->left_knob_focus = 0;
                        ltd_group_set_editing(g, false);
                    }
                }
                else {
                    ltd_group_set_editing(g, false);
                }
            }
        }
        else if(indev_type == LTD_INDEV_TYPE_POINTER) {
            if(is_slider_horizontal(obj)) ltd_obj_add_flag(obj, LTD_OBJ_FLAG_SCROLL_CHAIN_VER);
            else  ltd_obj_add_flag(obj, LTD_OBJ_FLAG_SCROLL_CHAIN_HOR);
        }
    }
    else if(code == GUI_EVENT_FOCUSED) {
        ltd_indev_type_t indev_type = ltd_indev_get_type(ltd_indev_active());
        if(indev_type == LTD_INDEV_TYPE_ENCODER || indev_type == LTD_INDEV_TYPE_KEYPAD) {
            slider->left_knob_focus = 0;
        }
    }
    else if(code == GUI_EVENT_SIZE_CHANGED) {
        if(is_slider_horizontal(obj)) {
            ltd_obj_add_flag(obj, LTD_OBJ_FLAG_SCROLL_CHAIN_VER);
            ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_SCROLL_CHAIN_HOR);
        }
        else {
            ltd_obj_add_flag(obj, LTD_OBJ_FLAG_SCROLL_CHAIN_HOR);
            ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_SCROLL_CHAIN_VER);
        }
        ltd_obj_refresh_ext_draw_size(obj);
    }
    else if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {
        int32_t knob_left = ltd_obj_get_style_pad_left(obj, LTD_PART_KNOB);
        int32_t knob_right = ltd_obj_get_style_pad_right(obj, LTD_PART_KNOB);
        int32_t knob_top = ltd_obj_get_style_pad_top(obj, LTD_PART_KNOB);
        int32_t knob_bottom = ltd_obj_get_style_pad_bottom(obj, LTD_PART_KNOB);

        /*The smaller size is the knob diameter*/
        int32_t trans_w = ltd_obj_get_style_transform_width(obj, LTD_PART_KNOB);
        int32_t trans_h = ltd_obj_get_style_transform_height(obj, LTD_PART_KNOB);
        int32_t knob_size = MIN2(ltd_obj_get_width(obj) + 2 * trans_w, ltd_obj_get_height(obj) + 2 * trans_h) >> 1;
        knob_size += MAX2(MAX2(knob_left, knob_right), MAX2(knob_bottom, knob_top));
        knob_size += 2;         /*For rounding error*/
        knob_size += ltd_obj_calculate_ext_draw_size(obj, LTD_PART_KNOB);

        /*Indic. size is handled by bar*/
        int32_t * s = ltd_event_get_param(e);
        *s  = MAX2(*s, knob_size);

    }
    else if(code == GUI_EVENT_KEY) {
        uint32_t c = ltd_event_get_key(e);

        if(c == LTD_KEY_RIGHT || c == LTD_KEY_UP) {
            if(!slider->left_knob_focus) ltd_slider_set_value(obj, ltd_slider_get_value(obj) + 1, LTD_ANIM_ON);
            else ltd_slider_set_left_value(obj, ltd_slider_get_left_value(obj) + 1, LTD_ANIM_ON);
        }
        else if(c == LTD_KEY_LEFT || c == LTD_KEY_DOWN) {
            if(!slider->left_knob_focus) ltd_slider_set_value(obj, ltd_slider_get_value(obj) - 1, LTD_ANIM_ON);
            else ltd_slider_set_left_value(obj, ltd_slider_get_left_value(obj) - 1, LTD_ANIM_ON);
        }
        else {
            return;
        }

        res = ltd_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
        if(res != true) return;
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        draw_knob(e);
    }
}

static void draw_knob(ltd_event_t * e)
{
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_slider_t * slider = (ltd_slider_t *)obj;
    ltd_layer_t * layer = ltd_event_get_layer(e);

    const bool is_rtl = LTD_BASE_DIR_RTL == ltd_obj_get_style_base_dir(obj, LTD_PART_MAIN);
    const bool is_horizontal = is_slider_horizontal(obj);
    const bool is_reversed = slider->bar.val_reversed ^ (is_rtl && is_horizontal);

    ltd_area_t knob_area;
    int32_t knob_size;
    bool is_symmetrical = ltd_slider_is_symmetrical(obj);

    if(is_horizontal) {
        knob_size = ltd_obj_get_height(obj);
        if(is_symmetrical &&
           slider->bar.cur_value < 0) knob_area.x1 = LTD_SLIDER_KNOB_COORD(!is_reversed, slider->bar.indic_area);
        else knob_area.x1 = LTD_SLIDER_KNOB_COORD(is_reversed, slider->bar.indic_area);
    }
    else {
        knob_size = ltd_obj_get_width(obj);
        if(is_symmetrical &&
           slider->bar.cur_value < 0) knob_area.y1 =  LTD_SLIDER_KNOB_COORD_VERTICAL(!is_reversed, slider->bar.indic_area);
        else knob_area.y1 = LTD_SLIDER_KNOB_COORD_VERTICAL(is_reversed, slider->bar.indic_area);
    }
    ltd_draw_rect_dsc_t knob_rect_dsc;
    ltd_draw_rect_dsc_init(&knob_rect_dsc);
    ltd_obj_init_draw_rect_dsc(obj, LTD_PART_KNOB, &knob_rect_dsc);
    /* Update knob area with knob style */
    position_knob(obj, &knob_area, knob_size, is_horizontal);
    /* Update right knob area with calculated knob area */
    ltd_area_copy(&slider->right_knob_area, &knob_area);

    if(ltd_slider_get_mode(obj) != LTD_SLIDER_MODE_RANGE) {
        ltd_draw_rect(layer, &knob_rect_dsc, &slider->right_knob_area);
    }
    else {
        /*Save the draw part_draw_dsc. because it can be modified in the event*/
        ltd_draw_rect_dsc_t knob_rect_dsc_tmp;
        memcpy(&knob_rect_dsc_tmp, &knob_rect_dsc, sizeof(ltd_draw_rect_dsc_t));
        /* Draw the right knob */
        ltd_draw_rect(layer, &knob_rect_dsc, &slider->right_knob_area);

        /*Calculate the second knob area*/
        if(is_horizontal) {
            /*use !is_reversed to get the other knob*/
            knob_area.x1 = LTD_SLIDER_KNOB_COORD(!is_reversed, slider->bar.indic_area);
        }
        else {
            knob_area.y1 = LTD_SLIDER_KNOB_COORD_VERTICAL(!is_reversed, slider->bar.indic_area);
        }
        position_knob(obj, &knob_area, knob_size, is_horizontal);
        ltd_area_copy(&slider->left_knob_area, &knob_area);

        memcpy(&knob_rect_dsc, &knob_rect_dsc_tmp, sizeof(ltd_draw_rect_dsc_t));

        ltd_draw_rect(layer, &knob_rect_dsc, &slider->left_knob_area);
    }
}

static void position_knob(ltd_obj_t * obj, ltd_area_t * knob_area, const int32_t knob_size, const bool hor)
{
    if(hor) {
        knob_area->x1 -= (knob_size >> 1);
        knob_area->x2 = knob_area->x1 + knob_size - 1;
        knob_area->y1 = obj->coords.y1;
        knob_area->y2 = obj->coords.y2;
    }
    else {
        knob_area->y1 -= (knob_size >> 1);
        knob_area->y2 = knob_area->y1 + knob_size - 1;
        knob_area->x1 = obj->coords.x1;
        knob_area->x2 = obj->coords.x2;
    }

    int32_t knob_left = ltd_obj_get_style_pad_left(obj, LTD_PART_KNOB);
    int32_t knob_right = ltd_obj_get_style_pad_right(obj, LTD_PART_KNOB);
    int32_t knob_top = ltd_obj_get_style_pad_top(obj, LTD_PART_KNOB);
    int32_t knob_bottom = ltd_obj_get_style_pad_bottom(obj, LTD_PART_KNOB);

    int32_t transf_w = ltd_obj_get_style_transform_width(obj, LTD_PART_KNOB);
    int32_t transf_h = ltd_obj_get_style_transform_height(obj, LTD_PART_KNOB);

    /*Apply the paddings on the knob area*/
    knob_area->x1 -= knob_left + transf_w;
    knob_area->x2 += knob_right + transf_w;
    knob_area->y1 -= knob_top + transf_h;
    knob_area->y2 += knob_bottom + transf_h;
}

static bool is_slider_horizontal(ltd_obj_t * obj)
{
    return ltd_obj_get_width(obj) >= ltd_obj_get_height(obj);
}

static void drag_start(ltd_obj_t * obj)
{
    ltd_slider_t * slider = (ltd_slider_t *)obj;
    ltd_slider_mode_t mode = ltd_slider_get_mode(obj);
    ltd_point_t p;
    slider->dragging = true;
    if(mode == LTD_SLIDER_MODE_NORMAL || mode == LTD_SLIDER_MODE_SYMMETRICAL) {
        slider->value_to_set = &slider->bar.cur_value;
    }
    else if(mode == LTD_SLIDER_MODE_RANGE) {
        ltd_indev_get_point(ltd_indev_active(), &p);
        ltd_obj_transform_point(obj, &p, true, true);
        const bool is_rtl = LTD_BASE_DIR_RTL == ltd_obj_get_style_base_dir(obj, LTD_PART_MAIN);
        const bool is_horizontal = is_slider_horizontal(obj);
        const bool is_reversed = slider->bar.val_reversed ^ (is_rtl && is_horizontal);
        int32_t dist_left, dist_right;
        if(is_horizontal) {
            if((!is_reversed && p.x > slider->right_knob_area.x2) || (is_reversed && p.x < slider->right_knob_area.x1)) {
                slider->value_to_set = &slider->bar.cur_value;
            }
            else if((!is_reversed && p.x < slider->left_knob_area.x1) || (is_reversed && p.x > slider->left_knob_area.x2)) {
                slider->value_to_set = &slider->bar.start_value;
            }
            else {
                /*Calculate the distance from each knob*/
                dist_left = abs((slider->left_knob_area.x1 + (slider->left_knob_area.x2 - slider->left_knob_area.x1) / 2) - p.x);
                dist_right = abs((slider->right_knob_area.x1 + (slider->right_knob_area.x2 - slider->right_knob_area.x1) / 2) - p.x);
                /*Use whichever one is closer*/
                if(dist_right < dist_left) {
                    slider->value_to_set = &slider->bar.cur_value;
                    slider->left_knob_focus = 0;
                }
                else {
                    slider->value_to_set = &slider->bar.start_value;
                    slider->left_knob_focus = 1;
                }
            }
        }
        else {
            if((!is_reversed && p.y < slider->right_knob_area.y1) || (is_reversed && p.y > slider->right_knob_area.y2)) {
                slider->value_to_set = &slider->bar.cur_value;
            }
            else if((!is_reversed && p.y > slider->left_knob_area.y2) || (is_reversed && p.y < slider->left_knob_area.y1)) {
                slider->value_to_set = &slider->bar.start_value;
            }
            else {
                /*Calculate the distance from each knob*/
                dist_left = abs((slider->left_knob_area.y1 + (slider->left_knob_area.y2 - slider->left_knob_area.y1) / 2) - p.y);
                dist_right = abs((slider->right_knob_area.y1 + (slider->right_knob_area.y2 - slider->right_knob_area.y1) / 2) - p.y);

                /*Use whichever one is closer*/
                if(dist_right < dist_left) {
                    slider->value_to_set = &slider->bar.cur_value;
                    slider->left_knob_focus = 0;
                }
                else {
                    slider->value_to_set = &slider->bar.start_value;
                    slider->left_knob_focus = 1;
                }
            }
        }
    }
}

static void update_knob_pos(ltd_obj_t * obj, bool check_drag)
{
    ltd_slider_t * slider = (ltd_slider_t *)obj;
    ltd_indev_t * indev = ltd_indev_active();
    if(ltd_indev_get_type(indev) != LTD_INDEV_TYPE_POINTER)
        return;
    if(ltd_indev_get_scroll_obj(indev) != NULL)
        return;

    ltd_point_t p;
    ltd_indev_get_point(indev, &p);
    ltd_obj_transform_point(obj, &p, true, true);

    bool is_hor = is_slider_horizontal(obj);

    if(check_drag && !slider->dragging) {
        int32_t ofs = is_hor ? (p.x - slider->pressed_point.x) : (p.y - slider->pressed_point.y);

        /*Stop processing when offset is below scroll_limit*/
        if(abs(ofs) < indev->scroll_limit) {
            return;
        }
    }

    if(!slider->value_to_set) {
        /*Ready to start drag*/
        drag_start(obj);
    }

    int32_t new_value = 0;
    const int32_t range = slider->bar.max_value - slider->bar.min_value;
    const bool is_rtl = LTD_BASE_DIR_RTL == ltd_obj_get_style_base_dir(obj, LTD_PART_MAIN);
    const bool is_horizontal = is_slider_horizontal(obj);
    const bool is_reversed = slider->bar.val_reversed ^ (is_rtl && is_horizontal);

    if(is_hor) {
        const int32_t bg_left = ltd_obj_get_style_pad_left(obj, LTD_PART_MAIN);
        const int32_t bg_right = ltd_obj_get_style_pad_right(obj, LTD_PART_MAIN);
        const int32_t w = ltd_obj_get_width(obj);
        const int32_t indic_w = w - bg_left - bg_right;

        if(is_reversed) {
            /*Make the point relative to the indicator*/
            new_value = (obj->coords.x2 - bg_right) - p.x;
        }
        else {
            /*Make the point relative to the indicator*/
            new_value = p.x - (obj->coords.x1 + bg_left);
        }
        if(indic_w) {
            new_value = (new_value * range + indic_w / 2) / indic_w;
            new_value += slider->bar.min_value;
        }
    }
    else {
        const int32_t bg_top = ltd_obj_get_style_pad_top(obj, LTD_PART_MAIN);
        const int32_t bg_bottom = ltd_obj_get_style_pad_bottom(obj, LTD_PART_MAIN);
        const int32_t h = ltd_obj_get_height(obj);
        const int32_t indic_h = h - bg_bottom - bg_top;

        if(is_reversed) {
            /*Make the point relative to the indicator*/
            new_value = p.y - (obj->coords.y1 + bg_top);
        }
        else {
            /*Make the point relative to the indicator*/
            new_value = p.y - (obj->coords.y2 + bg_bottom);
            new_value = -new_value;
        }
        new_value = (new_value * range + indic_h / 2) / indic_h;
        new_value += slider->bar.min_value;
    }

    int32_t real_max_value = slider->bar.max_value;
    int32_t real_min_value = slider->bar.min_value;
    /*Figure out the min. and max. for this mode*/
    if(slider->value_to_set == &slider->bar.start_value) {
        real_max_value = slider->bar.cur_value;
    }
    else {
        real_min_value = slider->bar.start_value;
    }

    new_value = CLAMP(real_min_value, new_value, real_max_value);
    if(*slider->value_to_set != new_value) {
        *slider->value_to_set = new_value;
        if(is_hor)
            ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_SCROLL_CHAIN_VER);
        else
            ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_SCROLL_CHAIN_HOR);

        ltd_obj_invalidate(obj);
        bool res = ltd_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
        if(res != true)
            return;
    }
}

#endif
