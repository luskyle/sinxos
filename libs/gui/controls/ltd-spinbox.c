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

#include "sinxos/gui/controls/ltd-spinbox.h"
#include "sinxos/assert.h"
#include "sinxos/string.h"
#include "sinxos/stdlib.h"
#include "sinxos/math/math.h"

#ifdef CONFIG_USE_SPINBOX

#define MY_CLASS    &ltd_spinbox_class
#define LTD_SPINBOX_MAX_DIGIT_COUNT_WITH_8BYTES (LTD_SPINBOX_MAX_DIGIT_COUNT + 8U)
#define LTD_SPINBOX_MAX_DIGIT_COUNT_WITH_4BYTES (LTD_SPINBOX_MAX_DIGIT_COUNT + 4U)


static void ltd_spinbox_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_spinbox_event(const ltd_obj_class_t * class_p, ltd_event_t * e);
static void ltd_spinbox_updatevalue(ltd_obj_t * obj);


const ltd_obj_class_t ltd_spinbox_class = {
    .constructor_cb = ltd_spinbox_constructor,
    .event_cb = ltd_spinbox_event,
    .width_def = CONFIG_DPI,
    .instance_size = sizeof(ltd_spinbox_t),
    .editable = LTD_OBJ_CLASS_EDITABLE_TRUE,
    .base_class = &ltd_input_class,
    .name = "spinbox",
};

ltd_obj_t * ltd_spinbox_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void ltd_spinbox_set_value(ltd_obj_t * obj, int32_t v)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_spinbox_t * spinbox = (ltd_spinbox_t *)obj;

    if(v > spinbox->range_max) v = spinbox->range_max;
    if(v < spinbox->range_min) v = spinbox->range_min;

    spinbox->value = v;

    ltd_spinbox_updatevalue(obj);
}

void ltd_spinbox_set_rollover(ltd_obj_t * obj, bool rollover)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_spinbox_t * spinbox = (ltd_spinbox_t *)obj;

    spinbox->rollover = rollover;
}

void ltd_spinbox_set_digit_format(ltd_obj_t * obj, uint32_t digit_count, uint32_t sep_pos)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_spinbox_t * spinbox = (ltd_spinbox_t *)obj;

    if(digit_count > LTD_SPINBOX_MAX_DIGIT_COUNT) digit_count = LTD_SPINBOX_MAX_DIGIT_COUNT;

    if(sep_pos >= digit_count) sep_pos = 0;

    if(digit_count < LTD_SPINBOX_MAX_DIGIT_COUNT) {
        const int64_t max_val = powf(10.0f, digit_count);
        if(spinbox->range_max > max_val - 1) spinbox->range_max = max_val - 1;
        if(spinbox->range_min < -max_val  + 1) spinbox->range_min = -max_val  + 1;
    }

    spinbox->digit_count   = digit_count;
    spinbox->dec_point_pos = sep_pos;

    ltd_spinbox_updatevalue(obj);
}

void ltd_spinbox_set_step(ltd_obj_t * obj, uint32_t step)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_spinbox_t * spinbox = (ltd_spinbox_t *)obj;

    spinbox->step = step;
    ltd_spinbox_updatevalue(obj);
}

void ltd_spinbox_set_range(ltd_obj_t * obj, int32_t range_min, int32_t range_max)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_spinbox_t * spinbox = (ltd_spinbox_t *)obj;

    spinbox->range_max = range_max;
    spinbox->range_min = range_min;

    if(spinbox->value > spinbox->range_max) spinbox->value = spinbox->range_max;
    if(spinbox->value < spinbox->range_min) spinbox->value = spinbox->range_min;

    ltd_spinbox_updatevalue(obj);
}

void ltd_spinbox_set_cursor_pos(ltd_obj_t * obj, uint32_t pos)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_spinbox_t * spinbox = (ltd_spinbox_t *)obj;

    const int32_t step_limit = MAX2(spinbox->range_max, abs(spinbox->range_min));
    const int32_t new_step = powf(10.0f, pos);

    if(pos <= 0) spinbox->step = 1;
    else if(new_step <= step_limit) spinbox->step = new_step;

    ltd_spinbox_updatevalue(obj);
}

void ltd_spinbox_set_digit_step_direction(ltd_obj_t * obj, ltd_dir_t direction)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_spinbox_t * spinbox = (ltd_spinbox_t *)obj;
    spinbox->digit_step_dir = direction;

    ltd_spinbox_updatevalue(obj);
}
/*=====================
 * Getter functions
 *====================*/

int32_t ltd_spinbox_get_value(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_spinbox_t * spinbox = (ltd_spinbox_t *)obj;

    return spinbox->value;
}

int32_t ltd_spinbox_get_step(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_spinbox_t * spinbox = (ltd_spinbox_t *)obj;

    return spinbox->step;
}

/*=====================
 * Other functions
 *====================*/

void ltd_spinbox_step_next(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_spinbox_t * spinbox = (ltd_spinbox_t *)obj;

    const int32_t new_step = spinbox->step / 10;
    spinbox->step = (new_step > 0) ? new_step : 1;

    ltd_spinbox_updatevalue(obj);
}

void ltd_spinbox_step_prev(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_spinbox_t * spinbox = (ltd_spinbox_t *)obj;

    const int32_t step_limit = MAX2(spinbox->range_max, abs(spinbox->range_min));
    const int32_t new_step = spinbox->step * 10;
    if(new_step <= step_limit) spinbox->step = new_step;

    ltd_spinbox_updatevalue(obj);
}

bool ltd_spinbox_get_rollover(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_spinbox_t * spinbox = (ltd_spinbox_t *)obj;

    return spinbox->rollover;
}

void ltd_spinbox_increment(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_spinbox_t * spinbox = (ltd_spinbox_t *)obj;

    int32_t v = spinbox->value;
    /* Special mode when zero crossing. E.g -3+10 should be 3, not 7.
     * Pretend we are on -7 now.*/
    if((spinbox->value < 0) && (spinbox->value + spinbox->step) > 0) {
        v = -(spinbox->step + spinbox->value);
    }

    if(v + spinbox->step <= spinbox->range_max) {
        v += spinbox->step;
    }
    else {
        /*Rollover?*/
        if((spinbox->rollover) && (spinbox->value == spinbox->range_max))
            v = spinbox->range_min;
        else
            v = spinbox->range_max;
    }

    if(v != spinbox->value) {
        spinbox->value = v;
        ltd_spinbox_updatevalue(obj);
    }
}

void ltd_spinbox_decrement(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_spinbox_t * spinbox = (ltd_spinbox_t *)obj;

    int32_t v = spinbox->value;
    /* Special mode when zero crossing. E.g 3-10 should be -3, not -7.
     * Pretend we are on 7 now.*/
    if((spinbox->value > 0) && (spinbox->value - spinbox->step) < 0) {
        v = spinbox->step - spinbox->value;
    }

    if(v - spinbox->step >= spinbox->range_min) {
        v -= spinbox->step;
    }
    else {
        /*Rollover?*/
        if((spinbox->rollover) && (spinbox->value == spinbox->range_min))
            v = spinbox->range_max;
        else
            v = spinbox->range_min;
    }

    if(v != spinbox->value) {
        spinbox->value = v;
        ltd_spinbox_updatevalue(obj);
    }
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_spinbox_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_LOG_TRACE("begin");

    ltd_spinbox_t * spinbox = (ltd_spinbox_t *)obj;

    /*Initialize the allocated 'ext'*/
    spinbox->value              = 0;
    spinbox->dec_point_pos      = 0;
    spinbox->digit_count        = 5;
    spinbox->step               = 1;
    spinbox->range_max          = 99999;
    spinbox->range_min          = -99999;
    spinbox->rollover           = false;
    spinbox->digit_step_dir     = LTD_DIR_RIGHT;

    ltd_input_set_one_line(obj, true);
    ltd_input_set_cursor_click_pos(obj, true);

    ltd_spinbox_updatevalue(obj);

    LTD_LOG_TRACE("Spinbox constructor finished");
}

static void ltd_spinbox_event(const ltd_obj_class_t * class_p, ltd_event_t * e)
{
    /*Call the ancestor's event handler*/
    bool res = true;
    res = ltd_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    const ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_spinbox_t * spinbox = (ltd_spinbox_t *)obj;
    if(code == GUI_EVENT_RELEASED) {
        /*If released with an ENCODER then move to the next digit*/
        ltd_indev_t * indev = ltd_indev_active();
        if(ltd_indev_get_type(indev) == LTD_INDEV_TYPE_ENCODER && ltd_group_get_editing(ltd_obj_get_group(obj))) {
            if(spinbox->digit_count > 1) {
                if(spinbox->digit_step_dir == LTD_DIR_RIGHT) {
                    if(spinbox->step > 1) {
                        ltd_spinbox_step_next(obj);
                    }
                    else {
                        /*Restart from the MSB*/
                        spinbox->step = powf(10.0f, spinbox->digit_count - 2);
                        ltd_spinbox_step_prev(obj);
                    }
                }
                else {
                    if(spinbox->step < powf(10.0f, spinbox->digit_count - 1)) {
                        ltd_spinbox_step_prev(obj);
                    }
                    else {
                        /*Restart from the LSB*/
                        spinbox->step = 10;
                        ltd_spinbox_step_next(obj);
                    }
                }
            }
        }
        /*The cursor has been positioned to a digit.
         * Set `step` accordingly*/
        else {
            const char * txt = ltd_input_get_text(obj);
            const size_t txt_len = strlen(txt);

            /* Check cursor position */
            /* Cursor is in '.' digit */
            if(txt[spinbox->ta.cursor.pos] == '.') {
                ltd_input_cursor_left(obj);
            }
            /* Cursor is already in the right-most digit */
            else if(spinbox->ta.cursor.pos == (uint32_t)txt_len) {
                ltd_input_set_cursor_pos(obj, txt_len - 1);
            }
            /* Cursor is already in the left-most digit AND range_min is negative */
            else if(spinbox->ta.cursor.pos == 0 && spinbox->range_min < 0) {
                ltd_input_set_cursor_pos(obj, 1);
            }

            /* Handle spinbox with decimal point (spinbox->dec_point_pos != 0) */
            uint32_t cp = spinbox->ta.cursor.pos;
            if(spinbox->ta.cursor.pos > spinbox->dec_point_pos && spinbox->dec_point_pos != 0) cp--;

            const size_t len = spinbox->digit_count - 1;
            uint32_t pos = len - cp;

            if(spinbox->range_min < 0) pos++;

            spinbox->step = 1;
            uint32_t i;
            for(i = 0; i < pos; i++) spinbox->step *= 10;
        }
    }
    else if(code == GUI_EVENT_KEY) {
        ltd_indev_type_t indev_type = ltd_indev_get_type(ltd_indev_active());

        uint32_t c = *((uint32_t *)ltd_event_get_param(e)); /*uint32_t because can be UTF-8*/
        if(c == LTD_KEY_RIGHT) {
            if(indev_type == LTD_INDEV_TYPE_ENCODER)
                ltd_spinbox_increment(obj);
            else
                ltd_spinbox_step_next(obj);
        }
        else if(c == LTD_KEY_LEFT) {
            if(indev_type == LTD_INDEV_TYPE_ENCODER)
                ltd_spinbox_decrement(obj);
            else
                ltd_spinbox_step_prev(obj);
        }
        else if(c == LTD_KEY_UP) {
            ltd_spinbox_increment(obj);
        }
        else if(c == LTD_KEY_DOWN) {
            ltd_spinbox_decrement(obj);
        }
        else {
            ltd_input_add_char(obj, c);
        }
    }
}

static void ltd_spinbox_updatevalue(ltd_obj_t * obj)
{
    ltd_spinbox_t * spinbox = (ltd_spinbox_t *)obj;

    /* LTD_SPINBOX_MAX_DIGIT_COUNT_WITH_8BYTES (18): Max possible digit_count value (15) + sign + decimal point + NULL terminator */
    char textarea_txt[LTD_SPINBOX_MAX_DIGIT_COUNT_WITH_8BYTES] = {0U};
    char * buf_p = textarea_txt;

    uint32_t cur_shift_left = 0;
    if(spinbox->range_min < 0) {  /*hide sign if there are only positive values*/
        /*Add the sign*/
        (*buf_p) = spinbox->value >= 0 ? '+' : '-';
        buf_p++;
    }
    else {
        /*Cursor need shift to left*/
        cur_shift_left++;
    }

    /*Convert the numbers to string (the sign is already handled so always convert positive number)*/
    char digits[LTD_SPINBOX_MAX_DIGIT_COUNT_WITH_4BYTES];
    snprintf(digits, LTD_SPINBOX_MAX_DIGIT_COUNT_WITH_4BYTES, "%" PRIu32, abs(spinbox->value));

    /*Add leading zeros*/
    int32_t i;
    const size_t digits_len = strlen(digits);

    const int leading_zeros_cnt = spinbox->digit_count - digits_len;
    if(leading_zeros_cnt) {
        for(i = (int32_t) digits_len; i >= 0; i--) {
            digits[i + leading_zeros_cnt] = digits[i];
        }
        /* NOTE: Substitute with memset? */
        for(i = 0; i < leading_zeros_cnt; i++) {
            digits[i] = '0';
        }
    }

    /*Add the decimal part*/
    const uint32_t intDigits = (spinbox->dec_point_pos == 0) ? spinbox->digit_count : spinbox->dec_point_pos;
    for(i = 0; i < (int32_t)intDigits && digits[i] != '\0'; i++) {
        (*buf_p) = digits[i];
        buf_p++;
    }

    /*Insert the decimal point*/
    if(spinbox->dec_point_pos) {
        (*buf_p) = '.';
        buf_p++;

        for(/*Leave i*/; i < spinbox->digit_count && digits[i] != '\0'; i++) {
            (*buf_p) = digits[i];
            buf_p++;
        }
    }

    /*Refresh the text*/
    ltd_input_set_text(obj, (char *)textarea_txt);

    /*Set the cursor position*/
    int32_t step = spinbox->step;
    uint32_t cur_pos = (uint32_t)spinbox->digit_count;
    while(step >= 10) {
        step /= 10;
        cur_pos--;
    }

    if(cur_pos > intDigits) cur_pos++; /*Skip the decimal point*/

    cur_pos -= cur_shift_left;

    ltd_input_set_cursor_pos(obj, cur_pos);
}

#endif /*CONFIG_USE_SPINBOX*/
