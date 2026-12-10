/*************************************************************************************
* 
* LGPL Licence
* 
* Copyright (C) 2024-2029 luzhanhui, BOE. All right reserved.
*
* sinxos-ext-gui is free software: you can redistribute it and/or modify
* it under the terms of the GNU Lesser General Public License as published by 
* the Free Software Foundation, either version 3 of the License, or 
* (at your option) any later version.
*
* This program is distributed in the hope that it will be useful, but
* WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY 
* or FITNESS FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License for 
* more details.
*
* You should have received a copy of the GNU Lesser General Public License along 
* with sinxos-ext-gui. If not, see <https://www.gnu.org/licenses/>.
*
*************************************************************************************/

#include "sinxos/gui/controls/sinxos-window.h"

#ifdef CONFIG_USE_SDL
#include "sinxos/gui/input/screen/sinxos-sdl-screen.h"
#include "sinxos/gui/input/keyboard/sinxos-sdl-keyboard.h"
#include "sinxos/gui/input/mouse/sinxos-sdl-mouse.h"
#include "sinxos/unistd.h"
#include "sinxos/assert.h"

static sinxos_indev_t* mouse;
static sinxos_indev_t* keyboard;
static sinxos_indev_t* mousewheel;
static sinxos_display_t* display;

static char* g_title = "SINXOS WINDOW";
static int g_width = 800;
static int g_height = 600;

sinxos_obj_t* sinxos_empty_window_create(int width, int height)
{
    g_width = width;
    g_height = height;

    display = sinxos_sdl_screen_create(g_width, g_height);

    sinxos_empty_window_set_title(display, g_title);

    mouse = sinxos_sdl_mouse_create();
    mousewheel = sinxos_sdl_mousewheel_create();
    keyboard = sinxos_sdl_keyboard_create();

    return sinxos_screen_active();
}

sinxos_display_t* sinxos_empty_window_get_diaplay()
{
    return display;
}

// void sinxos_empty_window_set_window_size(sinxos_display_t* disp, int width, int height)
// {
//     sinxos_return_null_if_not(disp != NULL);

//     lv_sdl_window_set_size(disp, width, height);
// }

void sinxos_empty_window_set_title(sinxos_display_t* disp, char* title)
{
    sinxos_sdl_screen_set_title(disp, title);
}

static void sinxos_timer_handler_run_in_period_private(uint32_t ms)
{
    static bool handler_locked = false;
    if(handler_locked)
    {
        return;
    }

    handler_locked = true;

    static uint32_t last_tick_handle = 0;
    uint32_t curr_tick = sinxos_tick_get();

    if ((curr_tick - last_tick_handle) >= (ms))
    {
        last_tick_handle = curr_tick;
        sinxos_timer_handler();
    }

    handler_locked = false;
}

static void sinxos_timer_inc_run_in_period(uint32_t ms)
{
    static bool inc_locked = false;
    if(inc_locked)
    {
        return;
    }

    inc_locked = true;

    static uint32_t last_tick_inc = 0;
    uint32_t curr_tick = sinxos_tick_get();

    if ((curr_tick - last_tick_inc) >= (ms))
    {
        last_tick_inc = curr_tick;
        sinxos_tick_inc(ms);
    }

    inc_locked = false;
}

void sinxos_empty_window_show()
{
    while (1)
    {
        sinxos_timer_inc_run_in_period(1);
        sinxos_timer_handler_run_in_period_private(5);
        // lv_sdl_window_push_event(display);

        // sinxos_canvas_refresh();
    }
}

#endif