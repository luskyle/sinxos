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


extern const ltd_obj_class_t ltd_list_class;
extern const ltd_obj_class_t ltd_list_text_class;
extern const ltd_obj_class_t ltd_list_button_class;


ltd_obj_t* ltd_list_create(ltd_obj_t* parent, int w, int h, char* direction);

ltd_obj_t * ltd_list_create_simple(ltd_obj_t * parent);

/**
 * Add text to a list
 * @param list      pointer to a list, it will be the parent of the new label
 * @param txt       text of the new label
 * @return          pointer to the created label
 */
ltd_obj_t * ltd_list_add_text(ltd_obj_t * list, const char * txt);


ltd_obj_t * ltd_list_add_button(ltd_obj_t * list, char* direction,
                                    char* icon_src, int icon_w, int icon_h, char* icon_mode, 
                                    const char * txt);

ltd_obj_t * ltd_list_add_button_simple(ltd_obj_t * list, const void * icon, const char * txt);

/**
 * Get text of a given list button
 * @param list      pointer to a list
 * @param btn       pointer to the button
 * @return          text of btn, if btn doesn't have text "" will be returned
 */
const char * ltd_list_get_button_text(ltd_obj_t * list, ltd_obj_t * btn);

/**
 * Set text of a given list button
 * @param list      pointer to a list
 * @param btn       pointer to the button
 * @param txt       pointer to the text
 * @return          text of btn, if btn doesn't have text "" will be returned
 */
void ltd_list_set_button_text(ltd_obj_t * list, ltd_obj_t * btn, const char * txt);

void ltd_list_set_scrollable(ltd_obj_t* list, char* scrollable);


#ifdef __cplusplus
} /*extern "C"*/
#endif