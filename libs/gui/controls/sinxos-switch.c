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

#include "sinxos/gui/controls/sinxos-switch.h"
#include "sinxos/assert.h"
#include "sinxos/gui/core/misc/sinxos-anim.h"
#include "sinxos/gui/core/sinxos-display.h"
#include "sinxos/stdlib.h"

#ifdef CONFIG_USE_SWITCH


#define MY_CLASS &sinxos_switch_class

#define SINXOS_SWITCH_IS_ANIMATING(sw) (((sw)->anim_state) != SINXOS_SWITCH_ANIM_STATE_INV)

/** Switch animation start value. (Not the real value of the switch just indicates process animation)*/
#define SINXOS_SWITCH_ANIM_STATE_START 0

/** Switch animation end value.  (Not the real value of the switch just indicates process animation)*/
#define SINXOS_SWITCH_ANIM_STATE_END   256

/** Mark no animation is in progress*/
#define SINXOS_SWITCH_ANIM_STATE_INV   -1


static void sinxos_switch_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_switch_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_switch_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);
static void draw_main(sinxos_event_t * e);

static void sinxos_switch_anim_exec_cb(void * sw, int32_t value);
static void sinxos_switch_trigger_anim(sinxos_obj_t * obj);
static void sinxos_switch_anim_completed(sinxos_anim_t * a);


const sinxos_obj_class_t sinxos_switch_class = {
    .constructor_cb = sinxos_switch_constructor,
    .destructor_cb = sinxos_switch_destructor,
    .event_cb = sinxos_switch_event,
    .width_def = (4 * CONFIG_DPI) / 10,
    .height_def = (4 * CONFIG_DPI) / 17,
    .group_def = SINXOS_OBJ_CLASS_GROUP_DEF_TRUE,
    .instance_size = sizeof(sinxos_switch_t),
    .base_class = &sinxos_obj_class,
    .name = "switch",
};


sinxos_obj_t * sinxos_switch_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}


static void sinxos_switch_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_switch_t * sw = (sinxos_switch_t *)obj;

    sw->anim_state = SINXOS_SWITCH_ANIM_STATE_INV;

    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_SCROLLABLE);
    sinxos_obj_add_flag(obj, SINXOS_OBJ_FLAG_CHECKABLE);
    sinxos_obj_add_flag(obj, SINXOS_OBJ_FLAG_SCROLL_ON_FOCUS);

    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void sinxos_switch_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_switch_t * sw = (sinxos_switch_t *)obj;

    sinxos_anim_delete(sw, NULL);
}

static void sinxos_switch_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    bool res;

    /*Call the ancestor's event handler*/
    res = sinxos_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);

    if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {
        int32_t knob_left = sinxos_obj_get_style_pad_left(obj,   SINXOS_PART_KNOB);
        int32_t knob_right = sinxos_obj_get_style_pad_right(obj,  SINXOS_PART_KNOB);
        int32_t knob_top = sinxos_obj_get_style_pad_top(obj,    SINXOS_PART_KNOB);
        int32_t knob_bottom = sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_KNOB);

        /*The smaller size is the knob diameter*/
        int32_t knob_size = MAX4(knob_left, knob_right, knob_bottom, knob_top);
        knob_size += _SINXOS_SWITCH_KNOB_EXT_AREA_CORRECTION;
        knob_size += sinxos_obj_calculate_ext_draw_size(obj, SINXOS_PART_KNOB);

        int32_t * s = sinxos_event_get_param(e);
        *s = MAX2(*s, knob_size);
        *s = MAX2(*s, sinxos_obj_calculate_ext_draw_size(obj, SINXOS_PART_INDICATOR));
    }
    else if(code == GUI_EVENT_VALUE_CHANGED) {
        sinxos_switch_trigger_anim(obj);
        sinxos_obj_invalidate(obj);
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        draw_main(e);
    }
}

static void draw_main(sinxos_event_t * e)
{
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_switch_t * sw = (sinxos_switch_t *)obj;

    sinxos_layer_t * layer = sinxos_event_get_layer(e);

    /*Draw the indicator*/
    sinxos_area_t indic_area;
    /*Exclude background's padding*/
    sinxos_obj_get_content_coords(obj, &indic_area);

    sinxos_draw_rect_dsc_t draw_indic_dsc;
    sinxos_draw_rect_dsc_init(&draw_indic_dsc);
    sinxos_obj_init_draw_rect_dsc(obj, SINXOS_PART_INDICATOR, &draw_indic_dsc);
    sinxos_draw_rect(layer, &draw_indic_dsc, &indic_area);

    /*Draw the knob*/
    int32_t anim_value_x = 0;
    int32_t knob_size = sinxos_obj_get_height(obj);
    int32_t anim_length = sinxos_area_get_width(&obj->coords) - knob_size;

    if(SINXOS_SWITCH_IS_ANIMATING(sw)) {
        /* Use the animation's coordinate */
        anim_value_x = (anim_length * sw->anim_state) / SINXOS_SWITCH_ANIM_STATE_END;
    }
    else {
        /* Use SINXOS_STATE_CHECKED to decide the coordinate */
        bool chk = sinxos_obj_get_state(obj) & SINXOS_STATE_CHECKED;
        anim_value_x = chk ? anim_length : 0;
    }

    if(SINXOS_BASE_DIR_RTL == sinxos_obj_get_style_base_dir(obj, SINXOS_PART_MAIN)) {
        anim_value_x = anim_length - anim_value_x;
    }

    sinxos_area_t knob_area;
    sinxos_area_copy(&knob_area, &obj->coords);
    knob_area.x1 += anim_value_x;
    knob_area.x2 = knob_area.x1 + (knob_size > 0 ? knob_size - 1 : 0);

    int32_t knob_left = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_KNOB);
    int32_t knob_right = sinxos_obj_get_style_pad_right(obj, SINXOS_PART_KNOB);
    int32_t knob_top = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_KNOB);
    int32_t knob_bottom = sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_KNOB);

    /*Apply the paddings on the knob area*/
    knob_area.x1 -= knob_left;
    knob_area.x2 += knob_right;
    knob_area.y1 -= knob_top;
    knob_area.y2 += knob_bottom;

    sinxos_draw_rect_dsc_t knob_rect_dsc;
    sinxos_draw_rect_dsc_init(&knob_rect_dsc);
    sinxos_obj_init_draw_rect_dsc(obj, SINXOS_PART_KNOB, &knob_rect_dsc);

    sinxos_draw_rect(layer, &knob_rect_dsc, &knob_area);
}

static void sinxos_switch_anim_exec_cb(void * var, int32_t value)
{
    sinxos_switch_t * sw = var;
    sw->anim_state = value;
    sinxos_obj_invalidate((sinxos_obj_t *)sw);
}

/**
 * Resets the switch's animation state to "no animation in progress".
 */
static void sinxos_switch_anim_completed(sinxos_anim_t * a)
{
    sinxos_switch_t * sw = a->var;
    sw->anim_state = SINXOS_SWITCH_ANIM_STATE_INV;
    sinxos_obj_invalidate((sinxos_obj_t *)sw);
}

/**
 * Starts an animation for the switch knob. if the anim_time style property is greater than 0
 * @param obj the switch to animate
 */
static void sinxos_switch_trigger_anim(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_switch_t * sw = (sinxos_switch_t *)obj;

    uint32_t anim_dur_full = sinxos_obj_get_style_anim_duration(obj, SINXOS_PART_MAIN);

    if(anim_dur_full > 0) {
        bool chk = sinxos_obj_get_state(obj) & SINXOS_STATE_CHECKED;
        int32_t anim_start;
        int32_t anim_end;
        /*No animation in progress -> simply set the values*/
        if(sw->anim_state == SINXOS_SWITCH_ANIM_STATE_INV) {
            anim_start = chk ? SINXOS_SWITCH_ANIM_STATE_START : SINXOS_SWITCH_ANIM_STATE_END;
            anim_end   = chk ? SINXOS_SWITCH_ANIM_STATE_END : SINXOS_SWITCH_ANIM_STATE_START;
        }
        /*Animation in progress. Start from the animation end value*/
        else {
            anim_start = sw->anim_state;
            anim_end   = chk ? SINXOS_SWITCH_ANIM_STATE_END : SINXOS_SWITCH_ANIM_STATE_START;
        }
        /*Calculate actual animation duration*/
        uint32_t anim_dur = (anim_dur_full * abs(anim_start - anim_end)) / SINXOS_SWITCH_ANIM_STATE_END;

        /*Stop the previous animation if it exists*/
        sinxos_anim_delete(sw, NULL);

        sinxos_anim_t a;
        sinxos_anim_init(&a);
        sinxos_anim_set_var(&a, sw);
        sinxos_anim_set_exec_cb(&a, sinxos_switch_anim_exec_cb);
        sinxos_anim_set_values(&a, anim_start, anim_end);
        sinxos_anim_set_completed_cb(&a, sinxos_switch_anim_completed);
        sinxos_anim_set_duration(&a, anim_dur);
        sinxos_anim_start(&a);
    }
}

#endif /*CONFIG_USE_SWITCH*/