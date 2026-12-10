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

#include "sinxos/gui/events/sinxos-sdl-event.h"

#ifdef CONFIG_USE_SDL

bool sinxos_sdl_event_send(sinxos_sdl_event* e)
{
    int eventnum = SDL_RegisterEvents(1);
    if(eventnum == -1)
    {
        return false;
    }

    SDL_Event event;
    event.type = eventnum;
    event.user.code = e->code;
    event.user.data1 = e->data1;
    event.user.data2 = e->data2;
    int result = SDL_PushEvent(&event);
}

#endif