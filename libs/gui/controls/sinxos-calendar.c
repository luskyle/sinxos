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

#include "sinxos/gui/controls/sinxos-calendar.h"
#include "sinxos/stdio.h"
#include "sinxos/gui/styles/sinxos-theme.h"

#ifdef CONFIG_USE_CALENDAR


#define SINXOS_CALENDAR_CTRL_TODAY      SINXOS_BUTTONMATRIX_CTRL_CUSTOM_1
#define SINXOS_CALENDAR_CTRL_HIGHLIGHT  SINXOS_BUTTONMATRIX_CTRL_CUSTOM_2

#define MY_CLASS &sinxos_calendar_class

static void sinxos_calendar_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void draw_task_added_event_cb(sinxos_event_t * e);

static uint8_t get_day_of_week(uint32_t year, uint32_t month, uint32_t day);
static uint8_t get_month_length(int32_t year, int32_t month);
static uint8_t is_leap_year(uint32_t year);
static void highlight_update(sinxos_obj_t * calendar);

/**********************
 *  STATIC VARIABLES
 **********************/

const sinxos_obj_class_t sinxos_calendar_class = {
    .constructor_cb = sinxos_calendar_constructor,
    .width_def = (CONFIG_DPI * 3) / 2,
    .height_def = (CONFIG_DPI * 3) / 2,
    .group_def = SINXOS_OBJ_CLASS_GROUP_DEF_TRUE,
    .instance_size = sizeof(sinxos_calendar_t),
    .base_class = &sinxos_obj_class,
    .name = "calendar",
};

static const char * day_names_def[7] = CONFIG_CALENDAR_DEFAULT_DAY_NAMES;

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

sinxos_obj_t * sinxos_calendar_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_calendar_class, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void sinxos_calendar_set_day_names(sinxos_obj_t * obj, const char * day_names[])
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_calendar_t * calendar = (sinxos_calendar_t *)obj;

    uint32_t i;
    for(i = 0; i < 7; i++) {
        calendar->map[i] = day_names[i];
    }
    sinxos_obj_invalidate(obj);
}

void sinxos_calendar_set_today_date(sinxos_obj_t * obj, uint32_t year, uint32_t month, uint32_t day)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_calendar_t * calendar = (sinxos_calendar_t *)obj;

    calendar->today.year         = year;
    calendar->today.month        = month;
    calendar->today.day          = day;

    highlight_update(obj);
}

void sinxos_calendar_set_highlighted_dates(sinxos_obj_t * obj, sinxos_calendar_date_t highlighted[], size_t date_num)
{
    assert(highlighted);

    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_calendar_t * calendar = (sinxos_calendar_t *)obj;

    calendar->highlighted_dates     = highlighted;
    calendar->highlighted_dates_num = date_num;

    highlight_update(obj);
}

void sinxos_calendar_set_showed_date(sinxos_obj_t * obj, uint32_t year, uint32_t month)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_calendar_t * calendar = (sinxos_calendar_t *)obj;

    calendar->showed_date.year   = year;
    calendar->showed_date.month  = month;
    calendar->showed_date.day    = 1;

    sinxos_calendar_date_t d;
    d.year = calendar->showed_date.year;
    d.month = calendar->showed_date.month;
    d.day = calendar->showed_date.day;

    uint32_t i;

    /*Remove the disabled state but revert it for day names*/
    sinxos_buttonmatrix_clear_button_ctrl_all(calendar->btnm, SINXOS_BUTTONMATRIX_CTRL_DISABLED);
    for(i = 0; i < 7; i++) {
        sinxos_buttonmatrix_set_button_ctrl(calendar->btnm, i, SINXOS_BUTTONMATRIX_CTRL_DISABLED);
    }

    uint8_t act_mo_len = get_month_length(d.year, d.month);
    uint8_t day_first = get_day_of_week(d.year, d.month, 1);
    uint8_t c;
    for(i = day_first, c = 1; i < act_mo_len + day_first; i++, c++) {
        snprintf(calendar->nums[i], sizeof(calendar->nums[0]), "%d", c);
    }

    uint8_t prev_mo_len = get_month_length(d.year, d.month - 1);
    for(i = 0, c = prev_mo_len - day_first + 1; i < day_first; i++, c++) {
        snprintf(calendar->nums[i], sizeof(calendar->nums[0]), "%d", c);
        sinxos_buttonmatrix_set_button_ctrl(calendar->btnm, i + 7, SINXOS_BUTTONMATRIX_CTRL_DISABLED);
    }

    for(i = day_first + act_mo_len, c = 1; i < 6 * 7; i++, c++) {
        snprintf(calendar->nums[i], sizeof(calendar->nums[0]), "%d", c);
        sinxos_buttonmatrix_set_button_ctrl(calendar->btnm, i + 7, SINXOS_BUTTONMATRIX_CTRL_DISABLED);
    }

    highlight_update(obj);

    /*Reset the focused button if the days changes*/
    if(sinxos_buttonmatrix_get_selected_button(calendar->btnm) != SINXOS_BUTTONMATRIX_BUTTON_NONE) {
        sinxos_buttonmatrix_set_selected_button(calendar->btnm, day_first + 7);
    }

    sinxos_obj_invalidate(obj);

    /* The children of the calendar are probably headers.
     * Notify them to let the headers updated to the new date*/
    uint32_t child_cnt = sinxos_obj_get_child_count(obj);
    for(i = 0; i < child_cnt; i++) {
        sinxos_obj_t * child = sinxos_obj_get_child(obj, i);
        if(child == calendar->btnm) continue;
        sinxos_obj_send_event(child, GUI_EVENT_VALUE_CHANGED, obj);
    }
}

/*=====================
 * Getter functions
 *====================*/

sinxos_obj_t * sinxos_calendar_get_btnmatrix(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    const sinxos_calendar_t * calendar = (sinxos_calendar_t *)obj;
    return calendar->btnm;
}

const sinxos_calendar_date_t * sinxos_calendar_get_today_date(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    const sinxos_calendar_t * calendar = (sinxos_calendar_t *)obj;

    return &calendar->today;
}

const sinxos_calendar_date_t * sinxos_calendar_get_showed_date(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    const sinxos_calendar_t * calendar = (sinxos_calendar_t *)obj;

    return &calendar->showed_date;
}

sinxos_calendar_date_t * sinxos_calendar_get_highlighted_dates(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_calendar_t * calendar = (sinxos_calendar_t *)obj;

    return calendar->highlighted_dates;
}

size_t sinxos_calendar_get_highlighted_dates_num(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_calendar_t * calendar = (sinxos_calendar_t *)obj;

    return calendar->highlighted_dates_num;
}

bool sinxos_calendar_get_pressed_date(const sinxos_obj_t * obj, sinxos_calendar_date_t * date)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_calendar_t * calendar = (sinxos_calendar_t *)obj;

    uint32_t d = sinxos_buttonmatrix_get_selected_button(calendar->btnm);
    if(d == SINXOS_BUTTONMATRIX_BUTTON_NONE) {
        date->year = 0;
        date->month = 0;
        date->day = 0;
        return false;
    }

    const char * txt = sinxos_buttonmatrix_get_button_text(calendar->btnm, sinxos_buttonmatrix_get_selected_button(calendar->btnm));

    if(txt[1] == 0) date->day = txt[0] - '0';
    else date->day = (txt[0] - '0') * 10 + (txt[1] - '0');

    date->year = calendar->showed_date.year;
    date->month = calendar->showed_date.month;

    return true;
}

/**********************
 *  STATIC FUNCTIONS
 **********************/

static void sinxos_calendar_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_calendar_t * calendar = (sinxos_calendar_t *)obj;

    /*Initialize the allocated 'ext'*/

#if CONFIG_CONTROLS_HAS_DEFAULT_VALUE
    calendar->today.year  = 2020;
    calendar->today.month = 1;
    calendar->today.day   = 1;

    calendar->showed_date.year  = 2020;
    calendar->showed_date.month = 1;
    calendar->showed_date.day   = 1;
#endif

    calendar->highlighted_dates      = NULL;
    calendar->highlighted_dates_num  = 0;

    memset(calendar->nums, 0, sizeof(calendar->nums));
    uint8_t i;
    uint8_t j = 0;
    for(i = 0; i < 8 * 7; i++) {
        /*Every 8th string is "\n"*/
        if(i != 0 && (i + 1) % 8 == 0) {
            calendar->map[i] = "\n";
        }
        else if(i < 7) {
            calendar->map[i] = day_names_def[i];
        }
        else {
            calendar->nums[j][0] = 'x';
            calendar->map[i] = calendar->nums[j];
            j++;
        }
    }
    calendar->map[8 * 7 - 1] = "";

    calendar->btnm = sinxos_buttonmatrix_create(obj);
    sinxos_buttonmatrix_set_map(calendar->btnm, calendar->map);
    sinxos_buttonmatrix_set_button_ctrl_all(calendar->btnm, SINXOS_BUTTONMATRIX_CTRL_CLICK_TRIG | SINXOS_BUTTONMATRIX_CTRL_NO_REPEAT);
    sinxos_obj_add_event_cb(calendar->btnm, draw_task_added_event_cb, GUI_EVENT_DRAW_TASK_ADDED, NULL);
    sinxos_obj_set_width(calendar->btnm, sinxos_pct(100));
    sinxos_obj_add_flag(calendar->btnm, SINXOS_OBJ_FLAG_EVENT_BUBBLE | SINXOS_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);

    sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_COLUMN);
    sinxos_obj_set_flex_grow(calendar->btnm, 1);

#if CONFIG_CONTROLS_HAS_DEFAULT_VALUE
    sinxos_calendar_set_showed_date(obj, calendar->showed_date.year, calendar->showed_date.month);
    sinxos_calendar_set_today_date(obj, calendar->today.year, calendar->today.month, calendar->today.day);
#endif

}

static void draw_task_added_event_cb(sinxos_event_t * e)
{
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_draw_task_t * draw_task = sinxos_event_get_param(e);
    if(((sinxos_draw_dsc_base_t *)draw_task->draw_dsc)->part != SINXOS_PART_ITEMS) return;

    sinxos_draw_fill_dsc_t * fill_draw_dsc = NULL;
    sinxos_draw_border_dsc_t * border_draw_dsc = NULL;

    if(draw_task->type == SINXOS_DRAW_TASK_TYPE_FILL) {
        fill_draw_dsc = draw_task->draw_dsc;
    }
    else if(draw_task->type == SINXOS_DRAW_TASK_TYPE_BORDER) {
        border_draw_dsc = draw_task->draw_dsc;
    }
    else {
        return;
    }

    int32_t id = ((sinxos_draw_dsc_base_t *)draw_task->draw_dsc)->id1;

    /*Day name styles*/
    if(id < 7) {
        if(fill_draw_dsc) fill_draw_dsc->opa = SINXOS_OPA_TRANSP;
        if(border_draw_dsc) border_draw_dsc->opa = SINXOS_OPA_TRANSP;
    }
    else if(sinxos_buttonmatrix_has_button_ctrl(obj, id, SINXOS_BUTTONMATRIX_CTRL_DISABLED)) {
        if(fill_draw_dsc) fill_draw_dsc->opa = SINXOS_OPA_TRANSP;
        if(border_draw_dsc) border_draw_dsc->opa = SINXOS_OPA_TRANSP;
    }

    if(sinxos_buttonmatrix_has_button_ctrl(obj, id, SINXOS_CALENDAR_CTRL_HIGHLIGHT)) {
        if(border_draw_dsc) border_draw_dsc->color = sinxos_theme_get_color_primary(obj);
        if(fill_draw_dsc) fill_draw_dsc->opa = SINXOS_OPA_40;
        if(fill_draw_dsc) fill_draw_dsc->color = sinxos_theme_get_color_primary(obj);
        if(sinxos_buttonmatrix_get_selected_button(obj) == (uint32_t)id) {
            if(fill_draw_dsc) fill_draw_dsc->opa = SINXOS_OPA_70;
        }
    }

    if(sinxos_buttonmatrix_has_button_ctrl(obj, id, SINXOS_CALENDAR_CTRL_TODAY)) {
        if(border_draw_dsc) border_draw_dsc->opa = SINXOS_OPA_COVER;
        if(border_draw_dsc) border_draw_dsc->color = sinxos_theme_get_color_primary(obj);
        if(border_draw_dsc) border_draw_dsc->width += 1;
    }
}

/**
 * Get the number of days in a month
 * @param year a year
 * @param month a month. The range is basically [1..12] but [-11..0] or [13..24] is also
 *              supported to handle next/prev. year
 * @return [28..31]
 */
static uint8_t get_month_length(int32_t year, int32_t month)
{
    month--;
    if(month < 0) {
        year--;             /*Already in the previous year (won't be less then -12 to skip a whole year)*/
        month = 12 + month; /*`month` is negative, the result will be < 12*/
    }
    if(month >= 12) {
        year++;
        month -= 12;
    }

    /*month == 1 is february*/
    return (month == 1) ? (28 + is_leap_year(year)) : 31 - month % 7 % 2;
}

/**
 * Tells whether a year is leap year or not
 * @param year a year
 * @return 0: not leap year; 1: leap year
 */
static uint8_t is_leap_year(uint32_t year)
{
    return (year % 4) || ((year % 100 == 0) && (year % 400)) ? 0 : 1;
}

/**
 * Get the day of the week
 * @param year a year
 * @param month a  month [1..12]
 * @param day a day [1..32]
 * @return [0..6] which means [Sun..Sat] or [Mon..Sun] depending on CONFIG_CALENDAR_WEEK_STARTS_MONDAY
 */
static uint8_t get_day_of_week(uint32_t year, uint32_t month, uint32_t day)
{
    uint32_t a = month < 3 ? 1 : 0;
    uint32_t b = year - a;

#if CONFIG_CALENDAR_WEEK_STARTS_MONDAY
    uint32_t day_of_week = (day + (31 * (month - 2 + 12 * a) / 12) + b + (b / 4) - (b / 100) + (b / 400) - 1) % 7;
#else
    uint32_t day_of_week = (day + (31 * (month - 2 + 12 * a) / 12) + b + (b / 4) - (b / 100) + (b / 400)) % 7;
#endif

    return day_of_week  ;
}

static void highlight_update(sinxos_obj_t * obj)
{
    sinxos_calendar_t * calendar = (sinxos_calendar_t *)obj;
    uint32_t i;

    /*Clear all kind of selection*/
    sinxos_buttonmatrix_clear_button_ctrl_all(calendar->btnm, SINXOS_CALENDAR_CTRL_TODAY | SINXOS_CALENDAR_CTRL_HIGHLIGHT);

    uint8_t day_first = get_day_of_week(calendar->showed_date.year, calendar->showed_date.month, 1);
    if(calendar->highlighted_dates) {
        for(i = 0; i < calendar->highlighted_dates_num; i++) {
            if(calendar->highlighted_dates[i].year == calendar->showed_date.year &&
               calendar->highlighted_dates[i].month == calendar->showed_date.month) {
                sinxos_buttonmatrix_set_button_ctrl(calendar->btnm, calendar->highlighted_dates[i].day - 1 + day_first + 7,
                                                SINXOS_CALENDAR_CTRL_HIGHLIGHT);
            }
        }
    }

    if(calendar->showed_date.year == calendar->today.year && calendar->showed_date.month == calendar->today.month) {
        sinxos_buttonmatrix_set_button_ctrl(calendar->btnm, calendar->today.day - 1 + day_first + 7, SINXOS_CALENDAR_CTRL_TODAY);
    }
}

#endif  /*CONFIG_USE_CALENDAR*/
