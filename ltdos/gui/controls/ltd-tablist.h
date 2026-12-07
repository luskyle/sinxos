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


typedef struct _ltd_tab
{
    ltd_obj_t* obj;
    uint32_t index;
}ltd_tab;

typedef struct _ltd_tablist
{
    int heap_size;
    int size;
    ltd_tab** data;
    
    ltd_dir_t direction;
    ltd_obj_t* obj;
    uint32_t active_index;
}ltd_tablist;


extern const ltd_obj_class_t ltd_tablist_class;


/**
 * PUBLIC FUNCTIONS
 */


ltd_tablist* ltd_tablist_create(ltd_obj_t* parent);

ltd_tab* ltd_tab_create(ltd_obj_t* obj, const char * name);

void ltd_tablist_add_tab(ltd_tablist* list, char* name);

void ltd_tablist_add_obj(ltd_tablist* list, int index, ltd_obj_t* obj);

void ltd_tablist_rename_tab(ltd_tablist* list, int index, char* name);

uint32_t ltd_tablist_get_tab_count(ltd_tablist* tablist);

uint32_t ltd_tablist_get_tab_active(ltd_tablist* tablist);

/**
 * Show a tab
 * @param obj       pointer to a tabview widget
 * @param idx       the index of the tab to show
 * @param anim_en   LTD_ANIM_ON/OFF
 */
void ltd_tablist_set_active(ltd_obj_t * obj, uint32_t idx, ltd_anim_enable_t anim_en);

/**
 * Set the position of the tab bar
 * @param obj       pointer to a tabview widget
 * @param dir       LTD_DIR_TOP/BOTTOM/LEFT/RIGHT
 */
void ltd_tablist_set_direction(ltd_obj_t * obj, ltd_dir_t dir);


#ifdef __cplusplus
} /*extern "C"*/
#endif