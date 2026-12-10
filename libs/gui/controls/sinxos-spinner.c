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

#include "sinxos/gui/controls/sinxos-spinner.h"
#include "sinxos/gui/controls/sinxos-arc.h"

#ifdef CONFIG_USE_SPINNER


#define DEF_ARC_ANGLE   200
#define DEF_TIME        1000


static void sinxos_spinner_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void arc_anim_start_angle(void * obj, int32_t v);
static void arc_anim_end_angle(void * obj, int32_t v);

/**********************
 *  STATIC VARIABLES
 **********************/
const sinxos_obj_class_t sinxos_spinner_class = {
    .base_class = &sinxos_arc_class,
    .constructor_cb = sinxos_spinner_constructor,
    .name = "spinner",
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

sinxos_obj_t * sinxos_spinner_create(sinxos_obj_t * parent)
{

    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_spinner_class, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

void sinxos_spinner_set_anim_params(sinxos_obj_t * obj, uint32_t t, uint32_t angle)
{
    /*Delete the current animation*/
    sinxos_anim_delete(obj, NULL);

    sinxos_anim_t a;
    sinxos_anim_init(&a);
    sinxos_anim_set_var(&a, obj);
    sinxos_anim_set_exec_cb(&a, arc_anim_end_angle);
    sinxos_anim_set_repeat_count(&a, CONFIG_ANIM_REPEAT_INFINITE);
    sinxos_anim_set_duration(&a, t);
    sinxos_anim_set_values(&a, angle, 360 + angle);
    sinxos_anim_start(&a);

    sinxos_anim_set_path_cb(&a, sinxos_anim_path_custom_bezier3);
    sinxos_anim_set_bezier3_param(&a, SINXOS_BEZIER_VAL_FLOAT(0.42), SINXOS_BEZIER_VAL_FLOAT(0.58),
                              SINXOS_BEZIER_VAL_FLOAT(0), SINXOS_BEZIER_VAL_FLOAT(1));
    sinxos_anim_set_values(&a, 0, 360);
    sinxos_anim_set_exec_cb(&a, arc_anim_start_angle);
    sinxos_anim_start(&a);

    sinxos_arc_set_bg_angles(obj, 0, 360);
    sinxos_arc_set_rotation(obj, 270);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_spinner_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_CLICKABLE);

    sinxos_spinner_set_anim_params(obj, DEF_TIME, DEF_ARC_ANGLE);
}

static void arc_anim_start_angle(void * obj, int32_t v)
{
    sinxos_arc_set_start_angle(obj, (uint32_t) v);
}

static void arc_anim_end_angle(void * obj, int32_t v)
{
    sinxos_arc_set_end_angle(obj, (uint32_t) v);
}

#endif /*CONFIG_USE_SPINNER*/
