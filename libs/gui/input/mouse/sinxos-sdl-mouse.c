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

#include "sinxos/gui/input/mouse/ltd-sdl-mouse.h"

#ifdef CONFIG_USE_SDL

#include "sinxos/gui/core/ltd-group.h"
#include "sinxos/string.h"
#include "sinxos/gui/input/ltd-indev.h"
#include <SDL2/SDL.h>

#ifndef KEYBOARD_BUFFER_SIZE
    #define KEYBOARD_BUFFER_SIZE 32
#endif


static void sdl_mouse_read(ltd_indev_t * indev, ltd_indev_data_t * data);
static void release_indev_cb(ltd_event_t * e);

static void sdl_mousewheel_read(ltd_indev_t * indev, ltd_indev_data_t * data);
static void release_indev_cb(ltd_event_t * e);


typedef struct {
    int16_t last_x;
    int16_t last_y;
    bool left_button_down;
} lv_sdl_mouse_t;

typedef struct {
    int16_t diff;
    ltd_indev_state_t state;
} lv_sdl_mousewheel_t;

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

ltd_indev_t * ltd_sdl_mouse_create(void)
{
    lv_sdl_mouse_t * dsc = calloc(1, sizeof(lv_sdl_mouse_t));
    assert(dsc);
    if(dsc == NULL) return NULL;

    ltd_indev_t * indev = ltd_indev_create();
    assert(indev);
    if(indev == NULL) {
        free(dsc);
        return NULL;
    }

    ltd_indev_set_type(indev, LTD_INDEV_TYPE_POINTER);
    ltd_indev_set_read_cb(indev, sdl_mouse_read);
    ltd_indev_set_driver_data(indev, dsc);

    ltd_indev_set_mode(indev, LTD_INDEV_MODE_EVENT);
    ltd_indev_add_event_cb(indev, release_indev_cb, GUI_EVENT_DELETE, indev);

    return indev;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sdl_mouse_read(ltd_indev_t * indev, ltd_indev_data_t * data)
{
    lv_sdl_mouse_t * dsc = ltd_indev_get_driver_data(indev);

    /*Store the collected data*/
    data->point.x = dsc->last_x;
    data->point.y = dsc->last_y;
    data->state = dsc->left_button_down ? LTD_INDEV_STATE_PRESSED : LTD_INDEV_STATE_RELEASED;
}

static void release_indev_cb(ltd_event_t * e)
{
    ltd_indev_t * indev = (ltd_indev_t *) ltd_event_get_user_data(e);
    lv_sdl_mouse_t * dsc = ltd_indev_get_driver_data(indev);
    if(dsc) {
        ltd_indev_set_driver_data(indev, NULL);
        ltd_indev_set_read_cb(indev, NULL);
        free(dsc);
        LTD_LOG_INFO("done");
    }
}

void _ltd_sdl_mouse_handler(SDL_Event * event)
{
    uint32_t win_id = UINT32_MAX;
    switch(event->type) {
        case SDL_MOUSEBUTTONUP:
        case SDL_MOUSEBUTTONDOWN:
            win_id = event->button.windowID;
            break;
        case SDL_MOUSEMOTION:
            win_id = event->motion.windowID;
            break;

        case SDL_FINGERUP:
        case SDL_FINGERDOWN:
        case SDL_FINGERMOTION:
#if SDL_VERSION_ATLEAST(2,0,12)
            win_id = event->tfinger.windowID;
#endif
            break;
        case SDL_WINDOWEVENT:
            win_id = event->window.windowID;
            break;
        default:
            return;
    }

    ltd_display_t * disp = ltd_sdl_get_display_from_winid(win_id);

    /*Find a suitable indev*/
    ltd_indev_t * indev = ltd_indev_get_next(NULL);
    while(indev) {
        if(ltd_indev_get_display(indev) == disp && ltd_indev_get_type(indev) == LTD_INDEV_TYPE_POINTER) {
            break;
        }
        indev = ltd_indev_get_next(indev);
    }

    if(indev == NULL) return;
    lv_sdl_mouse_t * indev_dev = ltd_indev_get_driver_data(indev);
    if(indev_dev == NULL) return;

    int32_t hor_res = ltd_display_get_horizontal_resolution(disp);
    int32_t ver_res = ltd_display_get_vertical_resolution(disp);
    uint8_t zoom = ltd_sdl_screen_get_zoom(disp);

    switch(event->type) {
        case SDL_WINDOWEVENT:
            if(event->window.event == SDL_WINDOWEVENT_LEAVE) {
                indev_dev->left_button_down = false;
            }
            break;
        case SDL_MOUSEBUTTONUP:
            if(event->button.button == SDL_BUTTON_LEFT)
                indev_dev->left_button_down = false;
            break;
        case SDL_WINDOWEVENT_LEAVE:
            indev_dev->left_button_down = false;
            break;
        case SDL_MOUSEBUTTONDOWN:
            if(event->button.button == SDL_BUTTON_LEFT) {
                indev_dev->left_button_down = true;
                indev_dev->last_x = event->motion.x / zoom;
                indev_dev->last_y = event->motion.y / zoom;
            }
            break;
        case SDL_MOUSEMOTION:
            indev_dev->last_x = event->motion.x / zoom;
            indev_dev->last_y = event->motion.y / zoom;
            break;

        case SDL_FINGERUP:
            indev_dev->left_button_down = false;
            indev_dev->last_x = (int16_t)((float)hor_res * event->tfinger.x / zoom);
            indev_dev->last_y = (int16_t)((float)ver_res * event->tfinger.y / zoom);
            break;
        case SDL_FINGERDOWN:
            indev_dev->left_button_down = true;
            indev_dev->last_x = (int16_t)((float)hor_res * event->tfinger.x / zoom);
            indev_dev->last_y = (int16_t)((float)ver_res * event->tfinger.y / zoom);
            break;
        case SDL_FINGERMOTION:
            indev_dev->last_x = (int16_t)((float)hor_res * event->tfinger.x / zoom);
            indev_dev->last_y = (int16_t)((float)ver_res * event->tfinger.y / zoom);
            break;
    }
    ltd_indev_read(indev);
}


/**
 * MOUSE WHEEL
 */

ltd_indev_t * ltd_sdl_mousewheel_create(void)
{
    lv_sdl_mousewheel_t * dsc = calloc(1, sizeof(lv_sdl_mousewheel_t));
    assert(dsc);
    if(dsc == NULL) return NULL;

    ltd_indev_t * indev = ltd_indev_create();
    if(indev == NULL) {
        free(dsc);
        return NULL;
    }

    ltd_indev_set_type(indev, LTD_INDEV_TYPE_ENCODER);
    ltd_indev_set_read_cb(indev, sdl_mousewheel_read);
    ltd_indev_set_driver_data(indev, dsc);

    ltd_indev_set_mode(indev, LTD_INDEV_MODE_EVENT);
    ltd_indev_add_event_cb(indev, release_indev_cb, GUI_EVENT_DELETE, indev);

    return indev;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sdl_mousewheel_read(ltd_indev_t * indev, ltd_indev_data_t * data)
{
    lv_sdl_mousewheel_t * dsc = ltd_indev_get_driver_data(indev);

    data->state = dsc->state;
    data->enc_diff = dsc->diff;
    dsc->diff = 0;
}

static void release_indev_cb(ltd_event_t * e)
{
    ltd_indev_t * indev = (ltd_indev_t *) ltd_event_get_user_data(e);
    lv_sdl_mousewheel_t * dsc = ltd_indev_get_driver_data(indev);
    if(dsc) {
        ltd_indev_set_driver_data(indev, NULL);
        ltd_indev_set_read_cb(indev, NULL);
        free(dsc);
        LTD_LOG_INFO("done");
    }
}

void ltd_sdl_mousewheel_handler(SDL_Event * event)
{
    uint32_t win_id = UINT32_MAX;
    switch(event->type) {
        case SDL_MOUSEWHEEL:
            win_id = event->wheel.windowID;
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            win_id = event->button.windowID;
            break;
        default:
            return;
    }

    ltd_display_t * disp = ltd_sdl_get_display_from_winid(win_id);

    /*Find a suitable indev*/
    ltd_indev_t * indev = ltd_indev_get_next(NULL);
    while(indev) {
        if(ltd_indev_get_display(indev) == disp && ltd_indev_get_type(indev) == LTD_INDEV_TYPE_ENCODER) {
            break;
        }
        indev = ltd_indev_get_next(indev);
    }

    if(indev == NULL) return;
    lv_sdl_mousewheel_t * dsc = ltd_indev_get_driver_data(indev);

    switch(event->type) {
        case SDL_MOUSEWHEEL:
#ifdef __EMSCRIPTEN__
            /*Escripten scales it wrong*/
            if(event->wheel.y < 0) dsc->diff++;
            if(event->wheel.y > 0) dsc->diff--;
#else
            dsc->diff = -event->wheel.y;
#endif
            break;
        case SDL_MOUSEBUTTONDOWN:
            if(event->button.button == SDL_BUTTON_MIDDLE) {
                dsc->state = LTD_INDEV_STATE_PRESSED;
            }
            break;
        case SDL_MOUSEBUTTONUP:
            if(event->button.button == SDL_BUTTON_MIDDLE) {
                dsc->state = LTD_INDEV_STATE_RELEASED;
            }
            break;
        default:
            break;
    }
    ltd_indev_read(indev);
}

#endif