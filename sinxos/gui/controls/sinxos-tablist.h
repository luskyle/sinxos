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


typedef struct _sinxos_tab
{
    sinxos_obj_t* obj;
    uint32_t index;
}sinxos_tab;

typedef struct _sinxos_tablist
{
    int heap_size;
    int size;
    sinxos_tab** data;
    
    sinxos_dir_t direction;
    sinxos_obj_t* obj;
    uint32_t active_index;
}sinxos_tablist;


extern const sinxos_obj_class_t sinxos_tablist_class;


/**
 * PUBLIC FUNCTIONS
 */


sinxos_tablist* sinxos_tablist_create(sinxos_obj_t* parent);

sinxos_tab* sinxos_tab_create(sinxos_obj_t* obj, const char * name);

void sinxos_tablist_add_tab(sinxos_tablist* list, char* name);

void sinxos_tablist_add_obj(sinxos_tablist* list, int index, sinxos_obj_t* obj);

void sinxos_tablist_rename_tab(sinxos_tablist* list, int index, char* name);

uint32_t sinxos_tablist_get_tab_count(sinxos_tablist* tablist);

uint32_t sinxos_tablist_get_tab_active(sinxos_tablist* tablist);

/**
 * Show a tab
 * @param obj       pointer to a tabview widget
 * @param idx       the index of the tab to show
 * @param anim_en   SINXOS_ANIM_ON/OFF
 */
void sinxos_tablist_set_active(sinxos_obj_t * obj, uint32_t idx, sinxos_anim_enable_t anim_en);

/**
 * Set the position of the tab bar
 * @param obj       pointer to a tabview widget
 * @param dir       SINXOS_DIR_TOP/BOTTOM/LEFT/RIGHT
 */
void sinxos_tablist_set_direction(sinxos_obj_t * obj, sinxos_dir_t dir);


#ifdef __cplusplus
} /*extern "C"*/
#endif