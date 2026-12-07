/*************************************************************************************
* 
* LGPL Licence
* 
* Copyright (C) 2024-2029 luzhanhui, BOE. All right reserved.
*
* leetide-ext-gui is free software: you can redistribute it and/or modify 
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
* with leetide-ext-gui. If not, see <https://www.gnu.org/licenses/>.
*
*************************************************************************************/

#pragma once

#ifdef CONFIG_USE_SDL

#include <SDL2/SDL.h>
#include "ltdos/stdbool.h"

typedef struct _ltd_sdl_event
{
    int32_t code;
    void* data1;
    void* data2;
}ltd_sdl_event;


typedef enum _ltd_sdl_event_type
{
    GUI_EVENT_TYPE_ANY = SDL_USEREVENT + 1,
    GUI_EVENT_TYPE_CLEAN
}ltd_sdl_event_type;


bool ltd_sdl_event_send(ltd_sdl_event* e);

#endif