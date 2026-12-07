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


typedef struct _ltd_xml_attribute
{
    char* key;
    char* value;
}ltd_xml_attribute;


typedef struct _ltd_xml_attribute_list
{
    int heap_size;
    int size;
    ltd_xml_attribute* data;
}ltd_xml_attribute_list;


typedef struct _ltd_xml_node_list
{
    int heap_size;
    int size;
    struct _ltd_xml_node** data;
}ltd_xml_node_list;


typedef struct _ltd_xml_node
{
    char* tag;
    char* inner_text;
    struct _ltd_xml_node* parent;
    ltd_xml_attribute_list attributes;
    ltd_xml_node_list children;
}ltd_xml_node;


typedef struct _ltd_xml_doc
{
    ltd_xml_node* root;
    char* version;
    char* encoding;
}ltd_xml_doc;


typedef enum _ltd_xml_tag
{
    XML_TAG_START,
    XML_TAG_INLINE
}ltd_xml_tag;


void ltd_xml_attribute_free(ltd_xml_attribute* attr);


/**xml attribute list methods */

void ltd_xml_attribute_list_init(ltd_xml_attribute_list* list);

void ltd_xml_attribute_list_add(ltd_xml_attribute_list* list, ltd_xml_attribute* attr);


/**node list methods */

void ltd_xml_node_list_init(ltd_xml_node_list* list);

void ltd_xml_node_list_add(ltd_xml_node_list* list, ltd_xml_node* node);

ltd_xml_node* ltd_xml_node_list_at(ltd_xml_node_list* list, int index);

void ltd_xml_node_list_free(ltd_xml_node_list* list);


/** xml node methods */

ltd_xml_node* ltd_xml_node_create(ltd_xml_node* parent);

void ltd_xml_node_free(ltd_xml_node* node);

ltd_xml_node* ltd_xml_node_child_at(ltd_xml_node* parent, int index);

int ltd_xml_node_get_child_count(ltd_xml_node* parent);

ltd_xml_node_list* ltd_xml_node_get_children(ltd_xml_node* parent, const char* tag);

ltd_xml_attribute* ltd_xml_node_get_attribute(ltd_xml_node* node, char* key);

char* ltd_xml_node_get_attribute_value(ltd_xml_node* node, char* key);


/**xml docment methods */

ltd_xml_doc* ltd_xml_doc_create(const char* path);

int ltd_xml_doc_write(ltd_xml_doc* doc, const char* path, int indent);

void ltd_xml_doc_print(ltd_xml_doc* doc, int indent);

void ltd_xml_doc_free(ltd_xml_doc* doc);
