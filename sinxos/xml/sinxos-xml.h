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


typedef struct _sinxos_xml_attribute
{
    char* key;
    char* value;
}sinxos_xml_attribute;


typedef struct _sinxos_xml_attribute_list
{
    int heap_size;
    int size;
    sinxos_xml_attribute* data;
}sinxos_xml_attribute_list;


typedef struct _sinxos_xml_node_list
{
    int heap_size;
    int size;
    struct _sinxos_xml_node** data;
}sinxos_xml_node_list;


typedef struct _sinxos_xml_node
{
    char* tag;
    char* inner_text;
    struct _sinxos_xml_node* parent;
    sinxos_xml_attribute_list attributes;
    sinxos_xml_node_list children;
}sinxos_xml_node;


typedef struct _sinxos_xml_doc
{
    sinxos_xml_node* root;
    char* version;
    char* encoding;
}sinxos_xml_doc;


typedef enum _sinxos_xml_tag
{
    XML_TAG_START,
    XML_TAG_INLINE
}sinxos_xml_tag;


void sinxos_xml_attribute_free(sinxos_xml_attribute* attr);


/**xml attribute list methods */

void sinxos_xml_attribute_list_init(sinxos_xml_attribute_list* list);

void sinxos_xml_attribute_list_add(sinxos_xml_attribute_list* list, sinxos_xml_attribute* attr);


/**node list methods */

void sinxos_xml_node_list_init(sinxos_xml_node_list* list);

void sinxos_xml_node_list_add(sinxos_xml_node_list* list, sinxos_xml_node* node);

sinxos_xml_node* sinxos_xml_node_list_at(sinxos_xml_node_list* list, int index);

void sinxos_xml_node_list_free(sinxos_xml_node_list* list);


/** xml node methods */

sinxos_xml_node* sinxos_xml_node_create(sinxos_xml_node* parent);

void sinxos_xml_node_free(sinxos_xml_node* node);

sinxos_xml_node* sinxos_xml_node_child_at(sinxos_xml_node* parent, int index);

int sinxos_xml_node_get_child_count(sinxos_xml_node* parent);

sinxos_xml_node_list* sinxos_xml_node_get_children(sinxos_xml_node* parent, const char* tag);

sinxos_xml_attribute* sinxos_xml_node_get_attribute(sinxos_xml_node* node, char* key);

char* sinxos_xml_node_get_attribute_value(sinxos_xml_node* node, char* key);


/**xml docment methods */

sinxos_xml_doc* sinxos_xml_doc_create(const char* path);

int sinxos_xml_doc_write(sinxos_xml_doc* doc, const char* path, int indent);

void sinxos_xml_doc_print(sinxos_xml_doc* doc, int indent);

void sinxos_xml_doc_free(sinxos_xml_doc* doc);
