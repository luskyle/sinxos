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

#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/gui/controls/sinxos-image.h"
#include "sinxos/gui/controls/sinxos-lottie.h"

/** definition in lottieanimation_capi.c */
struct Lottie_Animation_S;
typedef struct _sinxos_lottie_t{
    sinxos_image_t img_ext;
    struct Lottie_Animation_S * animation;
    sinxos_timer_t * task;
    sinxos_image_dsc_t imgdsc;
    size_t total_frames;
    size_t current_frame;
    size_t framerate;
    uint32_t * allocated_buf;
    size_t allocated_buffer_size;
    size_t scanline_width;
    sinxos_rlottie_ctrl_t play_ctrl;
    size_t dest_frame;
} sinxos_lottie_t;

extern const sinxos_obj_class_t sinxos_lottie_class;

sinxos_obj_t * sinxos_rlottie_create_from_raw(sinxos_obj_t * parent, int32_t width, int32_t height, const char* rlottie_desc);

void sinxos_rlottie_set_current_frame(sinxos_obj_t * rlottie, const size_t goto_frame);
