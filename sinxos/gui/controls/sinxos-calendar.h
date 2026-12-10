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
#include "sinxos/gui/controls/sinxos-buttonmatrix.h"

/**
 * Represents a date on the calendar object (platform-agnostic).
 */
typedef struct {
    uint16_t year;
    int8_t month;  /** 1..12*/
    int8_t day;    /** 1..31*/
} sinxos_calendar_date_t;

/*Data of calendar*/
typedef struct {
    sinxos_obj_t obj;
    /*New data for this type*/
    sinxos_obj_t * btnm;
    sinxos_calendar_date_t today;           /**< Date of today*/
    sinxos_calendar_date_t showed_date;     /**< Currently visible month (day is ignored)*/
    sinxos_calendar_date_t * highlighted_dates; /**< Apply different style on these days (pointer to user-defined array)*/
    size_t highlighted_dates_num;          /**< Number of elements in `highlighted_days`*/
    const char * map[8 * 7];
    char nums [7 * 6][4];
} sinxos_calendar_t;

extern const sinxos_obj_class_t sinxos_calendar_class;


/**
 * Create a calendar widget
 * @param parent    pointer to an object, it will be the parent of the new calendar
 * @return          pointer the created calendar
 */
sinxos_obj_t * sinxos_calendar_create(sinxos_obj_t * parent);

/**
 * Set the today's date
 * @param obj  pointer to a calendar object
 * @param year      today's year
 * @param month     today's month [1..12]
 * @param day       today's day [1..31]
 */
void sinxos_calendar_set_today_date(sinxos_obj_t * obj, uint32_t year, uint32_t month, uint32_t day);

/**
 * Set the currently showed
 * @param obj           pointer to a calendar object
 * @param year          today's year
 * @param month         today's month [1..12]
 */
void sinxos_calendar_set_showed_date(sinxos_obj_t * obj, uint32_t year, uint32_t month);

/**
 * Set the highlighted dates
 * @param obj           pointer to a calendar object
 * @param highlighted   pointer to an `sinxos_calendar_date_t` array containing the dates.
 *                      Only the pointer will be saved so this variable can't be local which will be destroyed later.
 * @param date_num number of dates in the array
 */
void sinxos_calendar_set_highlighted_dates(sinxos_obj_t * obj, sinxos_calendar_date_t highlighted[], size_t date_num);

/**
 * Set the name of the days
 * @param obj           pointer to a calendar object
 * @param day_names     pointer to an array with the names.
 *                      E.g. `const char * days[7] = {"Sun", "Mon", ...}`
 *                      Only the pointer will be saved so this variable can't be local which will be destroyed later.
 */
void sinxos_calendar_set_day_names(sinxos_obj_t * obj, const char ** day_names);

/*=====================
 * Getter functions
 *====================*/

/**
 * Get the button matrix object of the calendar.
 * It shows the dates and day names.
 * @param obj       pointer to a calendar object
 * @return          pointer to a the button matrix
 */
sinxos_obj_t * sinxos_calendar_get_btnmatrix(const sinxos_obj_t * obj);

/**
 * Get the today's date
 * @param calendar  pointer to a calendar object
 * @return          return pointer to an `sinxos_calendar_date_t` variable containing the date of today.
 */
const sinxos_calendar_date_t * sinxos_calendar_get_today_date(const sinxos_obj_t * calendar);

/**
 * Get the currently showed
 * @param calendar  pointer to a calendar object
 * @return          pointer to an `sinxos_calendar_date_t` variable containing the date is being shown.
 */
const sinxos_calendar_date_t * sinxos_calendar_get_showed_date(const sinxos_obj_t * calendar);

/**
 * Get the highlighted dates
 * @param calendar  pointer to a calendar object
 * @return          pointer to an `sinxos_calendar_date_t` array containing the dates.
 */
sinxos_calendar_date_t * sinxos_calendar_get_highlighted_dates(const sinxos_obj_t * calendar);

/**
 * Get the number of the highlighted dates
 * @param calendar  pointer to a calendar object
 * @return          number of highlighted days
 */
size_t sinxos_calendar_get_highlighted_dates_num(const sinxos_obj_t * calendar);

/**
 * Get the currently pressed day
 * @param calendar  pointer to a calendar object
 * @param date      store the pressed date here
 * @return          true: there is a valid pressed date
 *                  false: there is no pressed data
 */
bool sinxos_calendar_get_pressed_date(const sinxos_obj_t * calendar, sinxos_calendar_date_t * date);


#include "sinxos-calendar-header-arrow.h"
#include "sinxos-calendar-header-dropdown.h"


#ifdef __cplusplus
} /*extern "C"*/
#endif
