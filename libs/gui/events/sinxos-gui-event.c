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


#include "sinxos/gui/events/ltd-base-event.h"
#include "sinxos/gui/ltd-gui-global.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/assert.h"
#include "sinxos/stddef.h"

#ifdef CONFIG_USE_SDL
#include <SDL2/SDL.h>
#include "sinxos/gui/events/ltd-sdl-event.h"
#endif

#include "sinxos/gui/events/ltd-base-event.h"


#define event_head LTD_GLOBAL_DEFAULT()->event_header
#define event_last_id LTD_GLOBAL_DEFAULT()->event_last_register_id



/**********************
 *   GLOBAL FUNCTIONS
 **********************/

void _ltd_event_push(ltd_event_t * e)
{
    /*Build a simple linked list from the objects used in the events
     *It's important to know if this object was deleted by a nested event
     *called from this `event_cb`.*/
    e->prev = event_head;
    event_head = e;
}

void _ltd_event_pop(ltd_event_t * e)
{
    event_head = e->prev;
}

bool ltd_event_send(ltd_event_list_t * list, ltd_event_t * e, bool preprocess)
{
    if(list == NULL) return true;

    ltd_event_t * dsc = ltd_array_at(list, 0);
    uint32_t size = ltd_array_size(list);

    for(uint32_t i = 0; i < size; i++) 
    {
        if(dsc[i].cb == NULL) continue;

        bool is_preprocessed = (dsc[i].filter & GUI_EVENT_PREPROCESS) != 0;
        
        if(is_preprocessed != preprocess) 
            continue;
        
        ltd_gui_event_code_t filter = dsc[i].filter & ~GUI_EVENT_PREPROCESS;
        
        if(filter == GUI_EVENT_ALL || filter == e->code) 
        {
            if(e->code == GUI_EVENT_DELETE)
            {
            #ifdef CONFIG_USE_SDL
                ltd_sdl_event event = {
                    .code = GUI_EVENT_TYPE_CLEAN,
                    .data1 = dsc[i].user_data
                };
                ltd_sdl_event_send(&event);
            #else
                ltd_base_event event = {
                    .code = GUI_EVENT_TYPE_CLEAN,
                    .data1 = dsc[i].user_data,
                };
                ltd_base_event_send(dsc[i].pid, &event);
            #endif
            }
            else
            {
            #ifdef CONFIG_USE_SDL
                ltd_sdl_event event = {
                    .code = GUI_EVENT_TYPE_ANY,
                    .data1 = dsc[i].user_data
                };
                ltd_sdl_event_send(&event);
            #else
                ltd_base_event event = {
                    .code = GUI_EVENT_TYPE_ANY,
                    .data1 = dsc[i].user_data,
                };
                ltd_base_event_send(dsc[i].pid, &event);
            #endif
            }

            e->user_data = dsc[i].user_data;
            dsc[i].cb(e);

            if(e->stop_processing) return true;

            /*Stop if the object is deleted*/
            if(e->deleted) return false;
        }
    }
    return true;
}

void _ltd_event_add(ltd_event_list_t * list, ltd_event_cb_t cb, ltd_gui_event_code_t filter, void * user_data)
{
    ltd_event_t dsc = { 0 };
    dsc.cb = cb;
    dsc.filter = filter;
    dsc.user_data = user_data;

    if(ltd_array_size(list) == 0) {
        /*event list hasn't been initialized.*/
        ltd_array_init(list, 1, sizeof(ltd_event_t));
    }

    ltd_array_push_back(list, &dsc);
}

uint32_t ltd_event_get_count(ltd_event_list_t * list)
{
    assert(list);
    return ltd_array_size(list);
}

ltd_event_t * ltd_event_get_dsc(ltd_event_list_t * list, uint32_t index)
{
    assert(list);
    return ltd_array_at(list, index);
}

ltd_event_cb_t ltd_event_dsc_get_cb(ltd_event_t * dsc)
{
    assert(dsc);
    return dsc->cb;
}

void * ltd_event_dsc_get_user_data(ltd_event_t * dsc)
{
    assert(dsc);
    return dsc->user_data;
}

bool ltd_event_remove(ltd_event_list_t * list, uint32_t index)
{
    assert(list);
    return ltd_array_remove(list, index);
}

void ltd_event_remove_all(ltd_event_list_t * list)
{
    assert(list);
    ltd_array_deinit(list);
}

void * ltd_event_get_current_target(ltd_event_t * e)
{
    return e->current_target;
}

void * ltd_event_get_target(ltd_event_t * e)
{
    return e->original_target;
}

ltd_gui_event_code_t ltd_event_get_code(ltd_event_t * e)
{
    return e->code & ~GUI_EVENT_PREPROCESS;
}

void * ltd_event_get_param(ltd_event_t * e)
{
    return e->param;
}

void * ltd_event_get_user_data(ltd_event_t * e)
{
    return e->user_data;
}

void ltd_event_stop_bubbling(ltd_event_t * e)
{
    e->stop_bubbling = 1;
}

void ltd_event_stop_processing(ltd_event_t * e)
{
    e->stop_processing = 1;
}

uint32_t ltd_event_register_id(void)
{
    event_last_id ++;
    return event_last_id;
}

void _ltd_event_mark_deleted(void * target)
{
    ltd_event_t * e = event_head;

    while(e) {
        if(e->original_target == target || e->current_target == target) e->deleted = 1;
        e = e->prev;
    }
}
