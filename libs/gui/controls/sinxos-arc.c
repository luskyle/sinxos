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

#include "sinxos/gui/controls/sinxos-arc.h"
#include "sinxos/gui/core/sinxos-group.h"
#include "sinxos/gui/core/draw/sinxos-draw-arc.h"
#include "sinxos/math/math.h"
#include "sinxos/gui/input/sinxos-indev.h"

#ifdef CONFIG_USE_ARC

#define MY_CLASS &sinxos_arc_class

#define VALUE_UNSET INT16_MIN
#define CLICK_OUTSIDE_BG_ANGLES ((uint32_t) 0x00U)
#define CLICK_INSIDE_BG_ANGLES  ((uint32_t) 0x01U)
#define CLICK_CLOSER_TO_MAX_END ((uint32_t) 0x00U)
#define CLICK_CLOSER_TO_MIN_END ((uint32_t) 0x01U)


static void sinxos_arc_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_arc_draw(sinxos_event_t * e);
static void sinxos_arc_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);
static void inv_arc_area(sinxos_obj_t * arc, sinxos_value_precise_t start_angle, sinxos_value_precise_t end_angle, sinxos_part_t part);
static void inv_knob_area(sinxos_obj_t * obj);
static void get_center(const sinxos_obj_t * obj, sinxos_point_t * center, int32_t * arc_r);
static sinxos_value_precise_t get_angle(const sinxos_obj_t * obj);
static void get_knob_area(sinxos_obj_t * arc, const sinxos_point_t * center, int32_t r, sinxos_area_t * knob_area);
static void value_update(sinxos_obj_t * arc);
static int32_t knob_get_extra_size(sinxos_obj_t * obj);
static bool sinxos_arc_angle_within_bg_bounds(sinxos_obj_t * obj, const sinxos_value_precise_t angle, const sinxos_value_precise_t tolerance_deg);


const sinxos_obj_class_t sinxos_arc_class  = {
    .constructor_cb = sinxos_arc_constructor,
    .event_cb = sinxos_arc_event,
    .instance_size = sizeof(sinxos_arc_t),
    .editable = SINXOS_OBJ_CLASS_EDITABLE_TRUE,
    .base_class = &sinxos_obj_class,
    .name = "arc",
};


sinxos_obj_t * sinxos_arc_create(sinxos_obj_t * parent)
{
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

/*======================
 * Add/remove functions
 *=====================*/

/*
 * New object specific "add" or "remove" functions come here
 */

/*=====================
 * Setter functions
 *====================*/

void sinxos_arc_set_start_angle(sinxos_obj_t * obj, sinxos_value_precise_t start)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_arc_t * arc = (sinxos_arc_t *)obj;

    if(start > 360) start -= 360;

    sinxos_value_precise_t old_delta = arc->indic_angle_end - arc->indic_angle_start;
    sinxos_value_precise_t new_delta = arc->indic_angle_end - start;

    if(old_delta < 0) old_delta = 360 + old_delta;
    if(new_delta < 0) new_delta = 360 + new_delta;

    if(fabsf(new_delta - old_delta) > 180)  sinxos_obj_invalidate(obj);
    else if(new_delta < old_delta) inv_arc_area(obj, arc->indic_angle_start, start, SINXOS_PART_INDICATOR);
    else if(old_delta < new_delta) inv_arc_area(obj, start, arc->indic_angle_start, SINXOS_PART_INDICATOR);

    inv_knob_area(obj);

    arc->indic_angle_start = start;

    inv_knob_area(obj);
}

void sinxos_arc_set_end_angle(sinxos_obj_t * obj, sinxos_value_precise_t end)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_arc_t * arc = (sinxos_arc_t *)obj;
    if(end > 360) end -= 360;

    sinxos_value_precise_t old_delta = arc->indic_angle_end - arc->indic_angle_start;
    sinxos_value_precise_t new_delta = end - arc->indic_angle_start;

    if(old_delta < 0) old_delta = 360 + old_delta;
    if(new_delta < 0) new_delta = 360 + new_delta;

    if(fabsf(new_delta - old_delta) > 180)  sinxos_obj_invalidate(obj);
    else if(new_delta < old_delta) inv_arc_area(obj, end, arc->indic_angle_end, SINXOS_PART_INDICATOR);
    else if(old_delta < new_delta) inv_arc_area(obj, arc->indic_angle_end, end, SINXOS_PART_INDICATOR);

    inv_knob_area(obj);

    arc->indic_angle_end = end;

    inv_knob_area(obj);
}

void sinxos_arc_set_angles(sinxos_obj_t * obj, sinxos_value_precise_t start, sinxos_value_precise_t end)
{
    sinxos_arc_set_end_angle(obj, end);
    sinxos_arc_set_start_angle(obj, start);
}

void sinxos_arc_set_bg_start_angle(sinxos_obj_t * obj, sinxos_value_precise_t start)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_arc_t * arc = (sinxos_arc_t *)obj;

    if(start > 360) start -= 360;

    sinxos_value_precise_t old_delta = arc->bg_angle_end - arc->bg_angle_start;
    sinxos_value_precise_t new_delta = arc->bg_angle_end - start;

    if(old_delta < 0) old_delta = 360 + old_delta;
    if(new_delta < 0) new_delta = 360 + new_delta;

    if(fabsf(new_delta - old_delta) > 180)  sinxos_obj_invalidate(obj);
    else if(new_delta < old_delta) inv_arc_area(obj, arc->bg_angle_start, start, SINXOS_PART_MAIN);
    else if(old_delta < new_delta) inv_arc_area(obj, start, arc->bg_angle_start, SINXOS_PART_MAIN);

    arc->bg_angle_start = start;

    value_update(obj);
}

void sinxos_arc_set_bg_end_angle(sinxos_obj_t * obj, sinxos_value_precise_t end)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_arc_t * arc = (sinxos_arc_t *)obj;

    if(end > 360) end -= 360;

    sinxos_value_precise_t old_delta = arc->bg_angle_end - arc->bg_angle_start;
    sinxos_value_precise_t new_delta = end - arc->bg_angle_start;

    if(old_delta < 0) old_delta = 360 + old_delta;
    if(new_delta < 0) new_delta = 360 + new_delta;

    if(fabsf(new_delta - old_delta) > 180)  sinxos_obj_invalidate(obj);
    else if(new_delta < old_delta) inv_arc_area(obj, end, arc->bg_angle_end, SINXOS_PART_MAIN);
    else if(old_delta < new_delta) inv_arc_area(obj, arc->bg_angle_end, end, SINXOS_PART_MAIN);

    arc->bg_angle_end = end;

    value_update(obj);
}

void sinxos_arc_set_bg_angles(sinxos_obj_t * obj, sinxos_value_precise_t start, sinxos_value_precise_t end)
{
    sinxos_arc_set_bg_end_angle(obj, end);
    sinxos_arc_set_bg_start_angle(obj, start);
}

void sinxos_arc_set_rotation(sinxos_obj_t * obj, int32_t rotation)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_arc_t * arc = (sinxos_arc_t *)obj;

    arc->rotation = rotation;

    sinxos_obj_invalidate(obj);
}

void sinxos_arc_set_mode(sinxos_obj_t * obj, sinxos_arc_mode_t type)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_arc_t * arc = (sinxos_arc_t *)obj;

    int32_t val = arc->value;

    arc->type = type;
    arc->value = -1; /** Force set_value handling*/

    sinxos_value_precise_t bg_midpoint, bg_end = arc->bg_angle_end;
    if(arc->bg_angle_end < arc->bg_angle_start) bg_end = arc->bg_angle_end + 360;

    switch(arc->type) {
        case SINXOS_ARC_MODE_SYMMETRICAL:
            bg_midpoint = (arc->bg_angle_start + bg_end) / 2;
            sinxos_arc_set_start_angle(obj, bg_midpoint);
            sinxos_arc_set_end_angle(obj, bg_midpoint);
            break;
        case SINXOS_ARC_MODE_REVERSE:
            sinxos_arc_set_end_angle(obj, arc->bg_angle_end);
            break;
        default: /** sinxos_arc_tYPE_NORMAL*/
            sinxos_arc_set_start_angle(obj, arc->bg_angle_start);
    }

    sinxos_arc_set_value(obj, val);
}

void sinxos_arc_set_value(sinxos_obj_t * obj, int32_t value)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_arc_t * arc = (sinxos_arc_t *)obj;

    if(arc->value == value) return;

    int32_t new_value;
    new_value = value > arc->max_value ? arc->max_value : value;
    new_value = new_value < arc->min_value ? arc->min_value : new_value;

    if(arc->value == new_value) return;
    arc->value = new_value;

    value_update(obj);
}

void sinxos_arc_set_range(sinxos_obj_t * obj, int32_t min, int32_t max)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_arc_t * arc = (sinxos_arc_t *)obj;

    if(arc->min_value == min && arc->max_value == max) return;

    arc->min_value = min;
    arc->max_value = max;

    if(arc->value < min) {
        arc->value = min;
    }
    if(arc->value > max) {
        arc->value = max;
    }

    value_update(obj); /*value has changed relative to the new range*/
}

void sinxos_arc_set_change_rate(sinxos_obj_t * obj, uint32_t rate)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_arc_t * arc = (sinxos_arc_t *)obj;

    arc->chg_rate = rate;
}

void sinxos_arc_set_knob_offset(sinxos_obj_t * obj, int32_t offset)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_arc_t * arc = (sinxos_arc_t *)obj;

    arc->knob_offset = offset;
}

/*=====================
 * Getter functions
 *====================*/

sinxos_value_precise_t sinxos_arc_get_angle_start(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    return ((sinxos_arc_t *) obj)->indic_angle_start;
}

sinxos_value_precise_t sinxos_arc_get_angle_end(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    return ((sinxos_arc_t *) obj)->indic_angle_end;
}

sinxos_value_precise_t sinxos_arc_get_bg_angle_start(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    return ((sinxos_arc_t *) obj)->bg_angle_start;
}

sinxos_value_precise_t sinxos_arc_get_bg_angle_end(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    return ((sinxos_arc_t *) obj)->bg_angle_end;
}

int32_t sinxos_arc_get_value(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    return ((sinxos_arc_t *) obj)->value;
}

int32_t sinxos_arc_get_min_value(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    return ((sinxos_arc_t *) obj)->min_value;
}

int32_t sinxos_arc_get_max_value(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    return ((sinxos_arc_t *) obj)->max_value;
}

sinxos_arc_mode_t sinxos_arc_get_mode(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    return ((sinxos_arc_t *) obj)->type;
}

int32_t sinxos_arc_get_rotation(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    return ((sinxos_arc_t *)obj)->rotation;
}

int32_t sinxos_arc_get_knob_offset(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    return ((sinxos_arc_t *)obj)->knob_offset;
}

/*=====================
 * Other functions
 *====================*/

void sinxos_arc_align_obj_to_angle(const sinxos_obj_t * obj, sinxos_obj_t * obj_to_align, int32_t r_offset)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(obj_to_align);

    sinxos_obj_update_layout(obj);

    sinxos_point_t center;
    int32_t arc_r;
    get_center(obj, &center, &arc_r);
    int32_t indic_width = sinxos_obj_get_style_arc_width(obj, SINXOS_PART_INDICATOR);
    int32_t indic_width_half = indic_width / 2;
    arc_r -= indic_width_half;
    arc_r += r_offset;

    int32_t angle = (int32_t)get_angle(obj);
    int32_t knob_x = (arc_r * trigo_sin(angle + 90)) >> TRIGO_SHIFT;
    int32_t knob_y = (arc_r * trigo_sin(angle)) >> TRIGO_SHIFT;
    sinxos_obj_align_to(obj_to_align, obj, SINXOS_ALIGN_CENTER, knob_x, knob_y);
}

void sinxos_arc_rotate_obj_to_angle(const sinxos_obj_t * obj, sinxos_obj_t * obj_to_rotate, int32_t r_offset)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(obj_to_rotate);

    sinxos_obj_update_layout(obj);

    sinxos_point_t center;
    int32_t arc_r;
    get_center(obj, &center, &arc_r);
    int32_t indic_width = sinxos_obj_get_style_arc_width(obj, SINXOS_PART_INDICATOR);
    int32_t indic_width_half = indic_width / 2;
    arc_r -= indic_width_half;

    arc_r += r_offset;
    sinxos_obj_align_to(obj_to_rotate, obj, SINXOS_ALIGN_CENTER, 0, -arc_r);

    sinxos_obj_update_layout(obj);

    int32_t angle = (int32_t)get_angle(obj);
    int32_t pivot_x = obj_to_rotate->coords.x1 - center.x;
    int32_t pivot_y = obj_to_rotate->coords.y1 - center.y;
    sinxos_obj_set_style_transform_pivot_x(obj_to_rotate, -pivot_x, 0);
    sinxos_obj_set_style_transform_pivot_y(obj_to_rotate, -pivot_y, 0);
    sinxos_obj_set_style_transform_rotation(obj_to_rotate, angle * 10 + 900, 0);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_arc_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_arc_t * arc = (sinxos_arc_t *)obj;

    /*Initialize the allocated 'ext'*/
    arc->rotation = 0;
    arc->bg_angle_start = 135;
    arc->bg_angle_end   = 45;
    arc->indic_angle_start = 135;
    arc->indic_angle_end   = 270;
    arc->type = SINXOS_ARC_MODE_NORMAL;
    arc->value = VALUE_UNSET;
    arc->min_close = 1;
    arc->min_value = 0;
    arc->max_value = 100;
    arc->dragging = false;
    arc->chg_rate = 720;
    arc->last_tick = sinxos_tick_get();
    arc->last_angle = arc->indic_angle_end;
    arc->in_out = CLICK_OUTSIDE_BG_ANGLES;

    sinxos_obj_add_flag(obj, SINXOS_OBJ_FLAG_CLICKABLE);
    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_SCROLL_CHAIN | SINXOS_OBJ_FLAG_SCROLLABLE);
    sinxos_obj_set_ext_click_area(obj, CONFIG_DPI / 10);

    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void sinxos_arc_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    bool res;

    /*Call the ancestor's event handler*/
    res = sinxos_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_arc_t * arc = (sinxos_arc_t *)obj;
    if(code == GUI_EVENT_PRESSING) {
        sinxos_indev_t * indev = sinxos_indev_active();
        if(indev == NULL) return;

        /*Handle only pointers here*/
        sinxos_indev_type_t indev_type = sinxos_indev_get_type(indev);
        if(indev_type != SINXOS_INDEV_TYPE_POINTER) return;

        sinxos_point_t p;
        sinxos_indev_get_point(indev, &p);

        /*Make point relative to the arc's center*/
        sinxos_point_t center;
        int32_t r;
        get_center(obj, &center, &r);

        p.x -= center.x;
        p.y -= center.y;

        /*Enter dragging mode if pressed out of the knob*/
        if(arc->dragging == false) {
            int32_t indic_width = sinxos_obj_get_style_arc_width(obj, SINXOS_PART_INDICATOR);
            r -= indic_width;
            /*Add some more sensitive area if there is no advanced git testing.
             * (Advanced hit testing is more precise)*/
            if(sinxos_obj_has_flag(obj, SINXOS_OBJ_FLAG_ADV_HITTEST)) {
                r -= indic_width;

            }
            else {
                r -= MAX2(r / 4, indic_width);
            }
            if(r < 1) r = 1;

            if(p.x * p.x + p.y * p.y > r * r) {
                arc->dragging = true;
                arc->last_tick = sinxos_tick_get(); /*Capture timestamp at dragging start*/
            }
        }

        /*It must be in "dragging" mode to turn the arc*/
        if(arc->dragging == false) return;

        /*No angle can be determined if exactly the middle of the arc is being pressed*/
        if(p.x == 0 && p.y == 0) return;

        /*Calculate the angle of the pressed point*/
        sinxos_value_precise_t angle;
        sinxos_value_precise_t bg_end = arc->bg_angle_end;
        if(arc->bg_angle_end < arc->bg_angle_start) {
            bg_end = arc->bg_angle_end + 360;
        }

        angle = atan2f(p.y, p.x);
        angle -= arc->rotation;
        angle -= arc->bg_angle_start;  /*Make the angle relative to the start angle*/

        /* If we click near the bg_angle_start the angle will be close to 360° instead of an small angle */
        if(angle < 0) angle += 360;

        const uint32_t circumference = (uint32_t)((2U * r * 314U) / 100U);  /* Equivalent to: 2r * 3.14, avoiding floats */
        const sinxos_value_precise_t tolerance_deg = (360 * sinxos_dpx(50U)) / circumference;
        const uint32_t min_close_prev = (uint32_t) arc->min_close;

        const bool is_angle_within_bg_bounds = sinxos_arc_angle_within_bg_bounds(obj, angle, tolerance_deg);
        if(!is_angle_within_bg_bounds) {
            return;
        }

        sinxos_value_precise_t deg_range = bg_end - arc->bg_angle_start;
        sinxos_value_precise_t last_angle_rel = arc->last_angle - arc->bg_angle_start;
        sinxos_value_precise_t delta_angle = angle - last_angle_rel;

        /*Do not allow big jumps (jumps bigger than 280°).
         *It's mainly to avoid jumping to the opposite end if the "dead" range between min. and max. is crossed.
         *Check which end was closer on the last valid press (arc->min_close) and prefer that end*/
        if(fabsf(delta_angle) > 280) {
            if(arc->min_close) angle = 0;
            else angle = deg_range;
        }
        /* Check if click was outside the background arc start and end angles */
        else if(CLICK_OUTSIDE_BG_ANGLES == arc->in_out) {
            if(arc->min_close) angle = -deg_range;
            else angle = deg_range;
        }
        else { /* Keep the angle value */ }

        /* Prevent big jumps when the click goes from start to end angle in the invisible
         * part of the background arc without being released */
        if(((min_close_prev == CLICK_CLOSER_TO_MIN_END) && (arc->min_close == CLICK_CLOSER_TO_MAX_END))
           && ((CLICK_OUTSIDE_BG_ANGLES == arc->in_out) && (fabsf(delta_angle) > 280))) {
            angle = 0;
        }
        else if(((min_close_prev == CLICK_CLOSER_TO_MAX_END) && (arc->min_close == CLICK_CLOSER_TO_MIN_END))
                && (CLICK_OUTSIDE_BG_ANGLES == arc->in_out)) {
            angle = deg_range;
        }
        else { /* Keep the angle value */ }

        /*Calculate the slew rate limited angle based on change rate (degrees/sec)*/
        delta_angle = angle - last_angle_rel;

        uint32_t delta_tick = sinxos_tick_elaps(arc->last_tick);
        /* delta_angle_max can never be signed. delta_tick is always signed, same for ch_rate */
        const sinxos_value_precise_t delta_angle_max = (arc->chg_rate * delta_tick) / 1000;

        if(delta_angle > delta_angle_max) {
            delta_angle = delta_angle_max;
        }
        else if(delta_angle < -delta_angle_max) {
            delta_angle = -delta_angle_max;
        }
        else { /* Nothing to do */ }

        angle = last_angle_rel + delta_angle; /*Apply the limited angle change*/

        /*Rounding for symmetry*/
        sinxos_value_precise_t round = ((bg_end - arc->bg_angle_start) * 8) / (arc->max_value - arc->min_value);
        round = (round + 4) / 16;
        angle += round;

        angle += arc->bg_angle_start;  /*Make the angle absolute again*/

        /*Set the new value*/
        int32_t old_value = arc->value;
        int32_t new_value = sinxos_map(angle, arc->bg_angle_start, bg_end, arc->min_value, arc->max_value);
        if(arc->type == SINXOS_ARC_MODE_REVERSE) {
            new_value = arc->max_value - new_value + arc->min_value;
        }

        if(new_value != sinxos_arc_get_value(obj)) {
            arc->last_tick = sinxos_tick_get(); /*Cache timestamp for the next iteration*/
            sinxos_arc_set_value(obj, new_value); /*set_value caches the last_angle for the next iteration*/
            if(new_value != old_value) {
                res = sinxos_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
                if(res != true) return;
            }
        }

        /*Don't let the elapsed time become too big while sitting on an end point*/
        if(new_value == arc->min_value || new_value == arc->max_value) {
            arc->last_tick = sinxos_tick_get(); /*Cache timestamp for the next iteration*/
        }
    }
    else if(code == GUI_EVENT_RELEASED || code == GUI_EVENT_PRESS_LOST) {
        arc->dragging = false;

        /*Leave edit mode if released. (No need to wait for LONG_PRESS)*/
        sinxos_group_t * g             = sinxos_obj_get_group(obj);
        bool editing               = sinxos_group_get_editing(g);
        sinxos_indev_type_t indev_type = sinxos_indev_get_type(sinxos_indev_active());
        if(indev_type == SINXOS_INDEV_TYPE_ENCODER) {
            if(editing) sinxos_group_set_editing(g, false);
        }

    }
    else if(code == GUI_EVENT_KEY) {
        uint32_t c = sinxos_event_get_key(e);

        int16_t old_value = arc->value;
        if(c == SINXOS_KEY_RIGHT || c == SINXOS_KEY_UP) {
            sinxos_arc_set_value(obj, sinxos_arc_get_value(obj) + 1);
        }
        else if(c == SINXOS_KEY_LEFT || c == SINXOS_KEY_DOWN) {
            sinxos_arc_set_value(obj, sinxos_arc_get_value(obj) - 1);
        }

        if(old_value != arc->value) {
            res = sinxos_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
            if(res != true) return;
        }
    }
    else if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {
        int32_t bg_left = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN);
        int32_t bg_right = sinxos_obj_get_style_pad_right(obj, SINXOS_PART_MAIN);
        int32_t bg_top = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_MAIN);
        int32_t bg_bottom = sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_MAIN);
        int32_t bg_pad = MAX4(bg_left, bg_right, bg_top, bg_bottom);

        int32_t knob_left = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_KNOB);
        int32_t knob_right = sinxos_obj_get_style_pad_right(obj, SINXOS_PART_KNOB);
        int32_t knob_top = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_KNOB);
        int32_t knob_bottom = sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_KNOB);
        int32_t knob_pad = MAX4(knob_left, knob_right, knob_top, knob_bottom) + 2;

        int32_t knob_extra_size = knob_pad - bg_pad;
        knob_extra_size += knob_get_extra_size(obj);

        int32_t * s = sinxos_event_get_param(e);
        *s = MAX2(*s, knob_extra_size);
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        sinxos_arc_draw(e);
    }
}

static void sinxos_arc_draw(sinxos_event_t * e)
{
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_arc_t * arc = (sinxos_arc_t *)obj;

    sinxos_layer_t * layer = sinxos_event_get_layer(e);

    sinxos_point_t center;
    int32_t arc_r;
    get_center(obj, &center, &arc_r);

    /*Draw the background arc*/
    sinxos_draw_arc_dsc_t arc_dsc;
    if(arc_r > 0) {
        sinxos_draw_arc_dsc_init(&arc_dsc);
        sinxos_obj_init_draw_arc_dsc(obj, SINXOS_PART_MAIN, &arc_dsc);
        arc_dsc.center = center;
        arc_dsc.start_angle = arc->bg_angle_start + arc->rotation;
        arc_dsc.end_angle = arc->bg_angle_end + arc->rotation;
        arc_dsc.radius = arc_r;
        sinxos_draw_arc(layer, &arc_dsc);
    }

    /*Make the indicator arc smaller or larger according to its greatest padding value*/
    int32_t left_indic = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_INDICATOR);
    int32_t right_indic = sinxos_obj_get_style_pad_right(obj, SINXOS_PART_INDICATOR);
    int32_t top_indic = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_INDICATOR);
    int32_t bottom_indic = sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_INDICATOR);
    int32_t indic_r = arc_r - MAX4(left_indic, right_indic, top_indic, bottom_indic);

    if(indic_r > 0) {
        sinxos_draw_arc_dsc_init(&arc_dsc);
        sinxos_obj_init_draw_arc_dsc(obj, SINXOS_PART_INDICATOR, &arc_dsc);
        arc_dsc.center = center;
        arc_dsc.start_angle = arc->indic_angle_start + arc->rotation;
        arc_dsc.end_angle = arc->indic_angle_end + arc->rotation;

        arc_dsc.radius = indic_r;

        sinxos_draw_arc(layer, &arc_dsc);
    }

    sinxos_area_t knob_area;
    get_knob_area(obj, &center, arc_r, &knob_area);

    sinxos_draw_rect_dsc_t knob_rect_dsc;
    sinxos_draw_rect_dsc_init(&knob_rect_dsc);
    sinxos_obj_init_draw_rect_dsc(obj, SINXOS_PART_KNOB, &knob_rect_dsc);
    sinxos_draw_rect(layer, &knob_rect_dsc, &knob_area);
}

static void inv_arc_area(sinxos_obj_t * obj, sinxos_value_precise_t start_angle, sinxos_value_precise_t end_angle, sinxos_part_t part)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    /*Skip this complicated invalidation if the arc is not visible*/
    if(sinxos_obj_is_visible(obj) == false) return;

    sinxos_arc_t * arc = (sinxos_arc_t *)obj;

    if(start_angle == end_angle) return;

    if(start_angle > 360) start_angle -= 360;
    if(end_angle > 360) end_angle -= 360;

    start_angle += arc->rotation;
    end_angle += arc->rotation;

    if(start_angle > 360) start_angle -= 360;
    if(end_angle > 360) end_angle -= 360;

    int32_t r;
    sinxos_point_t c;
    get_center(obj, &c, &r);

    int32_t w = sinxos_obj_get_style_arc_width(obj, part);
    int32_t rounded = sinxos_obj_get_style_arc_rounded(obj, part);

    sinxos_area_t inv_area;
    sinxos_draw_arc_get_area(c.x, c.y, r, start_angle, end_angle, w, rounded, &inv_area);

    sinxos_obj_invalidate_area(obj, &inv_area);
}

static void inv_knob_area(sinxos_obj_t * obj)
{
    sinxos_point_t c;
    int32_t r;
    get_center(obj, &c, &r);

    sinxos_area_t a;
    get_knob_area(obj, &c, r, &a);

    int32_t knob_extra_size = knob_get_extra_size(obj);

    if(knob_extra_size > 0) {
        sinxos_area_increase(&a, knob_extra_size, knob_extra_size);
    }

    sinxos_obj_invalidate_area(obj, &a);
}

static void get_center(const sinxos_obj_t * obj, sinxos_point_t * center, int32_t * arc_r)
{
    int32_t left_bg = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN);
    int32_t right_bg = sinxos_obj_get_style_pad_right(obj, SINXOS_PART_MAIN);
    int32_t top_bg = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_MAIN);
    int32_t bottom_bg = sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_MAIN);

    int32_t r = (MIN2(sinxos_obj_get_width(obj) - left_bg - right_bg,
                        sinxos_obj_get_height(obj) - top_bg - bottom_bg)) / 2;

    center->x = obj->coords.x1 + r + left_bg;
    center->y = obj->coords.y1 + r + top_bg;

    if(arc_r) *arc_r = r;
}

static sinxos_value_precise_t get_angle(const sinxos_obj_t * obj)
{
    sinxos_arc_t * arc = (sinxos_arc_t *)obj;
    sinxos_value_precise_t angle = arc->rotation;
    if(arc->type == SINXOS_ARC_MODE_NORMAL) {
        angle += arc->indic_angle_end;
    }
    else if(arc->type == SINXOS_ARC_MODE_REVERSE) {
        angle += arc->indic_angle_start;
    }
    else if(arc->type == SINXOS_ARC_MODE_SYMMETRICAL) {
        sinxos_value_precise_t bg_end = arc->bg_angle_end;
        if(arc->bg_angle_end < arc->bg_angle_start) bg_end = arc->bg_angle_end + 360;
        sinxos_value_precise_t indic_end = arc->indic_angle_end;
        if(arc->indic_angle_end < arc->indic_angle_start) indic_end = arc->indic_angle_end + 360;

        sinxos_value_precise_t angle_midpoint = (int32_t)(arc->bg_angle_start + bg_end) / 2;
        if(arc->indic_angle_start < angle_midpoint) angle += arc->indic_angle_start;
        else if(indic_end > angle_midpoint) angle += arc->indic_angle_end;
        else angle += angle_midpoint;
    }

    return angle;
}

static void get_knob_area(sinxos_obj_t * obj, const sinxos_point_t * center, int32_t r, sinxos_area_t * knob_area)
{
    int32_t indic_width = sinxos_obj_get_style_arc_width(obj, SINXOS_PART_INDICATOR);
    int32_t indic_width_half = indic_width / 2;
    r -= indic_width_half;

    int32_t angle = (int32_t)get_angle(obj);
    int32_t knob_offset = sinxos_arc_get_knob_offset(obj);
    int32_t knob_x = (r * trigo_sin(knob_offset + angle + 90)) >> TRIGO_SHIFT;
    int32_t knob_y = (r * trigo_sin(knob_offset + angle)) >> TRIGO_SHIFT;

    int32_t left_knob = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_KNOB);
    int32_t right_knob = sinxos_obj_get_style_pad_right(obj, SINXOS_PART_KNOB);
    int32_t top_knob = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_KNOB);
    int32_t bottom_knob = sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_KNOB);

    knob_area->x1 = center->x + knob_x - left_knob - indic_width_half;
    knob_area->x2 = center->x + knob_x + right_knob + indic_width_half;
    knob_area->y1 = center->y + knob_y - top_knob - indic_width_half;
    knob_area->y2 = center->y + knob_y + bottom_knob + indic_width_half;
}

/**
 * Used internally to update arc angles after a value change
 * @param arc pointer to an arc object
 */
static void value_update(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_arc_t * arc = (sinxos_arc_t *)obj;

    /*If the value is still not set to any value do not update*/
    if(arc->value == VALUE_UNSET) return;

    sinxos_value_precise_t bg_midpoint, bg_end = arc->bg_angle_end;
    int32_t range_midpoint;
    if(arc->bg_angle_end < arc->bg_angle_start) bg_end = arc->bg_angle_end + 360;

    int32_t angle;
    switch(arc->type) {
        case SINXOS_ARC_MODE_SYMMETRICAL:
            bg_midpoint = (arc->bg_angle_start + bg_end) / 2;
            range_midpoint = (int32_t)(arc->min_value + arc->max_value) / 2;

            if(arc->value < range_midpoint) {
                angle = sinxos_map(arc->value, arc->min_value, range_midpoint, (int32_t)arc->bg_angle_start, (int32_t)bg_midpoint);
                sinxos_arc_set_start_angle(obj, angle);
                sinxos_arc_set_end_angle(obj, bg_midpoint);
            }
            else {
                angle = sinxos_map(arc->value, range_midpoint, arc->max_value, (int32_t)bg_midpoint, (int32_t)bg_end);
                sinxos_arc_set_start_angle(obj, bg_midpoint);
                sinxos_arc_set_end_angle(obj, angle);
            }
            break;
        case SINXOS_ARC_MODE_REVERSE:
            angle = sinxos_map(arc->value, arc->min_value, arc->max_value, (int32_t)bg_end, (int32_t)arc->bg_angle_start);
            sinxos_arc_set_angles(obj, angle, arc->bg_angle_end);
            break;
        case SINXOS_ARC_MODE_NORMAL:
            angle = sinxos_map(arc->value, arc->min_value, arc->max_value, (int32_t)arc->bg_angle_start, (int32_t)bg_end);
            sinxos_arc_set_angles(obj, arc->bg_angle_start, angle);

            break;
        default:
            SINXOS_LOG_WARN("Invalid mode: %d", arc->type);
            return;
    }
    arc->last_angle = angle; /*Cache angle for slew rate limiting*/
}

static int32_t knob_get_extra_size(sinxos_obj_t * obj)
{
    int32_t knob_shadow_size = 0;
    knob_shadow_size += sinxos_obj_get_style_shadow_width(obj, SINXOS_PART_KNOB);
    knob_shadow_size += sinxos_obj_get_style_shadow_spread(obj, SINXOS_PART_KNOB);
    knob_shadow_size += fabsf(sinxos_obj_get_style_shadow_offset_x(obj, SINXOS_PART_KNOB));
    knob_shadow_size += fabsf(sinxos_obj_get_style_shadow_offset_y(obj, SINXOS_PART_KNOB));

    int32_t knob_outline_size = 0;
    knob_outline_size += sinxos_obj_get_style_outline_width(obj, SINXOS_PART_KNOB);
    knob_outline_size += sinxos_obj_get_style_outline_pad(obj, SINXOS_PART_KNOB);

    return MAX2(knob_shadow_size, knob_outline_size);
}

/**
 * Check if angle is within arc background bounds
 *
 * In order to avoid unexpected value update of the arc value when the user clicks
 * outside of the arc background we need to check if the angle (of the clicked point)
 * is within the bounds of the background.
 *
 * A tolerance (extra room) also should be taken into consideration.
 *
 * E.g. Arc with start angle of 0° and end angle of 90°, the background is only visible in
 * that range, from 90° to 360° the background is invisible. Click in 150° should not update
 * the arc value, click within the arc angle range should.
 *
 * IMPORTANT NOTE: angle is always relative to bg_angle_start, e.g. if bg_angle_start is 30
 * and we click a bit to the left, angle is 10, not the expected 40.
 *
 * @param obj   Pointer to sinxos_arc
 * @param angle Angle to be checked
 * @param tolerance_deg Tolerance
 *
 * @return true if angle is within arc background bounds, false otherwise
 */
static bool sinxos_arc_angle_within_bg_bounds(sinxos_obj_t * obj, const sinxos_value_precise_t angle, const sinxos_value_precise_t tolerance_deg)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_arc_t * arc = (sinxos_arc_t *)obj;

    sinxos_value_precise_t smaller_angle = 0;
    sinxos_value_precise_t bigger_angle = 0;

    /* Determine which background angle is smaller and bigger */
    if(arc->bg_angle_start < arc->bg_angle_end) {
        bigger_angle = arc->bg_angle_end;
        smaller_angle = arc->bg_angle_start;
    }
    else {
        bigger_angle = (360 - arc->bg_angle_start) + arc->bg_angle_end;
        smaller_angle = 0;
    }

    /* Angle is between both background angles */
    if((smaller_angle <= angle) && (angle <= bigger_angle)) {

        if(((bigger_angle - smaller_angle) / 2) >= angle) {
            arc->min_close = 1;
        }
        else {
            arc->min_close = 0;
        }

        arc->in_out = CLICK_INSIDE_BG_ANGLES;

        return true;
    }
    /* Distance between background start and end angles is less than tolerance,
     * consider the click inside the arc */
    else if(((smaller_angle - tolerance_deg) <= 0) &&
            (360 - (bigger_angle + (smaller_angle - tolerance_deg))) != 0) {

        arc->min_close = 1;
        arc->in_out = CLICK_INSIDE_BG_ANGLES;
        return true;
    }
    else { /* Case handled below */ }

    /* Legends:
     * 0° = angle 0
     * 360° = angle 360
     * T: Tolerance
     * A: Angle
     * S: Arc background start angle
     * E: Arc background end angle
     *
     * Start angle is bigger or equal to tolerance */
    if((smaller_angle >= tolerance_deg)
       /* (360° - T) --- A --- 360° */
       && ((angle >= (360 - tolerance_deg)) && (angle <= 360))) {

        arc->min_close = 1;
        arc->in_out = CLICK_OUTSIDE_BG_ANGLES;
        return true;
    }
    /* Tolerance is bigger than bg start angle */
    else if((smaller_angle < tolerance_deg)
            /* (360° - (T - S)) --- A --- 360° */
            && (((360 - (tolerance_deg - smaller_angle)) <= angle)) && (angle <= 360)) {

        arc->min_close = 1;
        arc->in_out = CLICK_OUTSIDE_BG_ANGLES;
        return true;
    }
    /* 360° is bigger than background end angle + tolerance */
    else if((360 >= (bigger_angle + tolerance_deg))
            /* E --- A --- (E + T) */
            && ((bigger_angle <= (angle + smaller_angle)) &&
                ((angle + smaller_angle) <= (bigger_angle + tolerance_deg)))) {

        arc->min_close = 0;
        arc->in_out = CLICK_OUTSIDE_BG_ANGLES;
        return true;
    }
    /* Background end angle + tolerance is bigger than 360° and bg_start_angle + tolerance is not near 0° + ((bg_end_angle + tolerance) - 360°)
     * Here we can assume background is not near 0° because of the first two initial checks */
    else if((360 < (bigger_angle + tolerance_deg))
            && (angle <= 0 + ((bigger_angle + tolerance_deg) - 360)) && (angle > bigger_angle)) {

        arc->min_close = 0;
        arc->in_out = CLICK_OUTSIDE_BG_ANGLES;
        return true;
    }
    else {
        /* Nothing to do */
    }

    return false;
}

#endif /*SINXOS_USE_ARC*/