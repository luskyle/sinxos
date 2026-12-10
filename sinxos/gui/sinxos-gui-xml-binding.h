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

#include "sinxos/xml/sinxos-xml.h"
#include "sinxos/gui/core/misc/sinxos-gui-types.h"

typedef struct _ui_tree_node
{
    char* tag;
    sinxos_xml_attribute_list* attributes;

    struct _ui_tree_node* parent;
    struct _ui_tree_node* child;
    struct _ui_tree_node* sibling;

    // 用于 N-ary tree 层次遍历
    struct _ui_tree_node* logic_parent;

    // 实例化后的对象
    sinxos_obj_t* object;

}ui_tree_node;


typedef struct _ui_tree_node_list
{
    int heap_size;
    int size;
    ui_tree_node** data;
}ui_tree_node_list;


typedef struct _ui_tree
{
    ui_tree_node* root;

    ui_tree_node_list* nodes;
}ui_tree;


typedef struct _ui_command
{
    struct _ui_tree_node* object;
    struct _ui_tree_node* child;

    int change_object;
}ui_command;

typedef struct _ui_command_list
{
    int heap_size;
    int size;
    ui_command** data;
}ui_command_list;



ui_tree* sinxos_load_ui_layout(char* xmlpath);

ui_tree_node* sinxos_find_node_by_name(ui_tree* tree, char* name);

char* sinxos_ui_node_get_attribute(ui_tree_node* node, char* attribute);


ui_command_list* build_ui_command_list(ui_tree* tree);
ui_tree* ui_nary_tree_build(sinxos_xml_doc* doc);