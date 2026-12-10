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

#include "sinxos/gui/controls/ltd-spinner.h"
#include "sinxos/gui/controls/ltd-arc.h"

#ifdef CONFIG_USE_SPINNER


#define DEF_ARC_ANGLE   200
#define DEF_TIME        1000


static void ltd_spinner_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void arc_anim_start_angle(void * obj, int32_t v);
static void arc_anim_end_angle(void * obj, int32_t v);

/**********************
 *  STATIC VARIABLES
 **********************/
const ltd_obj_class_t ltd_spinner_class = {
    .base_class = &ltd_arc_class,
    .constructor_cb = ltd_spinner_constructor,
    .name = "spinner",
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

ltd_obj_t * ltd_spinner_create(ltd_obj_t * parent)
{

    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_spinner_class, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

void ltd_spinner_set_anim_params(ltd_obj_t * obj, uint32_t t, uint32_t angle)
{
    /*Delete the current animation*/
    ltd_anim_delete(obj, NULL);

    ltd_anim_t a;
    ltd_anim_init(&a);
    ltd_anim_set_var(&a, obj);
    ltd_anim_set_exec_cb(&a, arc_anim_end_angle);
    ltd_anim_set_repeat_count(&a, CONFIG_ANIM_REPEAT_INFINITE);
    ltd_anim_set_duration(&a, t);
    ltd_anim_set_values(&a, angle, 360 + angle);
    ltd_anim_start(&a);

    ltd_anim_set_path_cb(&a, ltd_anim_path_custom_bezier3);
    ltd_anim_set_bezier3_param(&a, LTD_BEZIER_VAL_FLOAT(0.42), LTD_BEZIER_VAL_FLOAT(0.58),
                              LTD_BEZIER_VAL_FLOAT(0), LTD_BEZIER_VAL_FLOAT(1));
    ltd_anim_set_values(&a, 0, 360);
    ltd_anim_set_exec_cb(&a, arc_anim_start_angle);
    ltd_anim_start(&a);

    ltd_arc_set_bg_angles(obj, 0, 360);
    ltd_arc_set_rotation(obj, 270);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_spinner_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_CLICKABLE);

    ltd_spinner_set_anim_params(obj, DEF_TIME, DEF_ARC_ANGLE);
}

static void arc_anim_start_angle(void * obj, int32_t v)
{
    ltd_arc_set_start_angle(obj, (uint32_t) v);
}

static void arc_anim_end_angle(void * obj, int32_t v)
{
    ltd_arc_set_end_angle(obj, (uint32_t) v);
}

#endif /*CONFIG_USE_SPINNER*/
