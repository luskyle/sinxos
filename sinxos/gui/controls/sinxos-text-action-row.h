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


#ifdef __cplusplus
extern "C" {
#endif


extern const sinxos_obj_class_t sinxos_text_row_class;
extern const sinxos_obj_class_t sinxos_text_row_text_class;
extern const sinxos_obj_class_t sinxos_text_row_button_class;


sinxos_obj_t* sinxos_text_row_create(sinxos_obj_t* parent);

void sinxos_text_row_set_image_simple(sinxos_obj_t * btn, const void * icon);

void sinxos_text_row_set_image(sinxos_obj_t* btn, char* icon_src, int icon_w, int icon_h, char* icon_mode);

void sinxos_text_row_set_title(sinxos_obj_t* btn, char* title);

void sinxos_text_row_set_text(sinxos_obj_t* btn, char* text);


#ifdef __cplusplus
}
#endif
