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

/**
 * parse style from css string
 */


#include "sinxos/json/cJson.h"
#include "sinxos/gui/core/misc/sinxos-style.h"

typedef struct _sinxos_css_node
{
    char* selector;
    sinxos_style_t* style;
}sinxos_css_node;

typedef struct _sinxos_css_node_list
{
    int heap_size;
    int size;
    sinxos_css_node** data;
}sinxos_css_node_list;


sinxos_css_node_list* sinxos_style_create_from_multcss(char* css);

sinxos_css_node* sinxos_style_create_from_css(char* css);
