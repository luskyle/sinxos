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

#pragma once


#ifdef __cplusplus
extern "C" {
#endif


#include "sinxos/gui/input/screen/sinxos-sdl-screen.h"
#include "sinxos/gui/input/sinxos-indev.h"


sinxos_indev_t * sinxos_sdl_mouse_create(void);

sinxos_indev_t * sinxos_sdl_mousewheel_create(void);


#ifdef __cplusplus
} /* extern "C" */
#endif
