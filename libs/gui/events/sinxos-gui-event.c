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


#include "sinxos/gui/events/sinxos-base-event.h"
#include "sinxos/gui/sinxos-gui-global.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/assert.h"
#include "sinxos/stddef.h"

#ifdef CONFIG_USE_SDL
#include <SDL2/SDL.h>
#include "sinxos/gui/events/sinxos-sdl-event.h"
#endif

#include "sinxos/gui/events/sinxos-base-event.h"


#define event_head SINXOS_GLOBAL_DEFAULT()->event_header
#define event_last_id SINXOS_GLOBAL_DEFAULT()->event_last_register_id



/**********************
 *   GLOBAL FUNCTIONS
 **********************/

void _sinxos_event_push(sinxos_event_t * e)
{
    /*Build a simple linked list from the objects used in the events
     *It's important to know if this object was deleted by a nested event
     *called from this `event_cb`.*/
    e->prev = event_head;
    event_head = e;
}

void _sinxos_event_pop(sinxos_event_t * e)
{
    event_head = e->prev;
}

bool sinxos_event_send(sinxos_event_list_t * list, sinxos_event_t * e, bool preprocess)
{
    if(list == NULL) return true;

    sinxos_event_t * dsc = sinxos_array_at(list, 0);
    uint32_t size = sinxos_array_size(list);

    for(uint32_t i = 0; i < size; i++) 
    {
        if(dsc[i].cb == NULL) continue;

        bool is_preprocessed = (dsc[i].filter & GUI_EVENT_PREPROCESS) != 0;
        
        if(is_preprocessed != preprocess) 
            continue;
        
        sinxos_gui_event_code_t filter = dsc[i].filter & ~GUI_EVENT_PREPROCESS;
        
        if(filter == GUI_EVENT_ALL || filter == e->code) 
        {
            if(e->code == GUI_EVENT_DELETE)
            {
            #ifdef CONFIG_USE_SDL
                sinxos_sdl_event event = {
                    .code = GUI_EVENT_TYPE_CLEAN,
                    .data1 = dsc[i].user_data
                };
                sinxos_sdl_event_send(&event);
            #else
                sinxos_base_event event = {
                    .code = GUI_EVENT_TYPE_CLEAN,
                    .data1 = dsc[i].user_data,
                };
                sinxos_base_event_send(dsc[i].pid, &event);
            #endif
            }
            else
            {
            #ifdef CONFIG_USE_SDL
                sinxos_sdl_event event = {
                    .code = GUI_EVENT_TYPE_ANY,
                    .data1 = dsc[i].user_data
                };
                sinxos_sdl_event_send(&event);
            #else
                sinxos_base_event event = {
                    .code = GUI_EVENT_TYPE_ANY,
                    .data1 = dsc[i].user_data,
                };
                sinxos_base_event_send(dsc[i].pid, &event);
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

void _sinxos_event_add(sinxos_event_list_t * list, sinxos_event_cb_t cb, sinxos_gui_event_code_t filter, void * user_data)
{
    sinxos_event_t dsc = { 0 };
    dsc.cb = cb;
    dsc.filter = filter;
    dsc.user_data = user_data;

    if(sinxos_array_size(list) == 0) {
        /*event list hasn't been initialized.*/
        sinxos_array_init(list, 1, sizeof(sinxos_event_t));
    }

    sinxos_array_push_back(list, &dsc);
}

uint32_t sinxos_event_get_count(sinxos_event_list_t * list)
{
    assert(list);
    return sinxos_array_size(list);
}

sinxos_event_t * sinxos_event_get_dsc(sinxos_event_list_t * list, uint32_t index)
{
    assert(list);
    return sinxos_array_at(list, index);
}

sinxos_event_cb_t sinxos_event_dsc_get_cb(sinxos_event_t * dsc)
{
    assert(dsc);
    return dsc->cb;
}

void * sinxos_event_dsc_get_user_data(sinxos_event_t * dsc)
{
    assert(dsc);
    return dsc->user_data;
}

bool sinxos_event_remove(sinxos_event_list_t * list, uint32_t index)
{
    assert(list);
    return sinxos_array_remove(list, index);
}

void sinxos_event_remove_all(sinxos_event_list_t * list)
{
    assert(list);
    sinxos_array_deinit(list);
}

void * sinxos_event_get_current_target(sinxos_event_t * e)
{
    return e->current_target;
}

void * sinxos_event_get_target(sinxos_event_t * e)
{
    return e->original_target;
}

sinxos_gui_event_code_t sinxos_event_get_code(sinxos_event_t * e)
{
    return e->code & ~GUI_EVENT_PREPROCESS;
}

void * sinxos_event_get_param(sinxos_event_t * e)
{
    return e->param;
}

void * sinxos_event_get_user_data(sinxos_event_t * e)
{
    return e->user_data;
}

void sinxos_event_stop_bubbling(sinxos_event_t * e)
{
    e->stop_bubbling = 1;
}

void sinxos_event_stop_processing(sinxos_event_t * e)
{
    e->stop_processing = 1;
}

uint32_t sinxos_event_register_id(void)
{
    event_last_id ++;
    return event_last_id;
}

void _sinxos_event_mark_deleted(void * target)
{
    sinxos_event_t * e = event_head;

    while(e) {
        if(e->original_target == target || e->current_target == target) e->deleted = 1;
        e = e->prev;
    }
}
