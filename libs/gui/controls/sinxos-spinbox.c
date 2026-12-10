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

#include "sinxos/gui/controls/sinxos-spinbox.h"
#include "sinxos/assert.h"
#include "sinxos/string.h"
#include "sinxos/stdlib.h"
#include "sinxos/math/math.h"

#ifdef CONFIG_USE_SPINBOX

#define MY_CLASS    &sinxos_spinbox_class
#define SINXOS_SPINBOX_MAX_DIGIT_COUNT_WITH_8BYTES (SINXOS_SPINBOX_MAX_DIGIT_COUNT + 8U)
#define SINXOS_SPINBOX_MAX_DIGIT_COUNT_WITH_4BYTES (SINXOS_SPINBOX_MAX_DIGIT_COUNT + 4U)


static void sinxos_spinbox_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_spinbox_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);
static void sinxos_spinbox_updatevalue(sinxos_obj_t * obj);


const sinxos_obj_class_t sinxos_spinbox_class = {
    .constructor_cb = sinxos_spinbox_constructor,
    .event_cb = sinxos_spinbox_event,
    .width_def = CONFIG_DPI,
    .instance_size = sizeof(sinxos_spinbox_t),
    .editable = SINXOS_OBJ_CLASS_EDITABLE_TRUE,
    .base_class = &sinxos_input_class,
    .name = "spinbox",
};

sinxos_obj_t * sinxos_spinbox_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void sinxos_spinbox_set_value(sinxos_obj_t * obj, int32_t v)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_spinbox_t * spinbox = (sinxos_spinbox_t *)obj;

    if(v > spinbox->range_max) v = spinbox->range_max;
    if(v < spinbox->range_min) v = spinbox->range_min;

    spinbox->value = v;

    sinxos_spinbox_updatevalue(obj);
}

void sinxos_spinbox_set_rollover(sinxos_obj_t * obj, bool rollover)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_spinbox_t * spinbox = (sinxos_spinbox_t *)obj;

    spinbox->rollover = rollover;
}

void sinxos_spinbox_set_digit_format(sinxos_obj_t * obj, uint32_t digit_count, uint32_t sep_pos)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_spinbox_t * spinbox = (sinxos_spinbox_t *)obj;

    if(digit_count > SINXOS_SPINBOX_MAX_DIGIT_COUNT) digit_count = SINXOS_SPINBOX_MAX_DIGIT_COUNT;

    if(sep_pos >= digit_count) sep_pos = 0;

    if(digit_count < SINXOS_SPINBOX_MAX_DIGIT_COUNT) {
        const int64_t max_val = powf(10.0f, digit_count);
        if(spinbox->range_max > max_val - 1) spinbox->range_max = max_val - 1;
        if(spinbox->range_min < -max_val  + 1) spinbox->range_min = -max_val  + 1;
    }

    spinbox->digit_count   = digit_count;
    spinbox->dec_point_pos = sep_pos;

    sinxos_spinbox_updatevalue(obj);
}

void sinxos_spinbox_set_step(sinxos_obj_t * obj, uint32_t step)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_spinbox_t * spinbox = (sinxos_spinbox_t *)obj;

    spinbox->step = step;
    sinxos_spinbox_updatevalue(obj);
}

void sinxos_spinbox_set_range(sinxos_obj_t * obj, int32_t range_min, int32_t range_max)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_spinbox_t * spinbox = (sinxos_spinbox_t *)obj;

    spinbox->range_max = range_max;
    spinbox->range_min = range_min;

    if(spinbox->value > spinbox->range_max) spinbox->value = spinbox->range_max;
    if(spinbox->value < spinbox->range_min) spinbox->value = spinbox->range_min;

    sinxos_spinbox_updatevalue(obj);
}

void sinxos_spinbox_set_cursor_pos(sinxos_obj_t * obj, uint32_t pos)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_spinbox_t * spinbox = (sinxos_spinbox_t *)obj;

    const int32_t step_limit = MAX2(spinbox->range_max, abs(spinbox->range_min));
    const int32_t new_step = powf(10.0f, pos);

    if(pos <= 0) spinbox->step = 1;
    else if(new_step <= step_limit) spinbox->step = new_step;

    sinxos_spinbox_updatevalue(obj);
}

void sinxos_spinbox_set_digit_step_direction(sinxos_obj_t * obj, sinxos_dir_t direction)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_spinbox_t * spinbox = (sinxos_spinbox_t *)obj;
    spinbox->digit_step_dir = direction;

    sinxos_spinbox_updatevalue(obj);
}
/*=====================
 * Getter functions
 *====================*/

int32_t sinxos_spinbox_get_value(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_spinbox_t * spinbox = (sinxos_spinbox_t *)obj;

    return spinbox->value;
}

int32_t sinxos_spinbox_get_step(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_spinbox_t * spinbox = (sinxos_spinbox_t *)obj;

    return spinbox->step;
}

/*=====================
 * Other functions
 *====================*/

void sinxos_spinbox_step_next(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_spinbox_t * spinbox = (sinxos_spinbox_t *)obj;

    const int32_t new_step = spinbox->step / 10;
    spinbox->step = (new_step > 0) ? new_step : 1;

    sinxos_spinbox_updatevalue(obj);
}

void sinxos_spinbox_step_prev(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_spinbox_t * spinbox = (sinxos_spinbox_t *)obj;

    const int32_t step_limit = MAX2(spinbox->range_max, abs(spinbox->range_min));
    const int32_t new_step = spinbox->step * 10;
    if(new_step <= step_limit) spinbox->step = new_step;

    sinxos_spinbox_updatevalue(obj);
}

bool sinxos_spinbox_get_rollover(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_spinbox_t * spinbox = (sinxos_spinbox_t *)obj;

    return spinbox->rollover;
}

void sinxos_spinbox_increment(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_spinbox_t * spinbox = (sinxos_spinbox_t *)obj;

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
        sinxos_spinbox_updatevalue(obj);
    }
}

void sinxos_spinbox_decrement(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_spinbox_t * spinbox = (sinxos_spinbox_t *)obj;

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
        sinxos_spinbox_updatevalue(obj);
    }
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_spinbox_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_LOG_TRACE("begin");

    sinxos_spinbox_t * spinbox = (sinxos_spinbox_t *)obj;

    /*Initialize the allocated 'ext'*/
    spinbox->value              = 0;
    spinbox->dec_point_pos      = 0;
    spinbox->digit_count        = 5;
    spinbox->step               = 1;
    spinbox->range_max          = 99999;
    spinbox->range_min          = -99999;
    spinbox->rollover           = false;
    spinbox->digit_step_dir     = SINXOS_DIR_RIGHT;

    sinxos_input_set_one_line(obj, true);
    sinxos_input_set_cursor_click_pos(obj, true);

    sinxos_spinbox_updatevalue(obj);

    SINXOS_LOG_TRACE("Spinbox constructor finished");
}

static void sinxos_spinbox_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    /*Call the ancestor's event handler*/
    bool res = true;
    res = sinxos_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    const sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_spinbox_t * spinbox = (sinxos_spinbox_t *)obj;
    if(code == GUI_EVENT_RELEASED) {
        /*If released with an ENCODER then move to the next digit*/
        sinxos_indev_t * indev = sinxos_indev_active();
        if(sinxos_indev_get_type(indev) == SINXOS_INDEV_TYPE_ENCODER && sinxos_group_get_editing(sinxos_obj_get_group(obj))) {
            if(spinbox->digit_count > 1) {
                if(spinbox->digit_step_dir == SINXOS_DIR_RIGHT) {
                    if(spinbox->step > 1) {
                        sinxos_spinbox_step_next(obj);
                    }
                    else {
                        /*Restart from the MSB*/
                        spinbox->step = powf(10.0f, spinbox->digit_count - 2);
                        sinxos_spinbox_step_prev(obj);
                    }
                }
                else {
                    if(spinbox->step < powf(10.0f, spinbox->digit_count - 1)) {
                        sinxos_spinbox_step_prev(obj);
                    }
                    else {
                        /*Restart from the LSB*/
                        spinbox->step = 10;
                        sinxos_spinbox_step_next(obj);
                    }
                }
            }
        }
        /*The cursor has been positioned to a digit.
         * Set `step` accordingly*/
        else {
            const char * txt = sinxos_input_get_text(obj);
            const size_t txt_len = strlen(txt);

            /* Check cursor position */
            /* Cursor is in '.' digit */
            if(txt[spinbox->ta.cursor.pos] == '.') {
                sinxos_input_cursor_left(obj);
            }
            /* Cursor is already in the right-most digit */
            else if(spinbox->ta.cursor.pos == (uint32_t)txt_len) {
                sinxos_input_set_cursor_pos(obj, txt_len - 1);
            }
            /* Cursor is already in the left-most digit AND range_min is negative */
            else if(spinbox->ta.cursor.pos == 0 && spinbox->range_min < 0) {
                sinxos_input_set_cursor_pos(obj, 1);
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
        sinxos_indev_type_t indev_type = sinxos_indev_get_type(sinxos_indev_active());

        uint32_t c = *((uint32_t *)sinxos_event_get_param(e)); /*uint32_t because can be UTF-8*/
        if(c == SINXOS_KEY_RIGHT) {
            if(indev_type == SINXOS_INDEV_TYPE_ENCODER)
                sinxos_spinbox_increment(obj);
            else
                sinxos_spinbox_step_next(obj);
        }
        else if(c == SINXOS_KEY_LEFT) {
            if(indev_type == SINXOS_INDEV_TYPE_ENCODER)
                sinxos_spinbox_decrement(obj);
            else
                sinxos_spinbox_step_prev(obj);
        }
        else if(c == SINXOS_KEY_UP) {
            sinxos_spinbox_increment(obj);
        }
        else if(c == SINXOS_KEY_DOWN) {
            sinxos_spinbox_decrement(obj);
        }
        else {
            sinxos_input_add_char(obj, c);
        }
    }
}

static void sinxos_spinbox_updatevalue(sinxos_obj_t * obj)
{
    sinxos_spinbox_t * spinbox = (sinxos_spinbox_t *)obj;

    /* SINXOS_SPINBOX_MAX_DIGIT_COUNT_WITH_8BYTES (18): Max possible digit_count value (15) + sign + decimal point + NULL terminator */
    char textarea_txt[SINXOS_SPINBOX_MAX_DIGIT_COUNT_WITH_8BYTES] = {0U};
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
    char digits[SINXOS_SPINBOX_MAX_DIGIT_COUNT_WITH_4BYTES];
    snprintf(digits, SINXOS_SPINBOX_MAX_DIGIT_COUNT_WITH_4BYTES, "%" PRIu32, abs(spinbox->value));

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
    sinxos_input_set_text(obj, (char *)textarea_txt);

    /*Set the cursor position*/
    int32_t step = spinbox->step;
    uint32_t cur_pos = (uint32_t)spinbox->digit_count;
    while(step >= 10) {
        step /= 10;
        cur_pos--;
    }

    if(cur_pos > intDigits) cur_pos++; /*Skip the decimal point*/

    cur_pos -= cur_shift_left;

    sinxos_input_set_cursor_pos(obj, cur_pos);
}

#endif /*CONFIG_USE_SPINBOX*/
