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

enum _ltd_arc_mode_t {
    LTD_ARC_MODE_NORMAL,
    LTD_ARC_MODE_SYMMETRICAL,
    LTD_ARC_MODE_REVERSE
};

typedef uint8_t ltd_arc_mode_t;

typedef struct {
    ltd_obj_t obj;
    int32_t rotation;
    ltd_value_precise_t indic_angle_start;
    ltd_value_precise_t indic_angle_end;
    ltd_value_precise_t bg_angle_start;
    ltd_value_precise_t bg_angle_end;
    int32_t value;              /*Current value of the arc*/
    int32_t min_value;          /*Minimum value of the arc*/
    int32_t max_value;          /*Maximum value of the arc*/
    uint32_t dragging    : 1;
    uint32_t type        : 2;
    uint32_t min_close   : 1;   /*1: the last pressed angle was closer to minimum end*/
    uint32_t in_out      : 1;   /* 1: The click was within the background arc angles. 0: Click outside */
    uint32_t chg_rate;          /*Drag angle rate of change of the arc (degrees/sec)*/
    uint32_t last_tick;         /*Last dragging event timestamp of the arc*/
    ltd_value_precise_t last_angle;         /*Last dragging angle of the arc*/
    int16_t knob_offset;        /*knob offset from the main arc*/
} ltd_arc_t;

extern const ltd_obj_class_t ltd_arc_class;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create an arc object
 * @param parent    pointer to an object, it will be the parent of the new arc
 * @return          pointer to the created arc
 */
ltd_obj_t * ltd_arc_create(ltd_obj_t * parent);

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
void ltd_arc_set_start_angle(ltd_obj_t * obj, ltd_value_precise_t start);

/**
 * Set the end angle of an arc. 0 deg: right, 90 bottom, etc.
 * @param obj       pointer to an arc object
 * @param end       the end angle  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
void ltd_arc_set_end_angle(ltd_obj_t * obj, ltd_value_precise_t end);

/**
 * Set the start and end angles
 * @param obj       pointer to an arc object
 * @param start     the start angle  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 * @param end       the end angle  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
void ltd_arc_set_angles(ltd_obj_t * obj, ltd_value_precise_t start, ltd_value_precise_t end);

/**
 * Set the start angle of an arc background. 0 deg: right, 90 bottom, etc.
 * @param obj       pointer to an arc object
 * @param start     the start angle  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
void ltd_arc_set_bg_start_angle(ltd_obj_t * obj, ltd_value_precise_t start);

/**
 * Set the start angle of an arc background. 0 deg: right, 90 bottom etc.
 * @param obj       pointer to an arc object
 * @param end       the end angle  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
void ltd_arc_set_bg_end_angle(ltd_obj_t * obj, ltd_value_precise_t end);

/**
 * Set the start and end angles of the arc background
 * @param obj       pointer to an arc object
 * @param start     the start angle  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 * @param end       the end angle  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
void ltd_arc_set_bg_angles(ltd_obj_t * obj, ltd_value_precise_t start, ltd_value_precise_t end);

/**
 * Set the rotation for the whole arc
 * @param obj           pointer to an arc object
 * @param rotation      rotation angle
 */
void ltd_arc_set_rotation(ltd_obj_t * obj, int32_t rotation);

/**
 * Set the type of arc.
 * @param obj       pointer to arc object
 * @param type      arc's mode
 */
void ltd_arc_set_mode(ltd_obj_t * obj, ltd_arc_mode_t type);

/**
 * Set a new value on the arc
 * @param obj       pointer to an arc object
 * @param value     new value
 */
void ltd_arc_set_value(ltd_obj_t * obj, int32_t value);

/**
 * Set minimum and the maximum values of an arc
 * @param obj       pointer to the arc object
 * @param min       minimum value
 * @param max       maximum value
 */
void ltd_arc_set_range(ltd_obj_t * obj, int32_t min, int32_t max);

/**
 * Set a change rate to limit the speed how fast the arc should reach the pressed point.
 * @param obj       pointer to an arc object
 * @param rate      the change rate
 */
void ltd_arc_set_change_rate(ltd_obj_t * obj, uint32_t rate);

/**
 * Set an offset angle for the knob
 * @param obj       pointer to an arc object
 * @param offset    knob offset from main arc in degrees
 */
void ltd_arc_set_knob_offset(ltd_obj_t * obj, int32_t offset);

/*=====================
 * Getter functions
 *====================*/

/**
 * Get the start angle of an arc.
 * @param obj       pointer to an arc object
 * @return          the start angle [0..360]  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
ltd_value_precise_t ltd_arc_get_angle_start(ltd_obj_t * obj);

/**
 * Get the end angle of an arc.
 * @param obj       pointer to an arc object
 * @return          the end angle [0..360]  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
ltd_value_precise_t ltd_arc_get_angle_end(ltd_obj_t * obj);

/**
 * Get the start angle of an arc background.
 * @param obj       pointer to an arc object
 * @return          the  start angle [0..360]  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
ltd_value_precise_t ltd_arc_get_bg_angle_start(ltd_obj_t * obj);

/**
 * Get the end angle of an arc background.
 * @param obj       pointer to an arc object
 * @return          the end angle [0..360]  (if `CONFIG_HAVE_FLOAT` is enabled it can be fractional too.)
 */
ltd_value_precise_t ltd_arc_get_bg_angle_end(ltd_obj_t * obj);

/**
 * Get the value of an arc
 * @param obj       pointer to an arc object
 * @return          the value of the arc
 */
int32_t ltd_arc_get_value(const ltd_obj_t * obj);

/**
 * Get the minimum value of an arc
 * @param obj       pointer to an arc object
 * @return          the minimum value of the arc
 */
int32_t ltd_arc_get_min_value(const ltd_obj_t * obj);

/**
 * Get the maximum value of an arc
 * @param obj       pointer to an arc object
 * @return          the maximum value of the arc
 */
int32_t ltd_arc_get_max_value(const ltd_obj_t * obj);

/**
 * Get whether the arc is type or not.
 * @param obj       pointer to an arc object
 * @return          arc's mode
 */
ltd_arc_mode_t ltd_arc_get_mode(const ltd_obj_t * obj);

/**
 * Get the rotation for the whole arc
 * @param obj       pointer to an arc object
 * @return          arc's current rotation
 */
int32_t ltd_arc_get_rotation(const ltd_obj_t * obj);

/**
 * Get the current knob angle offset
 * @param obj       pointer to an arc object
 * @return          arc's current knob offset
 */
int32_t ltd_arc_get_knob_offset(const ltd_obj_t * obj);

/*=====================
 * Other functions
 *====================*/

/**
 * Align an object to the current position of the arc (knob)
 * @param obj           pointer to an arc object
 * @param obj_to_align  pointer to an object to align
 * @param r_offset      consider the radius larger with this value (< 0: for smaller radius)
 */
void ltd_arc_align_obj_to_angle(const ltd_obj_t * obj, ltd_obj_t * obj_to_align, int32_t r_offset);

/**
 * Rotate an object to the current position of the arc (knob)
 * @param obj            pointer to an arc object
 * @param obj_to_rotate  pointer to an object to rotate
 * @param r_offset       consider the radius larger with this value (< 0: for smaller radius)
 */
void ltd_arc_rotate_obj_to_angle(const ltd_obj_t * obj, ltd_obj_t * obj_to_rotate, int32_t r_offset);


#ifdef __cplusplus
} /*extern "C"*/
#endif
