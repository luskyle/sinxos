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


#include "sinxos/gui/ltd-gui.h"
#include "sinxos/gui/core/ltd-obj.h"
#include "sinxos/lottie/rlottie_capi.h"


typedef enum {
    LTD_RLOTTIE_CTRL_FORWARD  = 0,
    LTD_RLOTTIE_CTRL_BACKWARD = 1,
    LTD_RLOTTIE_CTRL_PAUSE    = 2,
    LTD_RLOTTIE_CTRL_PLAY     = 0, /* Yes, play = 0 is the default mode */
    LTD_RLOTTIE_CTRL_LOOP     = 8,
} ltd_rlottie_ctrl_t;


ltd_obj_t * ltd_lottie_create_from_file(ltd_obj_t * parent, int32_t width, int32_t height, const char * path);

void ltd_lottie_set_play_mode(ltd_obj_t * rlottie, const ltd_rlottie_ctrl_t ctrl);


#ifdef __cplusplus
} /* extern "C" */
#endif