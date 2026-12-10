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

#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/gui/controls/sinxos-bar.h"

enum _sinxos_slider_mode_t {
    SINXOS_SLIDER_MODE_NORMAL = SINXOS_BAR_MODE_NORMAL,
    SINXOS_SLIDER_MODE_SYMMETRICAL = SINXOS_BAR_MODE_SYMMETRICAL,
    SINXOS_SLIDER_MODE_RANGE = SINXOS_BAR_MODE_RANGE
};

typedef uint8_t sinxos_slider_mode_t;

typedef struct {
    sinxos_bar_t bar;       /*Add the ancestor's type first*/
    sinxos_area_t left_knob_area;
    sinxos_area_t right_knob_area;
    sinxos_point_t pressed_point;
    int32_t * value_to_set; /*Which bar value to set*/
    uint8_t dragging : 1;       /*1: the slider is being dragged*/
    uint8_t left_knob_focus : 1; /*1: with encoder now the right knob can be adjusted*/
} sinxos_slider_t;

 extern const sinxos_obj_class_t sinxos_slider_class;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create a slider object
 * @param parent    pointer to an object, it will be the parent of the new slider.
 * @return          pointer to the created slider
 */
sinxos_obj_t * sinxos_slider_create(sinxos_obj_t * parent);

/*=====================
 * Setter functions
 *====================*/

/**
 * Set a new value on the slider
 * @param obj       pointer to a slider object
 * @param value     the new value
 * @param anim      SINXOS_ANIM_ON: set the value with an animation; SINXOS_ANIM_OFF: change the value immediately
 */
static inline void sinxos_slider_set_value(sinxos_obj_t * obj, int32_t value, sinxos_anim_enable_t anim)
{
    sinxos_bar_set_value(obj, value, anim);
}

/**
 * Set a new value for the left knob of a slider
 * @param obj       pointer to a slider object
 * @param value     new value
 * @param anim      SINXOS_ANIM_ON: set the value with an animation; SINXOS_ANIM_OFF: change the value immediately
 */
static inline void sinxos_slider_set_left_value(sinxos_obj_t * obj, int32_t value, sinxos_anim_enable_t anim)
{
    sinxos_bar_set_start_value(obj, value, anim);
}

/**
 * Set minimum and the maximum values of a bar
 * @param obj       pointer to the slider object
 * @param min       minimum value
 * @param max       maximum value
 */
static inline void sinxos_slider_set_range(sinxos_obj_t * obj, int32_t min, int32_t max)
{
    sinxos_bar_set_range(obj, min, max);
}

/**
 * Set the mode of slider.
 * @param obj       pointer to a slider object
 * @param mode      the mode of the slider. See ::sinxos_slider_mode_t
 */
static inline void sinxos_slider_set_mode(sinxos_obj_t * obj, sinxos_slider_mode_t mode)
{
    sinxos_bar_set_mode(obj, (sinxos_bar_mode_t)mode);
}

/*=====================
 * Getter functions
 *====================*/

/**
 * Get the value of the main knob of a slider
 * @param obj       pointer to a slider object
 * @return          the value of the main knob of the slider
 */
static inline int32_t sinxos_slider_get_value(const sinxos_obj_t * obj)
{
    return sinxos_bar_get_value(obj);
}

/**
 * Get the value of the left knob of a slider
 * @param obj       pointer to a slider object
 * @return          the value of the left knob of the slider
 */
static inline int32_t sinxos_slider_get_left_value(const sinxos_obj_t * obj)
{
    return sinxos_bar_get_start_value(obj);
}

/**
 * Get the minimum value of a slider
 * @param obj       pointer to a slider object
 * @return          the minimum value of the slider
 */
static inline int32_t sinxos_slider_get_min_value(const sinxos_obj_t * obj)
{
    return sinxos_bar_get_min_value(obj);
}

/**
 * Get the maximum value of a slider
 * @param obj       pointer to a slider object
 * @return          the maximum value of the slider
 */
static inline int32_t sinxos_slider_get_max_value(const sinxos_obj_t * obj)
{
    return sinxos_bar_get_max_value(obj);
}

/**
 * Give the slider is being dragged or not
 * @param obj       pointer to a slider object
 * @return          true: drag in progress false: not dragged
 */
bool sinxos_slider_is_dragged(const sinxos_obj_t * obj);

/**
 * Get the mode of the slider.
 * @param slider       pointer to a slider object
 * @return          see ::sinxos_slider_mode_t
 */
static inline sinxos_slider_mode_t sinxos_slider_get_mode(sinxos_obj_t * slider)
{
    sinxos_bar_mode_t mode = sinxos_bar_get_mode(slider);
    if(mode == SINXOS_BAR_MODE_SYMMETRICAL) return SINXOS_SLIDER_MODE_SYMMETRICAL;
    else if(mode == SINXOS_BAR_MODE_RANGE) return SINXOS_SLIDER_MODE_RANGE;
    else return SINXOS_SLIDER_MODE_NORMAL;
}

/**
 * Give the slider is in symmetrical mode or not
 * @param obj       pointer to slider object
 * @return          true: in symmetrical mode false : not in
*/
static inline bool sinxos_slider_is_symmetrical(sinxos_obj_t * obj)
{
    return sinxos_bar_is_symmetrical(obj);
}

#ifdef __cplusplus
} /*extern "C"*/
#endif

