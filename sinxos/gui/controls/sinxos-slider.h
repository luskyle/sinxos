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

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "sinxos/gui/ltd-gui.h"
#include "sinxos/gui/core/ltd-obj.h"
#include "sinxos/gui/controls/ltd-bar.h"

enum _ltd_slider_mode_t {
    LTD_SLIDER_MODE_NORMAL = LTD_BAR_MODE_NORMAL,
    LTD_SLIDER_MODE_SYMMETRICAL = LTD_BAR_MODE_SYMMETRICAL,
    LTD_SLIDER_MODE_RANGE = LTD_BAR_MODE_RANGE
};

typedef uint8_t ltd_slider_mode_t;

typedef struct {
    ltd_bar_t bar;       /*Add the ancestor's type first*/
    ltd_area_t left_knob_area;
    ltd_area_t right_knob_area;
    ltd_point_t pressed_point;
    int32_t * value_to_set; /*Which bar value to set*/
    uint8_t dragging : 1;       /*1: the slider is being dragged*/
    uint8_t left_knob_focus : 1; /*1: with encoder now the right knob can be adjusted*/
} ltd_slider_t;

 extern const ltd_obj_class_t ltd_slider_class;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create a slider object
 * @param parent    pointer to an object, it will be the parent of the new slider.
 * @return          pointer to the created slider
 */
ltd_obj_t * ltd_slider_create(ltd_obj_t * parent);

/*=====================
 * Setter functions
 *====================*/

/**
 * Set a new value on the slider
 * @param obj       pointer to a slider object
 * @param value     the new value
 * @param anim      LTD_ANIM_ON: set the value with an animation; LTD_ANIM_OFF: change the value immediately
 */
static inline void ltd_slider_set_value(ltd_obj_t * obj, int32_t value, ltd_anim_enable_t anim)
{
    ltd_bar_set_value(obj, value, anim);
}

/**
 * Set a new value for the left knob of a slider
 * @param obj       pointer to a slider object
 * @param value     new value
 * @param anim      LTD_ANIM_ON: set the value with an animation; LTD_ANIM_OFF: change the value immediately
 */
static inline void ltd_slider_set_left_value(ltd_obj_t * obj, int32_t value, ltd_anim_enable_t anim)
{
    ltd_bar_set_start_value(obj, value, anim);
}

/**
 * Set minimum and the maximum values of a bar
 * @param obj       pointer to the slider object
 * @param min       minimum value
 * @param max       maximum value
 */
static inline void ltd_slider_set_range(ltd_obj_t * obj, int32_t min, int32_t max)
{
    ltd_bar_set_range(obj, min, max);
}

/**
 * Set the mode of slider.
 * @param obj       pointer to a slider object
 * @param mode      the mode of the slider. See ::ltd_slider_mode_t
 */
static inline void ltd_slider_set_mode(ltd_obj_t * obj, ltd_slider_mode_t mode)
{
    ltd_bar_set_mode(obj, (ltd_bar_mode_t)mode);
}

/*=====================
 * Getter functions
 *====================*/

/**
 * Get the value of the main knob of a slider
 * @param obj       pointer to a slider object
 * @return          the value of the main knob of the slider
 */
static inline int32_t ltd_slider_get_value(const ltd_obj_t * obj)
{
    return ltd_bar_get_value(obj);
}

/**
 * Get the value of the left knob of a slider
 * @param obj       pointer to a slider object
 * @return          the value of the left knob of the slider
 */
static inline int32_t ltd_slider_get_left_value(const ltd_obj_t * obj)
{
    return ltd_bar_get_start_value(obj);
}

/**
 * Get the minimum value of a slider
 * @param obj       pointer to a slider object
 * @return          the minimum value of the slider
 */
static inline int32_t ltd_slider_get_min_value(const ltd_obj_t * obj)
{
    return ltd_bar_get_min_value(obj);
}

/**
 * Get the maximum value of a slider
 * @param obj       pointer to a slider object
 * @return          the maximum value of the slider
 */
static inline int32_t ltd_slider_get_max_value(const ltd_obj_t * obj)
{
    return ltd_bar_get_max_value(obj);
}

/**
 * Give the slider is being dragged or not
 * @param obj       pointer to a slider object
 * @return          true: drag in progress false: not dragged
 */
bool ltd_slider_is_dragged(const ltd_obj_t * obj);

/**
 * Get the mode of the slider.
 * @param slider       pointer to a slider object
 * @return          see ::ltd_slider_mode_t
 */
static inline ltd_slider_mode_t ltd_slider_get_mode(ltd_obj_t * slider)
{
    ltd_bar_mode_t mode = ltd_bar_get_mode(slider);
    if(mode == LTD_BAR_MODE_SYMMETRICAL) return LTD_SLIDER_MODE_SYMMETRICAL;
    else if(mode == LTD_BAR_MODE_RANGE) return LTD_SLIDER_MODE_RANGE;
    else return LTD_SLIDER_MODE_NORMAL;
}

/**
 * Give the slider is in symmetrical mode or not
 * @param obj       pointer to slider object
 * @return          true: in symmetrical mode false : not in
*/
static inline bool ltd_slider_is_symmetrical(ltd_obj_t * obj)
{
    return ltd_bar_is_symmetrical(obj);
}

#ifdef __cplusplus
} /*extern "C"*/
#endif

