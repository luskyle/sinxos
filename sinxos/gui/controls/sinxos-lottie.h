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


#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/lottie/rlottie_capi.h"


typedef enum {
    SINXOS_RLOTTIE_CTRL_FORWARD  = 0,
    SINXOS_RLOTTIE_CTRL_BACKWARD = 1,
    SINXOS_RLOTTIE_CTRL_PAUSE    = 2,
    SINXOS_RLOTTIE_CTRL_PLAY     = 0, /* Yes, play = 0 is the default mode */
    SINXOS_RLOTTIE_CTRL_LOOP     = 8,
} sinxos_rlottie_ctrl_t;


sinxos_obj_t * sinxos_lottie_create_from_file(sinxos_obj_t * parent, int32_t width, int32_t height, const char * path);

void sinxos_lottie_set_play_mode(sinxos_obj_t * rlottie, const sinxos_rlottie_ctrl_t ctrl);


#ifdef __cplusplus
} /* extern "C" */
#endif