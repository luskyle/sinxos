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

/**
 * parse style from css string
 */


#include "ltdos/json/cJson.h"
#include "ltdos/gui/core/misc/ltd-style.h"

typedef struct _ltd_css_node
{
    char* selector;
    ltd_style_t* style;
}ltd_css_node;

typedef struct _ltd_css_node_list
{
    int heap_size;
    int size;
    ltd_css_node** data;
}ltd_css_node_list;


ltd_css_node_list* ltd_style_create_from_multcss(char* css);

ltd_css_node* ltd_style_create_from_css(char* css);
