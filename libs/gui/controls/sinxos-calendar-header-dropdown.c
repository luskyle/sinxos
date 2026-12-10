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

#include "sinxos/gui/controls/sinxos-calendar-header-dropdown.h"
#include "sinxos/gui/controls/sinxos-calendar.h"
#include "sinxos/gui/controls/sinxos-dropdown.h"
#include "sinxos/gui/controls/sinxos-flex.h"

#if defined(CONFIG_USE_CALENDAR) && defined(CONFIG_USE_CALENDAR_HEADER_DROPDOWN)

static void my_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void year_event_cb(sinxos_event_t * e);
static void month_event_cb(sinxos_event_t * e);
static void value_changed_event_cb(sinxos_event_t * e);

/**********************
 *  STATIC VARIABLES
 **********************/

const sinxos_obj_class_t sinxos_calendar_header_dropdown_class = {
    .base_class = &sinxos_obj_class,
    .width_def = SINXOS_PCT(100),
    .height_def = SINXOS_SIZE_CONTENT,
    .constructor_cb = my_constructor,
    .name = "calendar-header-dropdown",
};

static const char * month_list = "01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12";
static const char * year_list = {
    "2025\n2024\n2023\n2022\n2021\n"
    "2020\n2019\n2018\n2017\n2016\n2015\n2014\n2013\n2012\n2011\n2010\n2009\n2008\n2007\n2006\n2005\n2004\n2003\n2002\n2001\n"
    "2000\n1999\n1998\n1997\n1996\n1995\n1994\n1993\n1992\n1991\n1990\n1989\n1988\n1987\n1986\n1985\n1984\n1983\n1982\n1981\n"
    "1980\n1979\n1978\n1977\n1976\n1975\n1974\n1973\n1972\n1971\n1970\n1969\n1968\n1967\n1966\n1965\n1964\n1963\n1962\n1961\n"
    "1960\n1959\n1958\n1957\n1956\n1955\n1954\n1953\n1952\n1951\n1950\n1949\n1948\n1947\n1946\n1945\n1944\n1943\n1942\n1941\n"
    "1940\n1939\n1938\n1937\n1936\n1935\n1934\n1933\n1932\n1931\n1930\n1929\n1928\n1927\n1926\n1925\n1924\n1923\n1922\n1921\n"
    "1920\n1919\n1918\n1917\n1916\n1915\n1914\n1913\n1912\n1911\n1910\n1909\n1908\n1907\n1906\n1905\n1904\n1903\n1902\n1901"
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

sinxos_obj_t * sinxos_calendar_header_dropdown_create(sinxos_obj_t * parent)
{
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_calendar_header_dropdown_class, parent);
    sinxos_obj_class_init_obj(obj);

    return obj;
}

void sinxos_calendar_header_dropdown_set_year_list(sinxos_obj_t * parent, const char * years_list)
{
    /* Search for the header dropdown */
    sinxos_obj_t * header = sinxos_obj_get_child_by_type(parent, 0, &sinxos_calendar_header_dropdown_class);
    if(NULL == header) {
        /* Header not found */
        return;
    }

    /* Search for the year dropdown
     * Index is 0 because in the header dropdown constructor the year dropdpwn (year_dd)
     * is the first created child of the header */
    const int32_t year_dropdown_index = 0;
    sinxos_obj_t * year_dropdown = sinxos_obj_get_child_by_type(header, year_dropdown_index, &sinxos_dropdown_class);
    if(NULL == year_dropdown) {
        /* year dropdpwn not found */
        return;
    }

    sinxos_dropdown_clear_options(year_dropdown);
    sinxos_dropdown_set_options(year_dropdown, years_list);

    sinxos_obj_invalidate(parent);
}

/**********************
 *  STATIC FUNCTIONS
 **********************/

static void my_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_obj_t * calendar = sinxos_obj_get_parent(obj);
    sinxos_obj_move_to_index(obj, 0);
    sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_ROW);

    sinxos_obj_t * year_dd = sinxos_dropdown_create(obj);
    sinxos_dropdown_set_options(year_dd, year_list);
    sinxos_obj_add_event_cb(year_dd, year_event_cb, GUI_EVENT_VALUE_CHANGED, calendar);
    sinxos_obj_set_flex_grow(year_dd, 1);

    sinxos_obj_t * month_dd = sinxos_dropdown_create(obj);
    sinxos_dropdown_set_options(month_dd, month_list);
    sinxos_obj_add_event_cb(month_dd, month_event_cb, GUI_EVENT_VALUE_CHANGED, calendar);
    sinxos_obj_set_flex_grow(month_dd, 1);

    sinxos_obj_add_event_cb(obj, value_changed_event_cb, GUI_EVENT_VALUE_CHANGED, NULL);
    /*Refresh the drop downs*/
    sinxos_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
}

static void month_event_cb(sinxos_event_t * e)
{
    sinxos_obj_t * dropdown = sinxos_event_get_current_target(e);
    sinxos_obj_t * calendar = sinxos_event_get_user_data(e);

    uint32_t sel = sinxos_dropdown_get_selected(dropdown);

    const sinxos_calendar_date_t * d;
    d = sinxos_calendar_get_showed_date(calendar);
    sinxos_calendar_date_t newd = *d;
    newd.month = sel + 1;

    sinxos_calendar_set_showed_date(calendar, newd.year, newd.month);
}

static void year_event_cb(sinxos_event_t * e)
{
    sinxos_obj_t * dropdown = sinxos_event_get_current_target(e);
    sinxos_obj_t * calendar = sinxos_event_get_user_data(e);

    uint32_t sel = sinxos_dropdown_get_selected(dropdown);

    const sinxos_calendar_date_t * d;
    d = sinxos_calendar_get_showed_date(calendar);

    /* Get the first year on the options list
     * NOTE: Assumes the first 4 digits in the option list are numbers */
    const char * year_p = sinxos_dropdown_get_options(dropdown);
    const uint32_t year = (year_p[0] - '0') * 1000 + (year_p[1] - '0') * 100 + (year_p[2] - '0') * 10 +
                          (year_p[3] - '0');

    sinxos_calendar_date_t newd = *d;
    newd.year = year - sel;

    sinxos_calendar_set_showed_date(calendar, newd.year, newd.month);
}

static void value_changed_event_cb(sinxos_event_t * e)
{
    sinxos_obj_t * header = sinxos_event_get_current_target(e);
    sinxos_obj_t * calendar = sinxos_obj_get_parent(header);
    const sinxos_calendar_date_t * cur_date = sinxos_calendar_get_showed_date(calendar);

    sinxos_obj_t * year_dd = sinxos_obj_get_child(header, 0);

    /* Get the first year on the options list
     * NOTE: Assumes the first 4 digits in the option list are numbers */
    const char * year_p = sinxos_dropdown_get_options(year_dd);
    const uint32_t year = (year_p[0] - '0') * 1000 + (year_p[1] - '0') * 100 + (year_p[2] - '0') * 10 +
                          (year_p[3] - '0');

    sinxos_dropdown_set_selected(year_dd, year - cur_date->year);

    sinxos_obj_t * month_dd = sinxos_obj_get_child(header, 1);
    sinxos_dropdown_set_selected(month_dd, cur_date->month - 1);
}

#endif /*CONFIG_USE_CALENDAR_HEADER_ARROW*/
