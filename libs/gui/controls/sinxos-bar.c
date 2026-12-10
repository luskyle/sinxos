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

#include "sinxos/gui/controls/sinxos-bar.h"

#ifdef CONFIG_USE_BAR

#include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/math/math.h"
#include "sinxos/gui/core/draw/sinxos-draw.h"
#include "sinxos/gui/core/misc/sinxos-anim.h"
#include "sinxos/gui/core/draw/sinxos-draw-mask.h"


#define MY_CLASS &sinxos_bar_class

/** hor. pad and ver. pad cannot make the indicator smaller than this [px]*/
#define SINXOS_BAR_SIZE_MIN  4

#define SINXOS_BAR_IS_ANIMATING(anim_struct) (((anim_struct).anim_state) != SINXOS_BAR_ANIM_STATE_INV)
#define SINXOS_BAR_GET_ANIM_VALUE(orig_value, anim_struct) (SINXOS_BAR_IS_ANIMATING(anim_struct) ? ((anim_struct).anim_end) : (orig_value))

/** Bar animation start value. (Not the real value of the Bar just indicates process animation)*/
#define SINXOS_BAR_ANIM_STATE_START 0

/** Bar animation end value.  (Not the real value of the Bar just indicates process animation)*/
#define SINXOS_BAR_ANIM_STATE_END   256

/** Mark no animation is in progress*/
#define SINXOS_BAR_ANIM_STATE_INV   -1

/** log2(SINXOS_BAR_ANIM_STATE_END) used to normalize data*/
#define SINXOS_BAR_ANIM_STATE_NORM  8


static void sinxos_bar_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_bar_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_bar_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);
static void draw_indic(sinxos_event_t * e);
static void sinxos_bar_set_value_with_anim(sinxos_obj_t * obj, int32_t new_value, int32_t * value_ptr, _sinxos_bar_anim_t * anim_info, sinxos_anim_enable_t en);
static void sinxos_bar_init_anim(sinxos_obj_t * bar, _sinxos_bar_anim_t * bar_anim);
static void sinxos_bar_anim(void * bar, int32_t value);
static void sinxos_bar_anim_completed(sinxos_anim_t * a);


const sinxos_obj_class_t sinxos_bar_class = {
    .constructor_cb = sinxos_bar_constructor,
    .destructor_cb = sinxos_bar_destructor,
    .event_cb = sinxos_bar_event,
    .width_def = CONFIG_DPI * 2,
    .height_def = CONFIG_DPI / 10,
    .instance_size = sizeof(sinxos_bar_t),
    .base_class = &sinxos_obj_class,
    .name = "bar",
};


sinxos_obj_t * sinxos_bar_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void sinxos_bar_set_value(sinxos_obj_t * obj, int32_t value, sinxos_anim_enable_t anim)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_bar_t * bar = (sinxos_bar_t *)obj;

    if(bar->cur_value == value) return;

    value = CLAMP(bar->min_value, value, bar->max_value);
    value = value < bar->start_value ? bar->start_value : value; /*Can't be smaller than the left value*/

    if(bar->cur_value == value) return;

    sinxos_bar_set_value_with_anim(obj, value, &bar->cur_value, &bar->cur_value_anim, anim);
}

void sinxos_bar_set_start_value(sinxos_obj_t * obj, int32_t value, sinxos_anim_enable_t anim)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_bar_t * bar = (sinxos_bar_t *)obj;

    if(bar->mode != SINXOS_BAR_MODE_RANGE) {
        return;
    }

    value = CLAMP(bar->min_value, value, bar->max_value);
    value = value > bar->cur_value ? bar->cur_value : value; /*Can't be greater than the right value*/

    if(bar->start_value == value) return;

    sinxos_bar_set_value_with_anim(obj, value, &bar->start_value, &bar->start_value_anim, anim);
}

void sinxos_bar_set_range(sinxos_obj_t * obj, int32_t min, int32_t max)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_bar_t * bar = (sinxos_bar_t *)obj;

    bar->val_reversed = min > max;

    int32_t real_min = bar->val_reversed ? max : min;
    int32_t real_max = bar->val_reversed ? min : max;
    if(bar->min_value == real_min && bar->max_value == real_max) return;

    bar->max_value = real_max;
    bar->min_value = real_min;

    if(sinxos_bar_get_mode(obj) != SINXOS_BAR_MODE_RANGE)
        bar->start_value = real_min;

    if(bar->cur_value > real_max) {
        bar->cur_value = real_max;
        sinxos_bar_set_value(obj, bar->cur_value, SINXOS_ANIM_OFF);
    }
    if(bar->cur_value < real_min) {
        bar->cur_value = real_min;
        sinxos_bar_set_value(obj, bar->cur_value, SINXOS_ANIM_OFF);
    }

    sinxos_obj_invalidate(obj);
}

void sinxos_bar_set_mode(sinxos_obj_t * obj, sinxos_bar_mode_t mode)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_bar_t * bar = (sinxos_bar_t *)obj;

    bar->mode = mode;
    if(bar->mode != SINXOS_BAR_MODE_RANGE) {
        bar->start_value = bar->min_value;
    }

    sinxos_obj_invalidate(obj);
}

/*=====================
 * Getter functions
 *====================*/

int32_t sinxos_bar_get_value(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_bar_t * bar = (sinxos_bar_t *)obj;

    return SINXOS_BAR_GET_ANIM_VALUE(bar->cur_value, bar->cur_value_anim);
}

int32_t sinxos_bar_get_start_value(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_bar_t * bar = (sinxos_bar_t *)obj;

    if(bar->mode != SINXOS_BAR_MODE_RANGE) return bar->min_value;

    return SINXOS_BAR_GET_ANIM_VALUE(bar->start_value, bar->start_value_anim);
}

int32_t sinxos_bar_get_min_value(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_bar_t * bar = (sinxos_bar_t *)obj;
    return bar->val_reversed ? bar->max_value : bar->min_value;
}

int32_t sinxos_bar_get_max_value(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_bar_t * bar = (sinxos_bar_t *)obj;

    return bar->val_reversed ? bar->min_value : bar->max_value;
}

sinxos_bar_mode_t sinxos_bar_get_mode(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_bar_t * bar = (sinxos_bar_t *)obj;

    return bar->mode;
}

bool sinxos_bar_is_symmetrical(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_bar_t * bar = (sinxos_bar_t *)obj;

    return  bar->mode == SINXOS_BAR_MODE_SYMMETRICAL && bar->min_value < 0 && bar->max_value > 0 &&
            bar->start_value == bar->min_value;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_bar_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_bar_t * bar = (sinxos_bar_t *)obj;
    bar->min_value = 0;
    bar->max_value = 100;
    bar->start_value = 0;
    bar->cur_value = 0;
    bar->indic_area.x1 = 0;
    bar->indic_area.x2 = 0;
    bar->indic_area.y1 = 0;
    bar->indic_area.y2 = 0;
    bar->mode = SINXOS_BAR_MODE_NORMAL;
    bar->val_reversed = false;

    sinxos_bar_init_anim(obj, &bar->cur_value_anim);
    sinxos_bar_init_anim(obj, &bar->start_value_anim);

    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_CHECKABLE);
    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_SCROLLABLE);
    sinxos_bar_set_value(obj, 0, SINXOS_ANIM_OFF);

    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void sinxos_bar_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_bar_t * bar = (sinxos_bar_t *)obj;

    sinxos_anim_delete(&bar->cur_value_anim, NULL);
    sinxos_anim_delete(&bar->start_value_anim, NULL);
}

static void draw_indic(sinxos_event_t * e)
{
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_bar_t * bar = (sinxos_bar_t *)obj;

    sinxos_layer_t * layer = sinxos_event_get_layer(e);

    sinxos_area_t bar_coords;
    sinxos_obj_get_coords(obj, &bar_coords);

    int32_t transf_w = sinxos_obj_get_style_transform_width(obj, SINXOS_PART_MAIN);
    int32_t transf_h = sinxos_obj_get_style_transform_height(obj, SINXOS_PART_MAIN);
    sinxos_area_increase(&bar_coords, transf_w, transf_h);
    int32_t barw = sinxos_area_get_width(&bar_coords);
    int32_t barh = sinxos_area_get_height(&bar_coords);
    int32_t range = bar->max_value - bar->min_value;

    /*Prevent division by 0*/
    if(range == 0) {
        range = 1;
    }

    bool hor = barw >= barh;
    bool sym = sinxos_bar_is_symmetrical(obj);

    /*Calculate the indicator area*/
    int32_t bg_left = sinxos_obj_get_style_pad_left(obj,     SINXOS_PART_MAIN);
    int32_t bg_right = sinxos_obj_get_style_pad_right(obj,   SINXOS_PART_MAIN);
    int32_t bg_top = sinxos_obj_get_style_pad_top(obj,       SINXOS_PART_MAIN);
    int32_t bg_bottom = sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_MAIN);

    /*Respect padding and minimum width/height too*/
    sinxos_area_copy(&bar->indic_area, &bar_coords);
    bar->indic_area.x1 += bg_left;
    bar->indic_area.x2 -= bg_right;
    bar->indic_area.y1 += bg_top;
    bar->indic_area.y2 -= bg_bottom;

    if(hor && sinxos_area_get_height(&bar->indic_area) < SINXOS_BAR_SIZE_MIN) {
        bar->indic_area.y1 = obj->coords.y1 + (barh / 2) - (SINXOS_BAR_SIZE_MIN / 2);
        bar->indic_area.y2 = bar->indic_area.y1 + SINXOS_BAR_SIZE_MIN;
    }
    else if(!hor && sinxos_area_get_width(&bar->indic_area) < SINXOS_BAR_SIZE_MIN) {
        bar->indic_area.x1 = obj->coords.x1 + (barw / 2) - (SINXOS_BAR_SIZE_MIN / 2);
        bar->indic_area.x2 = bar->indic_area.x1 + SINXOS_BAR_SIZE_MIN;
    }

    int32_t indic_max_w = sinxos_area_get_width(&bar->indic_area);
    int32_t indic_max_h = sinxos_area_get_height(&bar->indic_area);

    /*Calculate the indicator length*/
    int32_t anim_length = hor ? indic_max_w : indic_max_h;

    int32_t anim_cur_value_x, anim_start_value_x;

    int32_t * axis1, * axis2;
    int32_t (*indic_length_calc)(const sinxos_area_t * area);

    if(hor) {
        axis1 = &bar->indic_area.x1;
        axis2 = &bar->indic_area.x2;
        indic_length_calc = sinxos_area_get_width;
    }
    else {
        axis1 = &bar->indic_area.y1;
        axis2 = &bar->indic_area.y2;
        indic_length_calc = sinxos_area_get_height;
    }

    if(SINXOS_BAR_IS_ANIMATING(bar->start_value_anim)) {
        int32_t anim_start_value_start_x =
            (int32_t)((int32_t)anim_length * (bar->start_value_anim.anim_start - bar->min_value)) / range;
        int32_t anim_start_value_end_x =
            (int32_t)((int32_t)anim_length * (bar->start_value_anim.anim_end - bar->min_value)) / range;

        anim_start_value_x = (((anim_start_value_end_x - anim_start_value_start_x) * bar->start_value_anim.anim_state) /
                              SINXOS_BAR_ANIM_STATE_END);

        anim_start_value_x += anim_start_value_start_x;
    }
    else {
        anim_start_value_x = (int32_t)((int32_t)anim_length * (bar->start_value - bar->min_value)) / range;
    }

    if(SINXOS_BAR_IS_ANIMATING(bar->cur_value_anim)) {
        int32_t anim_cur_value_start_x =
            (int32_t)((int32_t)anim_length * (bar->cur_value_anim.anim_start - bar->min_value)) / range;
        int32_t anim_cur_value_end_x =
            (int32_t)((int32_t)anim_length * (bar->cur_value_anim.anim_end - bar->min_value)) / range;

        anim_cur_value_x = anim_cur_value_start_x + (((anim_cur_value_end_x - anim_cur_value_start_x) *
                                                      bar->cur_value_anim.anim_state) /
                                                     SINXOS_BAR_ANIM_STATE_END);
    }
    else {
        anim_cur_value_x = (int32_t)((int32_t)anim_length * (bar->cur_value - bar->min_value)) / range;
    }

    /**
     * The drawing direction of the bar can be reversed only when one of the two conditions(value inversion
     * or horizontal direction base dir is SINXOS_BASE_DIR_RTL) is met.
    */
    sinxos_base_dir_t base_dir = sinxos_obj_get_style_base_dir(obj, SINXOS_PART_MAIN);
    bool hor_need_reversed = hor && base_dir == SINXOS_BASE_DIR_RTL;
    bool reversed = bar->val_reversed ^ hor_need_reversed;

    if(reversed) {
        /*Swap axes*/
        int32_t * tmp;
        tmp = axis1;
        axis1 = axis2;
        axis2 = tmp;
        anim_cur_value_x = -anim_cur_value_x;
        anim_start_value_x = -anim_start_value_x;
    }

    /*Set the indicator length*/
    if(hor) {
        *axis2 = *axis1 + anim_cur_value_x;
        *axis1 += anim_start_value_x;
    }
    else {
        *axis1 = *axis2 - anim_cur_value_x + 1;
        *axis2 -= anim_start_value_x;
    }

    if(sym) {
        int32_t zero, shift;
        shift = (-bar->min_value * anim_length) / range;

        if(hor) {
            int32_t * left = reversed ? axis2 : axis1;
            int32_t * right = reversed ? axis1 : axis2;
            if(reversed)
                zero = *axis1 - shift + 1;
            else
                zero = *axis1 + shift;

            if(*axis2 > zero) {
                *right = *axis2;
                *left = zero;
            }
            else {
                *left = *axis2;
                *right = zero;
            }
        }
        else {
            int32_t * top = reversed ? axis2 : axis1;
            int32_t * bottom = reversed ? axis1 : axis2;
            if(reversed)
                zero = *axis2 + shift;
            else
                zero = *axis2 - shift + 1;

            if(*axis1 > zero) {
                *bottom = *axis1;
                *top = zero;
            }
            else {
                *top = *axis1;
                *bottom = zero;
            }
        }
    }

    /*Do not draw a zero length indicator but at least call the draw task event*/
    if(!sym && indic_length_calc(&bar->indic_area) <= 1) {
        sinxos_obj_send_event(obj, GUI_EVENT_DRAW_TASK_ADDED, NULL);
        return;
    }

    sinxos_area_t indic_area;
    sinxos_area_copy(&indic_area, &bar->indic_area);

    sinxos_draw_rect_dsc_t draw_rect_dsc;
    sinxos_draw_rect_dsc_init(&draw_rect_dsc);
    sinxos_obj_init_draw_rect_dsc(obj, SINXOS_PART_INDICATOR, &draw_rect_dsc);

    int32_t bg_radius = sinxos_obj_get_style_radius(obj, SINXOS_PART_MAIN);
    int32_t short_side = MIN2(barw, barh);
    if(bg_radius > short_side >> 1) bg_radius = short_side >> 1;

    int32_t indic_radius = draw_rect_dsc.radius;
    short_side = MIN2(sinxos_area_get_width(&bar->indic_area), sinxos_area_get_height(&bar->indic_area));
    if(indic_radius > short_side >> 1) indic_radius = short_side >> 1;

    /*Cases:
     * Simple:
     *   - indicator area is the same or smaller then the bg
     *   - indicator has the same or larger radius than the bg
     *   - what to do? just draw the indicator
     * Radius issue:
     *   - indicator area is the same or smaller then bg
     *   - indicator has smaller radius than the bg and the indicator overflows on the corners
     *   - what to do? draw the indicator on a layer and clip to bg radius
     * Larger indicator:
     *   - indicator area is the larger then the bg
     *   - radius doesn't matter
     *   - shadow doesn't matter
     *   - what to do? just draw the indicator
     * Shadow:
     *   - indicator area is the same or smaller then the bg
     *   - indicator has the same or larger radius than the bg (shadow needs to be drawn on strange clipped shape)
     *   - what to do? don't draw the shadow if the indicator is too small has strange shape
     * Gradient:
     *   - the indicator has a gradient
     *   - what to do? draw it on a bg sized layer clip the indicator are from the gradient
     *
     */

    bool gradient = false;
    if(hor && draw_rect_dsc.bg_grad.dir == SINXOS_GRAD_DIR_HOR) gradient = true;
    else if(!hor && draw_rect_dsc.bg_grad.dir == SINXOS_GRAD_DIR_VER) gradient = true;

    bool radius_issue = true;
    /*The indicator is fully drawn if it's larger than the bg*/
    if((bg_left < 0 || bg_right < 0 || bg_top < 0 || bg_bottom < 0)) radius_issue = false;
    else if(indic_radius >= bg_radius) radius_issue = false;
    else if(_sinxos_area_is_in(&indic_area, &bar_coords, bg_radius)) radius_issue = false;

    if(radius_issue || gradient) {
        if(!radius_issue) {
            /*Draw only the shadow*/
            sinxos_draw_rect_dsc_t draw_tmp_dsc = draw_rect_dsc;
            draw_tmp_dsc.border_opa = 0;
            draw_tmp_dsc.outline_opa = 0;
            draw_tmp_dsc.bg_opa = 0;
            draw_tmp_dsc.bg_image_opa = 0;
            sinxos_draw_rect(layer, &draw_tmp_dsc, &indic_area);
        }
        else {
            draw_rect_dsc.border_opa = 0;
            draw_rect_dsc.outline_opa = 0;
        }
        draw_rect_dsc.shadow_opa = 0;

        /*If clipped for any reason can the border, outline, and shadow
         *would be clipped and looked ugly so don't draw them*/
        sinxos_draw_rect_dsc_t draw_tmp_dsc = draw_rect_dsc;
        draw_tmp_dsc.border_opa = 0;
        draw_tmp_dsc.outline_opa = 0;
        draw_tmp_dsc.shadow_opa = 0;
        sinxos_area_t indic_draw_area = indic_area;
        if(gradient) {
            if(hor) {
                indic_draw_area.x1 = bar_coords.x1 + bg_left;
                indic_draw_area.x2 = bar_coords.x2 - bg_right;
            }
            else {
                indic_draw_area.y1 = bar_coords.y1 + bg_top;
                indic_draw_area.y2 = bar_coords.y2 - bg_bottom;
            }
            draw_tmp_dsc.radius = 0;
        }

        sinxos_layer_t * layer_indic = sinxos_draw_layer_create(layer, SINXOS_COLOR_FORMAT_ARGB8888, &indic_draw_area);

        sinxos_draw_rect(layer_indic, &draw_tmp_dsc, &indic_draw_area);

        sinxos_draw_mask_rect_dsc_t mask_dsc;
        sinxos_draw_mask_rect_dsc_init(&mask_dsc);
        if(radius_issue) {
            mask_dsc.area = bar_coords;
            mask_dsc.radius = bg_radius;
            sinxos_draw_mask_rect(layer_indic, &mask_dsc);
        }

        if(gradient) {
            mask_dsc.area = indic_area;
            mask_dsc.radius = indic_radius;
            sinxos_draw_mask_rect(layer_indic, &mask_dsc);
        }

        sinxos_draw_image_dsc_t layer_draw_dsc;
        sinxos_draw_image_dsc_init(&layer_draw_dsc);
        layer_draw_dsc.src = layer_indic;
        sinxos_draw_layer(layer, &layer_draw_dsc, &indic_draw_area);

        /*Add the border, outline, and shadow only to the indicator area.
         *They might have disabled if there is a radius_issue*/
        draw_tmp_dsc = draw_rect_dsc;
        draw_tmp_dsc.bg_opa = 0;
        draw_tmp_dsc.bg_image_opa = 0;
        sinxos_draw_rect(layer, &draw_tmp_dsc, &indic_area);
    }
    else {
        sinxos_draw_rect(layer, &draw_rect_dsc, &indic_area);
    }
}

static void sinxos_bar_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    bool res;

    /*Call the ancestor's event handler*/
    res = sinxos_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);

    if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {
        int32_t indic_size;
        indic_size = sinxos_obj_calculate_ext_draw_size(obj, SINXOS_PART_INDICATOR);

        /*Bg size is handled by sinxos_obj*/
        int32_t * s = sinxos_event_get_param(e);
        *s = MAX2(*s, indic_size);

        /*Calculate the indicator area*/
        int32_t bg_left = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN);
        int32_t bg_right = sinxos_obj_get_style_pad_right(obj, SINXOS_PART_MAIN);
        int32_t bg_top = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_MAIN);
        int32_t bg_bottom = sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_MAIN);

        int32_t pad = MIN4(bg_left, bg_right, bg_top, bg_bottom);
        if(pad < 0) {
            *s = *s - pad;
        }
    }
    else if(code == GUI_EVENT_PRESSED || code == GUI_EVENT_RELEASED) {
        sinxos_bar_t * bar = (sinxos_bar_t *)obj;
        sinxos_obj_invalidate_area(obj, &bar->indic_area);
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        draw_indic(e);
    }
}

static void sinxos_bar_anim(void * var, int32_t value)
{
    _sinxos_bar_anim_t * bar_anim = var;
    bar_anim->anim_state    = value;
    sinxos_obj_invalidate(bar_anim->bar);
}

static void sinxos_bar_anim_completed(sinxos_anim_t * a)
{
    _sinxos_bar_anim_t * var = a->var;
    sinxos_obj_t * obj = (sinxos_obj_t *)var->bar;
    sinxos_bar_t * bar = (sinxos_bar_t *)obj;

    var->anim_state = SINXOS_BAR_ANIM_STATE_INV;
    if(var == &bar->cur_value_anim)
        bar->cur_value = var->anim_end;
    else if(var == &bar->start_value_anim)
        bar->start_value = var->anim_end;
    sinxos_obj_invalidate(var->bar);
}

static void sinxos_bar_set_value_with_anim(sinxos_obj_t * obj, int32_t new_value, int32_t * value_ptr,
                                       _sinxos_bar_anim_t * anim_info, sinxos_anim_enable_t en)
{
    if(en == SINXOS_ANIM_OFF) {
        sinxos_anim_delete(anim_info, NULL);
        anim_info->anim_state = SINXOS_BAR_ANIM_STATE_INV;
        *value_ptr = new_value;
        sinxos_obj_invalidate((sinxos_obj_t *)obj);

        /*Stop the previous animation if it exists*/
        sinxos_anim_delete(anim_info, NULL);
        /*Reset animation state*/
        sinxos_bar_init_anim(obj, anim_info);
    }
    else {
        /*No animation in progress -> simply set the values*/
        if(anim_info->anim_state == SINXOS_BAR_ANIM_STATE_INV) {
            anim_info->anim_start = *value_ptr;
            anim_info->anim_end   = new_value;
        }
        /*Animation in progress. Start from the animation end value*/
        else {
            anim_info->anim_start = anim_info->anim_end;
            anim_info->anim_end   = new_value;
        }
        *value_ptr = new_value;
        /*Stop the previous animation if it exists*/
        sinxos_anim_delete(anim_info, NULL);

        sinxos_anim_t a;
        sinxos_anim_init(&a);
        sinxos_anim_set_var(&a, anim_info);
        sinxos_anim_set_exec_cb(&a, sinxos_bar_anim);
        sinxos_anim_set_values(&a, SINXOS_BAR_ANIM_STATE_START, SINXOS_BAR_ANIM_STATE_END);
        sinxos_anim_set_completed_cb(&a, sinxos_bar_anim_completed);
        sinxos_anim_set_duration(&a, sinxos_obj_get_style_anim_duration(obj, SINXOS_PART_MAIN));
        sinxos_anim_start(&a);
    }
}

static void sinxos_bar_init_anim(sinxos_obj_t * obj, _sinxos_bar_anim_t * bar_anim)
{
    bar_anim->bar = obj;
    bar_anim->anim_start = 0;
    bar_anim->anim_end = 0;
    bar_anim->anim_state = SINXOS_BAR_ANIM_STATE_INV;
}

#endif
