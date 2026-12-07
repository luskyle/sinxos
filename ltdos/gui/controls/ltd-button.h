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

#ifdef __cplusplus
extern "C" {
#endif


#include "ltdos/gui/ltd-gui.h"
#include "ltdos/gui/core/ltd-obj.h"

typedef enum _ButtonType{
    BTN_TYPE_BOE_TYPE = 0,
    BTN_TYPE_BOE_PLAIN = 1,
    BTN_TYPE_BOE_ROUND = 2,
    BTN_TYPE_BOE_IMGBTN = 3
}ButtonType;

typedef struct {
    ltd_obj_t obj;
} ltd_button_t;

extern const ltd_obj_class_t ltd_button_class;

/**
 * general button
 */

typedef void (*btn_event_handler) (ltd_event_t*);

ltd_obj_t* ltd_button_create(ltd_obj_t* parent, char* style, int level);

void ltd_button_set_text(ltd_obj_t* button, char* text);

void ltd_button_set_img(ltd_obj_t* obj, char* icon_src, int icon_w, int icon_h, char* icon_mode);

void ltd_button_set_size(ltd_obj_t* button, int w, int h);

void ltd_button_set_radius(ltd_obj_t* button, int radius);

#ifdef __cplusplus
} /*extern "C"*/
#endif