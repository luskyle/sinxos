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


extern const sinxos_obj_class_t sinxos_textarea_class;

/**
 * PUBLIC FUNCTIONS sinxos_textarea
 */


sinxos_obj_t* sinxos_textarea_create(sinxos_obj_t* parent, int w, int h);

void sinxos_textarea_set_indent(sinxos_obj_t* area, int indent);

sinxos_obj_t* sinxos_textarea_text_create(sinxos_obj_t* area, char* text);

void sinxos_textarea_text_update(sinxos_obj_t* textobj, char* text);

void sinxos_textarea_text_set_color(sinxos_obj_t* obj, char* rgb);

void sinxos_textarea_text_set_font_size(sinxos_obj_t* obj, int fontsize);

void sinxos_textarea_text_set_underline(sinxos_obj_t* obj, char* underline);

void sinxos_textarea_text_set_deleteline(sinxos_obj_t* obj, char* deleteline);


#ifdef __cplusplus
} /* extern "C" */
#endif