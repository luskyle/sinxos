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


extern const ltd_obj_class_t ltd_textarea_class;

/**
 * PUBLIC FUNCTIONS ltd_textarea
 */


ltd_obj_t* ltd_textarea_create(ltd_obj_t* parent, int w, int h);

void ltd_textarea_set_indent(ltd_obj_t* area, int indent);

ltd_obj_t* ltd_textarea_text_create(ltd_obj_t* area, char* text);

void ltd_textarea_text_update(ltd_obj_t* textobj, char* text);

void ltd_textarea_text_set_color(ltd_obj_t* obj, char* rgb);

void ltd_textarea_text_set_font_size(ltd_obj_t* obj, int fontsize);

void ltd_textarea_text_set_underline(ltd_obj_t* obj, char* underline);

void ltd_textarea_text_set_deleteline(ltd_obj_t* obj, char* deleteline);


#ifdef __cplusplus
} /* extern "C" */
#endif