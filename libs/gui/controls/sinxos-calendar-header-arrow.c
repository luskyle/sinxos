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

#include "sinxos/gui/controls/ltd-calendar-header-arrow.h"
#include "sinxos/gui/controls/ltd-calendar.h"
#include "sinxos/gui/controls/ltd-button.h"
#include "sinxos/gui/controls/ltd-text.h"
#include "sinxos/gui/controls/ltd-flex.h"
#include "sinxos/gui/controls/ltd-text-private.h"

#if defined(CONFIG_USE_CALENDAR) && defined(CONFIG_USE_CALENDAR_HEADER_ARROW)

/**********************
 *  STATIC PROTOTYPES
 **********************/
static void my_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void month_event_cb(ltd_event_t * e);
static void value_changed_event_cb(ltd_event_t * e);

/**********************
 *  STATIC VARIABLES
 **********************/

const ltd_obj_class_t ltd_calendar_header_arrow_class = {
    .base_class = &ltd_obj_class,
    .constructor_cb = my_constructor,
    .width_def = LTD_PCT(100),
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

ltd_obj_t * ltd_calendar_header_arrow_create(ltd_obj_t * parent)
{
    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_calendar_header_arrow_class, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

/**********************
 *  STATIC FUNCTIONS
 **********************/

static void my_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_obj_move_to_index(obj, 0);

    ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_ROW);
    ltd_obj_set_flex_align(obj, LTD_FLEX_ALIGN_START, LTD_FLEX_ALIGN_CENTER, LTD_FLEX_ALIGN_START);

    ltd_obj_t * mo_prev = ltd_button_create(obj, "primary", GUI_BRAND_COLOR);
    ltd_obj_set_style_bg_image_src(mo_prev, LTD_SYMBOL_LEFT, 0);
    ltd_obj_set_height(mo_prev, ltd_pct(100));
    ltd_obj_update_layout(mo_prev);
    int32_t btn_size = ltd_obj_get_height(mo_prev);
    ltd_obj_set_width(mo_prev, btn_size);

    ltd_obj_add_event_cb(mo_prev, month_event_cb, GUI_EVENT_CLICKED, NULL);
    ltd_obj_remove_flag(mo_prev, LTD_OBJ_FLAG_CLICK_FOCUSABLE);

    ltd_obj_t * label = ltd_text_create(obj, NULL);
    ltd_text_set_long_mode(label, LTD_LABEL_LONG_SCROLL_CIRCULAR);
    ltd_obj_set_style_text_align(label, LTD_TEXT_ALIGN_CENTER, 0);
    ltd_obj_set_flex_grow(label, 1);

    ltd_obj_t * mo_next = ltd_button_create(obj, "primary", GUI_BRAND_COLOR);
    ltd_obj_set_style_bg_image_src(mo_next, LTD_SYMBOL_RIGHT, 0);
    ltd_obj_set_size(mo_next, btn_size, btn_size);

    ltd_obj_add_event_cb(mo_next, month_event_cb, GUI_EVENT_CLICKED, NULL);
    ltd_obj_remove_flag(mo_next, LTD_OBJ_FLAG_CLICK_FOCUSABLE);

    ltd_obj_add_event_cb(obj, value_changed_event_cb, GUI_EVENT_VALUE_CHANGED, NULL);
    /*Refresh the drop downs*/
    ltd_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
}

static void month_event_cb(ltd_event_t * e)
{
    ltd_obj_t * btn = ltd_event_get_current_target(e);

    ltd_obj_t * header = ltd_obj_get_parent(btn);
    ltd_obj_t * calendar = ltd_obj_get_parent(header);

    const ltd_calendar_date_t * d;
    d = ltd_calendar_get_showed_date(calendar);
    ltd_calendar_date_t newd = *d;

    /*The last child is the right button*/
    if(ltd_obj_get_child(header, 0) == btn) {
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

    ltd_calendar_set_showed_date(calendar, newd.year, newd.month);

    ltd_obj_t * label = ltd_obj_get_child(header, 1);
    ltd_text_set_text_fmt(label, "%d %s", newd.year, month_names_def[newd.month - 1]);
}

static void value_changed_event_cb(ltd_event_t * e)
{
    ltd_obj_t * header = ltd_event_get_current_target(e);
    ltd_obj_t * calendar = ltd_obj_get_parent(header);

    const ltd_calendar_date_t * cur_date = ltd_calendar_get_showed_date(calendar);
    ltd_obj_t * label = ltd_obj_get_child(header, 1);
    ltd_text_set_text_fmt(label, "%d %s", cur_date->year, month_names_def[cur_date->month - 1]);
}

#endif /*CONFIG_USE_CALENDAR_HEADER_ARROW*/
