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

typedef enum _ButtonType{
    BTN_TYPE_BOE_TYPE = 0,
    BTN_TYPE_BOE_PLAIN = 1,
    BTN_TYPE_BOE_ROUND = 2,
    BTN_TYPE_BOE_IMGBTN = 3
}ButtonType;

typedef struct {
    sinxos_obj_t obj;
} sinxos_button_t;

extern const sinxos_obj_class_t sinxos_button_class;

/**
 * general button
 */

typedef void (*btn_event_handler) (sinxos_event_t*);

sinxos_obj_t* sinxos_button_create(sinxos_obj_t* parent, char* style, int level);

void sinxos_button_set_text(sinxos_obj_t* button, char* text);

void sinxos_button_set_img(sinxos_obj_t* obj, char* icon_src, int icon_w, int icon_h, char* icon_mode);

void sinxos_button_set_size(sinxos_obj_t* button, int w, int h);

void sinxos_button_set_radius(sinxos_obj_t* button, int radius);

#ifdef __cplusplus
} /*extern "C"*/
#endif