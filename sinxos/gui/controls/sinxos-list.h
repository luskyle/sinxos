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


extern const sinxos_obj_class_t sinxos_list_class;
extern const sinxos_obj_class_t sinxos_list_text_class;
extern const sinxos_obj_class_t sinxos_list_button_class;


sinxos_obj_t* sinxos_list_create(sinxos_obj_t* parent, int w, int h, char* direction);

sinxos_obj_t * sinxos_list_create_simple(sinxos_obj_t * parent);

/**
 * Add text to a list
 * @param list      pointer to a list, it will be the parent of the new label
 * @param txt       text of the new label
 * @return          pointer to the created label
 */
sinxos_obj_t * sinxos_list_add_text(sinxos_obj_t * list, const char * txt);


sinxos_obj_t * sinxos_list_add_button(sinxos_obj_t * list, char* direction,
                                    char* icon_src, int icon_w, int icon_h, char* icon_mode, 
                                    const char * txt);

sinxos_obj_t * sinxos_list_add_button_simple(sinxos_obj_t * list, const void * icon, const char * txt);

/**
 * Get text of a given list button
 * @param list      pointer to a list
 * @param btn       pointer to the button
 * @return          text of btn, if btn doesn't have text "" will be returned
 */
const char * sinxos_list_get_button_text(sinxos_obj_t * list, sinxos_obj_t * btn);

/**
 * Set text of a given list button
 * @param list      pointer to a list
 * @param btn       pointer to the button
 * @param txt       pointer to the text
 * @return          text of btn, if btn doesn't have text "" will be returned
 */
void sinxos_list_set_button_text(sinxos_obj_t * list, sinxos_obj_t * btn, const char * txt);

void sinxos_list_set_scrollable(sinxos_obj_t* list, char* scrollable);


#ifdef __cplusplus
} /*extern "C"*/
#endif