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

#include "sinxos/gui/core/misc/sinxos-async.h"
#include "kernel/core/sinxos-timer.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"


typedef struct _sinxos_async_info_t {
    sinxos_async_cb_t cb;
    void * user_data;
} sinxos_async_info_t;


static void sinxos_async_timer_cb(sinxos_timer_t * timer);

bool sinxos_async_call(sinxos_async_cb_t async_xcb, void * user_data)
{
    /*Allocate an info structure*/
    sinxos_async_info_t * info = malloc(sizeof(sinxos_async_info_t));

    if(info == NULL)
        return false;

    /*Create a new timer*/
    sinxos_timer_t * timer = sinxos_timer_create(sinxos_async_timer_cb, 0, info);

    if(timer == NULL) {
        free(info);
        return false;
    }

    info->cb = async_xcb;
    info->user_data = user_data;

    sinxos_timer_set_repeat_count(timer, 1);
    return true;
}

bool sinxos_async_call_cancel(sinxos_async_cb_t async_xcb, void * user_data)
{
    sinxos_timer_t * timer = sinxos_timer_get_next(NULL);
    bool res = false;

    while(timer != NULL) {
        /*Find the next timer node*/
        sinxos_timer_t * timer_next = sinxos_timer_get_next(timer);

        /*Find async timer callback*/
        if(timer->timer_cb == sinxos_async_timer_cb) {
            sinxos_async_info_t * info = (sinxos_async_info_t *)timer->user_data;

            /*Match user function callback and user data*/
            if(info->cb == async_xcb && info->user_data == user_data) {
                sinxos_timer_delete(timer);
                free(info);
                res = true;
            }
        }

        timer = timer_next;
    }

    return res;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_async_timer_cb(sinxos_timer_t * timer)
{
    /*Save the info because an sinxos_async_call_cancel might delete it in the callback*/
    sinxos_async_info_t * info = (sinxos_async_info_t *)timer->user_data;
    sinxos_async_info_t info_save = *info;
    sinxos_timer_delete(timer);
    free(info);

    info_save.cb(info_save.user_data);
}
