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

#include "sinxos/gui/controls/ltd-switch.h"
#include "sinxos/assert.h"
#include "sinxos/gui/core/misc/ltd-anim.h"
#include "sinxos/gui/core/ltd-display.h"
#include "sinxos/stdlib.h"

#ifdef CONFIG_USE_SWITCH


#define MY_CLASS &ltd_switch_class

#define LTD_SWITCH_IS_ANIMATING(sw) (((sw)->anim_state) != LTD_SWITCH_ANIM_STATE_INV)

/** Switch animation start value. (Not the real value of the switch just indicates process animation)*/
#define LTD_SWITCH_ANIM_STATE_START 0

/** Switch animation end value.  (Not the real value of the switch just indicates process animation)*/
#define LTD_SWITCH_ANIM_STATE_END   256

/** Mark no animation is in progress*/
#define LTD_SWITCH_ANIM_STATE_INV   -1


static void ltd_switch_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_switch_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_switch_event(const ltd_obj_class_t * class_p, ltd_event_t * e);
static void draw_main(ltd_event_t * e);

static void ltd_switch_anim_exec_cb(void * sw, int32_t value);
static void ltd_switch_trigger_anim(ltd_obj_t * obj);
static void ltd_switch_anim_completed(ltd_anim_t * a);


const ltd_obj_class_t ltd_switch_class = {
    .constructor_cb = ltd_switch_constructor,
    .destructor_cb = ltd_switch_destructor,
    .event_cb = ltd_switch_event,
    .width_def = (4 * CONFIG_DPI) / 10,
    .height_def = (4 * CONFIG_DPI) / 17,
    .group_def = LTD_OBJ_CLASS_GROUP_DEF_TRUE,
    .instance_size = sizeof(ltd_switch_t),
    .base_class = &ltd_obj_class,
    .name = "switch",
};


ltd_obj_t * ltd_switch_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}


static void ltd_switch_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_switch_t * sw = (ltd_switch_t *)obj;

    sw->anim_state = LTD_SWITCH_ANIM_STATE_INV;

    ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_SCROLLABLE);
    ltd_obj_add_flag(obj, LTD_OBJ_FLAG_CHECKABLE);
    ltd_obj_add_flag(obj, LTD_OBJ_FLAG_SCROLL_ON_FOCUS);

    LTD_TRACE_OBJ_CREATE("finished");
}

static void ltd_switch_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_switch_t * sw = (ltd_switch_t *)obj;

    ltd_anim_delete(sw, NULL);
}

static void ltd_switch_event(const ltd_obj_class_t * class_p, ltd_event_t * e)
{
    bool res;

    /*Call the ancestor's event handler*/
    res = ltd_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * obj = ltd_event_get_current_target(e);

    if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {
        int32_t knob_left = ltd_obj_get_style_pad_left(obj,   LTD_PART_KNOB);
        int32_t knob_right = ltd_obj_get_style_pad_right(obj,  LTD_PART_KNOB);
        int32_t knob_top = ltd_obj_get_style_pad_top(obj,    LTD_PART_KNOB);
        int32_t knob_bottom = ltd_obj_get_style_pad_bottom(obj, LTD_PART_KNOB);

        /*The smaller size is the knob diameter*/
        int32_t knob_size = MAX4(knob_left, knob_right, knob_bottom, knob_top);
        knob_size += _LTD_SWITCH_KNOB_EXT_AREA_CORRECTION;
        knob_size += ltd_obj_calculate_ext_draw_size(obj, LTD_PART_KNOB);

        int32_t * s = ltd_event_get_param(e);
        *s = MAX2(*s, knob_size);
        *s = MAX2(*s, ltd_obj_calculate_ext_draw_size(obj, LTD_PART_INDICATOR));
    }
    else if(code == GUI_EVENT_VALUE_CHANGED) {
        ltd_switch_trigger_anim(obj);
        ltd_obj_invalidate(obj);
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        draw_main(e);
    }
}

static void draw_main(ltd_event_t * e)
{
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_switch_t * sw = (ltd_switch_t *)obj;

    ltd_layer_t * layer = ltd_event_get_layer(e);

    /*Draw the indicator*/
    ltd_area_t indic_area;
    /*Exclude background's padding*/
    ltd_obj_get_content_coords(obj, &indic_area);

    ltd_draw_rect_dsc_t draw_indic_dsc;
    ltd_draw_rect_dsc_init(&draw_indic_dsc);
    ltd_obj_init_draw_rect_dsc(obj, LTD_PART_INDICATOR, &draw_indic_dsc);
    ltd_draw_rect(layer, &draw_indic_dsc, &indic_area);

    /*Draw the knob*/
    int32_t anim_value_x = 0;
    int32_t knob_size = ltd_obj_get_height(obj);
    int32_t anim_length = ltd_area_get_width(&obj->coords) - knob_size;

    if(LTD_SWITCH_IS_ANIMATING(sw)) {
        /* Use the animation's coordinate */
        anim_value_x = (anim_length * sw->anim_state) / LTD_SWITCH_ANIM_STATE_END;
    }
    else {
        /* Use LTD_STATE_CHECKED to decide the coordinate */
        bool chk = ltd_obj_get_state(obj) & LTD_STATE_CHECKED;
        anim_value_x = chk ? anim_length : 0;
    }

    if(LTD_BASE_DIR_RTL == ltd_obj_get_style_base_dir(obj, LTD_PART_MAIN)) {
        anim_value_x = anim_length - anim_value_x;
    }

    ltd_area_t knob_area;
    ltd_area_copy(&knob_area, &obj->coords);
    knob_area.x1 += anim_value_x;
    knob_area.x2 = knob_area.x1 + (knob_size > 0 ? knob_size - 1 : 0);

    int32_t knob_left = ltd_obj_get_style_pad_left(obj, LTD_PART_KNOB);
    int32_t knob_right = ltd_obj_get_style_pad_right(obj, LTD_PART_KNOB);
    int32_t knob_top = ltd_obj_get_style_pad_top(obj, LTD_PART_KNOB);
    int32_t knob_bottom = ltd_obj_get_style_pad_bottom(obj, LTD_PART_KNOB);

    /*Apply the paddings on the knob area*/
    knob_area.x1 -= knob_left;
    knob_area.x2 += knob_right;
    knob_area.y1 -= knob_top;
    knob_area.y2 += knob_bottom;

    ltd_draw_rect_dsc_t knob_rect_dsc;
    ltd_draw_rect_dsc_init(&knob_rect_dsc);
    ltd_obj_init_draw_rect_dsc(obj, LTD_PART_KNOB, &knob_rect_dsc);

    ltd_draw_rect(layer, &knob_rect_dsc, &knob_area);
}

static void ltd_switch_anim_exec_cb(void * var, int32_t value)
{
    ltd_switch_t * sw = var;
    sw->anim_state = value;
    ltd_obj_invalidate((ltd_obj_t *)sw);
}

/**
 * Resets the switch's animation state to "no animation in progress".
 */
static void ltd_switch_anim_completed(ltd_anim_t * a)
{
    ltd_switch_t * sw = a->var;
    sw->anim_state = LTD_SWITCH_ANIM_STATE_INV;
    ltd_obj_invalidate((ltd_obj_t *)sw);
}

/**
 * Starts an animation for the switch knob. if the anim_time style property is greater than 0
 * @param obj the switch to animate
 */
static void ltd_switch_trigger_anim(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_switch_t * sw = (ltd_switch_t *)obj;

    uint32_t anim_dur_full = ltd_obj_get_style_anim_duration(obj, LTD_PART_MAIN);

    if(anim_dur_full > 0) {
        bool chk = ltd_obj_get_state(obj) & LTD_STATE_CHECKED;
        int32_t anim_start;
        int32_t anim_end;
        /*No animation in progress -> simply set the values*/
        if(sw->anim_state == LTD_SWITCH_ANIM_STATE_INV) {
            anim_start = chk ? LTD_SWITCH_ANIM_STATE_START : LTD_SWITCH_ANIM_STATE_END;
            anim_end   = chk ? LTD_SWITCH_ANIM_STATE_END : LTD_SWITCH_ANIM_STATE_START;
        }
        /*Animation in progress. Start from the animation end value*/
        else {
            anim_start = sw->anim_state;
            anim_end   = chk ? LTD_SWITCH_ANIM_STATE_END : LTD_SWITCH_ANIM_STATE_START;
        }
        /*Calculate actual animation duration*/
        uint32_t anim_dur = (anim_dur_full * abs(anim_start - anim_end)) / LTD_SWITCH_ANIM_STATE_END;

        /*Stop the previous animation if it exists*/
        ltd_anim_delete(sw, NULL);

        ltd_anim_t a;
        ltd_anim_init(&a);
        ltd_anim_set_var(&a, sw);
        ltd_anim_set_exec_cb(&a, ltd_switch_anim_exec_cb);
        ltd_anim_set_values(&a, anim_start, anim_end);
        ltd_anim_set_completed_cb(&a, ltd_switch_anim_completed);
        ltd_anim_set_duration(&a, anim_dur);
        ltd_anim_start(&a);
    }
}

#endif /*CONFIG_USE_SWITCH*/