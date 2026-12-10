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

#include "sinxos/gui/controls/sinxos-calendar-header-arrow.h"
#include "sinxos/gui/controls/sinxos-calendar.h"
#include "sinxos/gui/controls/sinxos-button.h"
#include "sinxos/gui/controls/sinxos-text.h"
#include "sinxos/gui/controls/sinxos-flex.h"
#include "sinxos/gui/controls/sinxos-text-private.h"

#if defined(CONFIG_USE_CALENDAR) && defined(CONFIG_USE_CALENDAR_HEADER_ARROW)

/**********************
 *  STATIC PROTOTYPES
 **********************/
static void my_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void month_event_cb(sinxos_event_t * e);
static void value_changed_event_cb(sinxos_event_t * e);

/**********************
 *  STATIC VARIABLES
 **********************/

const sinxos_obj_class_t sinxos_calendar_header_arrow_class = {
    .base_class = &sinxos_obj_class,
    .constructor_cb = my_constructor,
    .width_def = SINXOS_PCT(100),
    .height_def = CONFIG_DPI / 3,
    .name = "calendar-header-arrow",
};

static const char * month_names_def[12] = CONFIG_CALENDAR_DEFAULT_MONTH_NAMES;

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

sinxos_obj_t * sinxos_calendar_header_arrow_create(sinxos_obj_t * parent)
{
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_calendar_header_arrow_class, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

/**********************
 *  STATIC FUNCTIONS
 **********************/

static void my_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_obj_move_to_index(obj, 0);

    sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_ROW);
    sinxos_obj_set_flex_align(obj, SINXOS_FLEX_ALIGN_START, SINXOS_FLEX_ALIGN_CENTER, SINXOS_FLEX_ALIGN_START);

    sinxos_obj_t * mo_prev = sinxos_button_create(obj, "primary", GUI_BRAND_COLOR);
    sinxos_obj_set_style_bg_image_src(mo_prev, SINXOS_SYMBOL_LEFT, 0);
    sinxos_obj_set_height(mo_prev, sinxos_pct(100));
    sinxos_obj_update_layout(mo_prev);
    int32_t btn_size = sinxos_obj_get_height(mo_prev);
    sinxos_obj_set_width(mo_prev, btn_size);

    sinxos_obj_add_event_cb(mo_prev, month_event_cb, GUI_EVENT_CLICKED, NULL);
    sinxos_obj_remove_flag(mo_prev, SINXOS_OBJ_FLAG_CLICK_FOCUSABLE);

    sinxos_obj_t * label = sinxos_text_create(obj, NULL);
    sinxos_text_set_long_mode(label, SINXOS_LABEL_LONG_SCROLL_CIRCULAR);
    sinxos_obj_set_style_text_align(label, SINXOS_TEXT_ALIGN_CENTER, 0);
    sinxos_obj_set_flex_grow(label, 1);

    sinxos_obj_t * mo_next = sinxos_button_create(obj, "primary", GUI_BRAND_COLOR);
    sinxos_obj_set_style_bg_image_src(mo_next, SINXOS_SYMBOL_RIGHT, 0);
    sinxos_obj_set_size(mo_next, btn_size, btn_size);

    sinxos_obj_add_event_cb(mo_next, month_event_cb, GUI_EVENT_CLICKED, NULL);
    sinxos_obj_remove_flag(mo_next, SINXOS_OBJ_FLAG_CLICK_FOCUSABLE);

    sinxos_obj_add_event_cb(obj, value_changed_event_cb, GUI_EVENT_VALUE_CHANGED, NULL);
    /*Refresh the drop downs*/
    sinxos_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
}

static void month_event_cb(sinxos_event_t * e)
{
    sinxos_obj_t * btn = sinxos_event_get_current_target(e);

    sinxos_obj_t * header = sinxos_obj_get_parent(btn);
    sinxos_obj_t * calendar = sinxos_obj_get_parent(header);

    const sinxos_calendar_date_t * d;
    d = sinxos_calendar_get_showed_date(calendar);
    sinxos_calendar_date_t newd = *d;

    /*The last child is the right button*/
    if(sinxos_obj_get_child(header, 0) == btn) {
        if(newd.month == 1) {
            newd.month = 12;
            newd.year --;
        }
        else {
            newd.month --;
        }
    }
    else {
        if(newd.month == 12) {
            newd.month = 1;
            newd.year ++;
        }
        else {
            newd.month ++;
        }
    }

    sinxos_calendar_set_showed_date(calendar, newd.year, newd.month);

    sinxos_obj_t * label = sinxos_obj_get_child(header, 1);
    sinxos_text_set_text_fmt(label, "%d %s", newd.year, month_names_def[newd.month - 1]);
}

static void value_changed_event_cb(sinxos_event_t * e)
{
    sinxos_obj_t * header = sinxos_event_get_current_target(e);
    sinxos_obj_t * calendar = sinxos_obj_get_parent(header);

    const sinxos_calendar_date_t * cur_date = sinxos_calendar_get_showed_date(calendar);
    sinxos_obj_t * label = sinxos_obj_get_child(header, 1);
    sinxos_text_set_text_fmt(label, "%d %s", cur_date->year, month_names_def[cur_date->month - 1]);
}

#endif /*CONFIG_USE_CALENDAR_HEADER_ARROW*/
