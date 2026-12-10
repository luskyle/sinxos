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

enum _sinxos_arc_mode_t {
    SINXOS_ARC_MODE_NORMAL,
    SINXOS_ARC_MODE_SYMMETRICAL,
    SINXOS_ARC_MODE_REVERSE
};

typedef uint8_t sinxos_arc_mode_t;

typedef struct {
    sinxos_obj_t obj;
    int32_t rotation;
    sinxos_value_precise_t indic_angle_start;
    sinxos_value_precise_t indic_angle_end;
    sinxos_value_precise_t bg_angle_start;
    sinxos_value_precise_t bg_angle_end;
    int32_t value;              /*Current value of the arc*/
    int32_t min_value;          /*Minimum value of the arc*/
    int32_t max_value;          /*Maximum value of the arc*/
    uint32_t dragging    : 1;
    uint32_t type        : 2;
    uint32_t min_close   : 1;   /*1: the last pressed angle was closer to minimum end*/
    uint32_t in_out      : 1;   /* 1: The click was within the background arc angles. 0: Click outside */
    uint32_t chg_rate;          /*Drag angle rate of change of the arc (degrees/sec)*/
    uint32_t last_tick;         /*Last dragging event timestamp of the arc*/
    sinxos_value_precise_t last_angle;         /*Last dragging angle of the arc*/
    int16_t knob_offset;        /*knob offset from the main arc*/
} sinxos_arc_t;

extern const sinxos_obj_class_t sinxos_arc_class;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create an arc object
 * @param parent    pointer to an object, it will be the parent of the new arc
 * @return          pointer to the created arc
 */
sinxos_obj_t * sinxos_arc_create(sinxos_obj_t * parent);

/*======================
 * Add/remove functions
 *=====================*/

/*=====================
 * Setter functions
 *====================*/

/**
 * Set the start angle of an arc. 0 deg: right, 90 bottom, etc.
 * @param obj       pointer to an arc object
 * @param start     the start angle. (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
void sinxos_arc_set_start_angle(sinxos_obj_t * obj, sinxos_value_precise_t start);

/**
 * Set the end angle of an arc. 0 deg: right, 90 bottom, etc.
 * @param obj       pointer to an arc object
 * @param end       the end angle  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
void sinxos_arc_set_end_angle(sinxos_obj_t * obj, sinxos_value_precise_t end);

/**
 * Set the start and end angles
 * @param obj       pointer to an arc object
 * @param start     the start angle  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 * @param end       the end angle  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
void sinxos_arc_set_angles(sinxos_obj_t * obj, sinxos_value_precise_t start, sinxos_value_precise_t end);

/**
 * Set the start angle of an arc background. 0 deg: right, 90 bottom, etc.
 * @param obj       pointer to an arc object
 * @param start     the start angle  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
void sinxos_arc_set_bg_start_angle(sinxos_obj_t * obj, sinxos_value_precise_t start);

/**
 * Set the start angle of an arc background. 0 deg: right, 90 bottom etc.
 * @param obj       pointer to an arc object
 * @param end       the end angle  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
void sinxos_arc_set_bg_end_angle(sinxos_obj_t * obj, sinxos_value_precise_t end);

/**
 * Set the start and end angles of the arc background
 * @param obj       pointer to an arc object
 * @param start     the start angle  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 * @param end       the end angle  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
void sinxos_arc_set_bg_angles(sinxos_obj_t * obj, sinxos_value_precise_t start, sinxos_value_precise_t end);

/**
 * Set the rotation for the whole arc
 * @param obj           pointer to an arc object
 * @param rotation      rotation angle
 */
void sinxos_arc_set_rotation(sinxos_obj_t * obj, int32_t rotation);

/**
 * Set the type of arc.
 * @param obj       pointer to arc object
 * @param type      arc's mode
 */
void sinxos_arc_set_mode(sinxos_obj_t * obj, sinxos_arc_mode_t type);

/**
 * Set a new value on the arc
 * @param obj       pointer to an arc object
 * @param value     new value
 */
void sinxos_arc_set_value(sinxos_obj_t * obj, int32_t value);

/**
 * Set minimum and the maximum values of an arc
 * @param obj       pointer to the arc object
 * @param min       minimum value
 * @param max       maximum value
 */
void sinxos_arc_set_range(sinxos_obj_t * obj, int32_t min, int32_t max);

/**
 * Set a change rate to limit the speed how fast the arc should reach the pressed point.
 * @param obj       pointer to an arc object
 * @param rate      the change rate
 */
void sinxos_arc_set_change_rate(sinxos_obj_t * obj, uint32_t rate);

/**
 * Set an offset angle for the knob
 * @param obj       pointer to an arc object
 * @param offset    knob offset from main arc in degrees
 */
void sinxos_arc_set_knob_offset(sinxos_obj_t * obj, int32_t offset);

/*=====================
 * Getter functions
 *====================*/

/**
 * Get the start angle of an arc.
 * @param obj       pointer to an arc object
 * @return          the start angle [0..360]  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
sinxos_value_precise_t sinxos_arc_get_angle_start(sinxos_obj_t * obj);

/**
 * Get the end angle of an arc.
 * @param obj       pointer to an arc object
 * @return          the end angle [0..360]  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
sinxos_value_precise_t sinxos_arc_get_angle_end(sinxos_obj_t * obj);

/**
 * Get the start angle of an arc background.
 * @param obj       pointer to an arc object
 * @return          the  start angle [0..360]  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
sinxos_value_precise_t sinxos_arc_get_bg_angle_start(sinxos_obj_t * obj);

/**
 * Get the end angle of an arc background.
 * @param obj       pointer to an arc object
 * @return          the end angle [0..360]  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
sinxos_value_precise_t sinxos_arc_get_bg_angle_end(sinxos_obj_t * obj);

/**
 * Get the value of an arc
 * @param obj       pointer to an arc object
 * @return          the value of the arc
 */
int32_t sinxos_arc_get_value(const sinxos_obj_t * obj);

/**
 * Get the minimum value of an arc
 * @param obj       pointer to an arc object
 * @return          the minimum value of the arc
 */
int32_t sinxos_arc_get_min_value(const sinxos_obj_t * obj);

/**
 * Get the maximum value of an arc
 * @param obj       pointer to an arc object
 * @return          the maximum value of the arc
 */
int32_t sinxos_arc_get_max_value(const sinxos_obj_t * obj);

/**
 * Get whether the arc is type or not.
 * @param obj       pointer to an arc object
 * @return          arc's mode
 */
sinxos_arc_mode_t sinxos_arc_get_mode(const sinxos_obj_t * obj);

/**
 * Get the rotation for the whole arc
 * @param obj       pointer to an arc object
 * @return          arc's current rotation
 */
int32_t sinxos_arc_get_rotation(const sinxos_obj_t * obj);

/**
 * Get the current knob angle offset
 * @param obj       pointer to an arc object
 * @return          arc's current knob offset
 */
int32_t sinxos_arc_get_knob_offset(const sinxos_obj_t * obj);

/*=====================
 * Other functions
 *====================*/

/**
 * Align an object to the current position of the arc (knob)
 * @param obj           pointer to an arc object
 * @param obj_to_align  pointer to an object to align
 * @param r_offset      consider the radius larger with this value (< 0: for smaller radius)
 */
void sinxos_arc_align_obj_to_angle(const sinxos_obj_t * obj, sinxos_obj_t * obj_to_align, int32_t r_offset);

/**
 * Rotate an object to the current position of the arc (knob)
 * @param obj            pointer to an arc object
 * @param obj_to_rotate  pointer to an object to rotate
 * @param r_offset       consider the radius larger with this value (< 0: for smaller radius)
 */
void sinxos_arc_rotate_obj_to_angle(const sinxos_obj_t * obj, sinxos_obj_t * obj_to_rotate, int32_t r_offset);


#ifdef __cplusplus
} /*extern "C"*/
#endif
