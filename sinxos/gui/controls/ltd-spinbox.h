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
#include "sinxos/gui/controls/ltd-input.h"

#define LTD_SPINBOX_MAX_DIGIT_COUNT 10


/*Data of spinbox*/
typedef struct {
    ltd_input_t ta;   /*Ext. of ancestor*/
    /*New data for this type*/
    int32_t value;
    int32_t range_max;
    int32_t range_min;
    int32_t step;
    uint32_t digit_count : 4;
    uint32_t dec_point_pos : 4; /*if 0, there is no separator and the number is an integer*/
    uint32_t rollover : 1;   /* Set to true for rollover functionality*/
    uint32_t digit_step_dir : 2; /* the direction the digit will step on encoder button press when editing*/
} ltd_spinbox_t;

extern const ltd_obj_class_t ltd_spinbox_class;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create a spinbox object
 * @param parent    pointer to an object, it will be the parent of the new spinbox
 * @return          pointer to the created spinbox
 */
ltd_obj_t * ltd_spinbox_create(ltd_obj_t * parent);

/*=====================
 * Setter functions
 *====================*/

/**
 * Set spinbox value
 * @param obj   pointer to spinbox
 * @param v     value to be set
 */
void ltd_spinbox_set_value(ltd_obj_t * obj, int32_t v);

/**
 * Set spinbox rollover function
 * @param obj       pointer to spinbox
 * @param rollover  true or false to enable or disable (default)
 */
void ltd_spinbox_set_rollover(ltd_obj_t * obj, bool rollover);

/**
 * Set spinbox digit format (digit count and decimal format)
 * @param obj           pointer to spinbox
 * @param digit_count   number of digit excluding the decimal separator and the sign
 * @param sep_pos       number of digit before the decimal point. If 0, decimal point is not
 * shown
 */
void ltd_spinbox_set_digit_format(ltd_obj_t * obj, uint32_t digit_count, uint32_t sep_pos);

/**
 * Set spinbox step
 * @param obj   pointer to spinbox
 * @param step  steps on increment/decrement. Can be 1, 10, 100, 1000, etc the digit that will change.
 */
void ltd_spinbox_set_step(ltd_obj_t * obj, uint32_t step);

/**
 * Set spinbox value range
 * @param obj       pointer to spinbox
 * @param range_min maximum value, inclusive
 * @param range_max minimum value, inclusive
 */
void ltd_spinbox_set_range(ltd_obj_t * obj, int32_t range_min, int32_t range_max);

/**
 * Set cursor position to a specific digit for edition
 * @param obj   pointer to spinbox
 * @param pos   selected position in spinbox
 */
void ltd_spinbox_set_cursor_pos(ltd_obj_t * obj, uint32_t pos);

/**
 * Set direction of digit step when clicking an encoder button while in editing mode
 * @param obj           pointer to spinbox
 * @param direction     the direction (LTD_DIR_RIGHT or LTD_DIR_LEFT)
 */
void ltd_spinbox_set_digit_step_direction(ltd_obj_t * obj, ltd_dir_t direction);

/*=====================
 * Getter functions
 *====================*/

/**
 * Get spinbox rollover function status
 * @param obj   pointer to spinbox
 */
bool ltd_spinbox_get_rollover(ltd_obj_t * obj);

/**
 * Get the spinbox numeral value (user has to convert to float according to its digit format)
 * @param obj   pointer to spinbox
 * @return      value integer value of the spinbox
 */
int32_t ltd_spinbox_get_value(ltd_obj_t * obj);

/**
 * Get the spinbox step value (user has to convert to float according to its digit format)
 * @param obj   pointer to spinbox
 * @return      value integer step value of the spinbox
 */
int32_t ltd_spinbox_get_step(ltd_obj_t * obj);

/*=====================
 * Other functions
 *====================*/

/**
 * Select next lower digit for edition by dividing the step by 10
 * @param obj   pointer to spinbox
 */
void ltd_spinbox_step_next(ltd_obj_t * obj);

/**
 * Select next higher digit for edition by multiplying the step by 10
 * @param obj   pointer to spinbox
 */
void ltd_spinbox_step_prev(ltd_obj_t * obj);

/**
 * Increment spinbox value by one step
 * @param obj   pointer to spinbox
 */
void ltd_spinbox_increment(ltd_obj_t * obj);

/**
 * Decrement spinbox value by one step
 * @param obj   pointer to spinbox
 */
void ltd_spinbox_decrement(ltd_obj_t * obj);

#ifdef __cplusplus
} /*extern "C"*/
#endif
