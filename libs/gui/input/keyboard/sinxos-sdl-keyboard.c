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

#include "sinxos/gui/input/keyboard/sinxos-sdl-keyboard.h"

#ifdef CONFIG_USE_SDL

#include "sinxos/gui/core/sinxos-group.h"
#include "sinxos/string.h"
#include "sinxos/gui/input/sinxos-indev.h"
// #include <SDL2/SDL.h>


typedef struct {
    char buf[KEYBOARD_BUFFER_SIZE];
    bool dummy_read;
} lv_sdl_keyboard_t;


static void sdl_keyboard_read(sinxos_indev_t * indev, sinxos_indev_data_t * data);
static uint32_t keycode_to_ctrl_key(SDL_Keycode sdl_key);
static void release_indev_cb(sinxos_event_t * e);


sinxos_indev_t * sinxos_sdl_keyboard_create(void)
{
    lv_sdl_keyboard_t * dsc = calloc(1, sizeof(lv_sdl_keyboard_t));
    assert(dsc);
    if(dsc == NULL) return NULL;

    sinxos_indev_t * indev = sinxos_indev_create();
    assert(indev);
    if(indev == NULL) {
        free(dsc);
        return NULL;
    }

    sinxos_indev_set_type(indev, SINXOS_INDEV_TYPE_KEYPAD);
    sinxos_indev_set_read_cb(indev, sdl_keyboard_read);
    sinxos_indev_set_driver_data(indev, dsc);
    sinxos_indev_set_mode(indev, SINXOS_INDEV_MODE_EVENT);
    sinxos_indev_add_event_cb(indev, release_indev_cb, GUI_EVENT_DELETE, indev);

    return indev;
}


static void sdl_keyboard_read(sinxos_indev_t * indev, sinxos_indev_data_t * data)
{
    lv_sdl_keyboard_t * dev = sinxos_indev_get_driver_data(indev);

    const size_t len = strlen(dev->buf);

    /*Send a release manually*/
    if(dev->dummy_read) {
        dev->dummy_read = false;
        data->state = SINXOS_INDEV_STATE_RELEASED;
        data->continue_reading = len > 0;
    }
    /*Send the pressed character*/
    else if(len > 0) {
        dev->dummy_read = true;
        data->state = SINXOS_INDEV_STATE_PRESSED;
        data->key = dev->buf[0];
        memmove(dev->buf, dev->buf + 1, len);
        data->continue_reading = true;
    }
}

static void release_indev_cb(sinxos_event_t * e)
{
    sinxos_indev_t * indev = (sinxos_indev_t *) sinxos_event_get_user_data(e);
    lv_sdl_keyboard_t * dev = sinxos_indev_get_driver_data(indev);
    if(dev) {
        sinxos_indev_set_driver_data(indev, NULL);
        sinxos_indev_set_read_cb(indev, NULL);
        free(dev);
        SINXOS_LOG_INFO("done");
    }
}

void _sinxos_sdl_keyboard_handler(SDL_Event * event)
{
    uint32_t win_id = UINT32_MAX;
    switch(event->type) {
        case SDL_KEYDOWN:
            win_id = event->key.windowID;
            break;
        case SDL_TEXTINPUT:
            win_id = event->text.windowID;
            break;
        default:
            return;
    }

    sinxos_display_t * disp = sinxos_sdl_get_display_from_winid(win_id);

    /*Find a suitable indev*/
    sinxos_indev_t * indev = sinxos_indev_get_next(NULL);
    while(indev) {
        if(sinxos_indev_get_display(indev) == disp && sinxos_indev_get_type(indev) == SINXOS_INDEV_TYPE_KEYPAD) {
            break;
        }
        indev = sinxos_indev_get_next(indev);
    }

    if(indev == NULL) return;
    lv_sdl_keyboard_t * dsc = sinxos_indev_get_driver_data(indev);

    /* We only care about SDL_KEYDOWN and SDL_TEXTINPUT events */
    switch(event->type) {
        case SDL_KEYDOWN: {                     /*Button press*/
                const uint32_t ctrl_key = keycode_to_ctrl_key(event->key.keysym.sym);
                if(ctrl_key == '\0')
                    return;
                const size_t len = strlen(dsc->buf);
                if(len < KEYBOARD_BUFFER_SIZE - 1) {
                    dsc->buf[len] = ctrl_key;
                    dsc->buf[len + 1] = '\0';
                }
                break;
            }
        case SDL_TEXTINPUT: {                   /*Text input*/
                const size_t len = strlen(dsc->buf) + strlen(event->text.text);
                if(len < KEYBOARD_BUFFER_SIZE - 1)
                    strcat(dsc->buf, event->text.text);
            }
            break;
        default:
            break;

    }
    sinxos_indev_read(indev);
}

/**
 * Convert a SDL key code to it's LV_KEY_* counterpart or return '\0' if it's not a control character.
 * @param sdl_key the key code
 * @return LV_KEY_* control character or '\0'
 */
static uint32_t keycode_to_ctrl_key(SDL_Keycode sdl_key)
{
    /*Remap some key to LV_KEY_... to manage groups*/
    switch(sdl_key) {
        case SDLK_RIGHT:
        case SDLK_KP_PLUS:
            return SINXOS_KEY_RIGHT;

        case SDLK_LEFT:
        case SDLK_KP_MINUS:
            return SINXOS_KEY_LEFT;

        case SDLK_UP:
            return SINXOS_KEY_UP;

        case SDLK_DOWN:
            return SINXOS_KEY_DOWN;

        case SDLK_ESCAPE:
            return SINXOS_KEY_ESC;

        case SDLK_BACKSPACE:
            return SINXOS_KEY_BACKSPACE;

        case SDLK_DELETE:
            return SINXOS_KEY_DEL;

        case SDLK_KP_ENTER:
        case '\r':
            return SINXOS_KEY_ENTER;

        case SDLK_TAB:
        case SDLK_PAGEDOWN:
            return SINXOS_KEY_NEXT;

        case SDLK_PAGEUP:
            return SINXOS_KEY_PREV;

        default:
            return '\0';
    }
}

#endif /*CONFIG_USE_SDL*/
