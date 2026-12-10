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

#include "sinxos/gui/core/misc/ltd-async.h"
#include "kernel/core/ltd-timer.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"


typedef struct _ltd_async_info_t {
    ltd_async_cb_t cb;
    void * user_data;
} ltd_async_info_t;


static void ltd_async_timer_cb(ltd_timer_t * timer);

bool ltd_async_call(ltd_async_cb_t async_xcb, void * user_data)
{
    /*Allocate an info structure*/
    ltd_async_info_t * info = malloc(sizeof(ltd_async_info_t));

    if(info == NULL)
        return false;

    /*Create a new timer*/
    ltd_timer_t * timer = ltd_timer_create(ltd_async_timer_cb, 0, info);

    if(timer == NULL) {
        free(info);
        return false;
    }

    info->cb = async_xcb;
    info->user_data = user_data;

    ltd_timer_set_repeat_count(timer, 1);
    return true;
}

bool ltd_async_call_cancel(ltd_async_cb_t async_xcb, void * user_data)
{
    ltd_timer_t * timer = ltd_timer_get_next(NULL);
    bool res = false;

    while(timer != NULL) {
        /*Find the next timer node*/
        ltd_timer_t * timer_next = ltd_timer_get_next(timer);

        /*Find async timer callback*/
        if(timer->timer_cb == ltd_async_timer_cb) {
            ltd_async_info_t * info = (ltd_async_info_t *)timer->user_data;

            /*Match user function callback and user data*/
            if(info->cb == async_xcb && info->user_data == user_data) {
                ltd_timer_delete(timer);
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

static void ltd_async_timer_cb(ltd_timer_t * timer)
{
    /*Save the info because an ltd_async_call_cancel might delete it in the callback*/
    ltd_async_info_t * info = (ltd_async_info_t *)timer->user_data;
    ltd_async_info_t info_save = *info;
    ltd_timer_delete(timer);
    free(info);

    info_save.cb(info_save.user_data);
}
