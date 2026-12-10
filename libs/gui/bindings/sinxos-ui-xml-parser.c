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

#include "sinxos/gui/sinxos-gui-xml-binding.h"
#include "sinxos/stdio.h"
#include "sinxos/stdlib.h"
#include "sinxos/xml/sinxos-xml.h"
#include "sinxos/string.h"

/********************
 * list methods
 * ****************/
ui_tree_node_list* ui_tree_node_list_init(void)
{
    ui_tree_node_list* list = (ui_tree_node_list*)malloc(sizeof(ui_tree_node_list));
    list->heap_size = 1;
    list->size = 0;
    list->data = (ui_tree_node**)malloc(sizeof(ui_tree_node*) * list->heap_size);

    return list;
}

void ui_tree_node_list_add(ui_tree_node_list* list, ui_tree_node* node)
{
    while (list->size >= list->heap_size) {
        list->heap_size *= 2;
        list->data = (ui_tree_node**) realloc(list->data, sizeof(ui_tree_node*) * list->heap_size);
    }

    list->data[list->size++] = node;
}

/********************
 * B Tree methods
 * 
 * ****************/
ui_tree* ui_tree_init(void)
{
    ui_tree* tree = (ui_tree*)malloc(sizeof(ui_tree));
    tree->root = NULL;
    return tree;
}

ui_tree_node* ui_tree_add_root(ui_tree* tree, sinxos_xml_attribute_list* attributes)
{
    ui_tree_node* node = (ui_tree_node*)malloc(sizeof(ui_tree_node));
    node->tag = "root";
    node->attributes = attributes;
    node->parent = NULL;
    node->child = NULL;
    node->sibling = NULL;
    node->logic_parent = NULL;

    tree->root = node;

    return node;
}

ui_tree_node* ui_tree_add_child(ui_tree_node* node, char* tag, sinxos_xml_attribute_list* attributes)
{
    ui_tree_node* child = (ui_tree_node*)malloc(sizeof(ui_tree_node));
    child->tag = tag;
    child->attributes = attributes;
    child->parent = node;
    child->child = NULL;
    child->sibling = NULL;

    node->child = child;

    return child;
}

ui_tree_node* ui_tree_add_sibling(ui_tree_node* node, char* tag, sinxos_xml_attribute_list* attributes)
{
    ui_tree_node* sibling = (ui_tree_node*)malloc(sizeof(ui_tree_node));
    sibling->tag = tag;
    sibling->attributes = attributes;
    sibling->parent = node;
    sibling->child = NULL;
    sibling->sibling = NULL;

    node->sibling = sibling;

    return sibling;
}

ui_tree_node* ui_tree_get_root(ui_tree* tree)
{
    return tree->root;
}

ui_tree_node* ui_tree_get_child(ui_tree_node* node)
{
    return node->child;
}

ui_tree_node* ui_tree_get_sibling(ui_tree_node* node)
{
    return node->sibling;
}

int ui_tree_is_empty(ui_tree* tree)
{
    return tree->root == NULL? 1 : 0;
}

int ui_tree_node_is_leaf(ui_tree_node* node)
{
    return node->child == NULL? 1 : 0;
}

int ui_tree_node_get_height(ui_tree_node* node)
{
    if(node == NULL)
    {
        return 0;
    }
    else
    {
        int lheight = ui_tree_node_get_height(node->child);
        int rheight = ui_tree_node_get_height(node->sibling);
        if (lheight > rheight)
            return (lheight + 1);
        else
            return (rheight + 1);
    }
}

char* sinxos_ui_node_get_attribute(ui_tree_node* node, char* attribute)
{
    if(strequal(node->tag, "root"))
    {
        return "";
    }

    for (int i = 0; i < node->attributes->size; i++)
    {
        char* key = node->attributes->data[i].key;
        char* value = node->attributes->data[i].value;

        if(strequal(key, attribute))
        {
            return value;
        }
    }

    return "";
}

void ui_tree_node_print(ui_tree_node* node, int attribute)
{
    if(node->parent != NULL)
    {
        int height = ui_tree_node_get_height(node);
        printf("node.tag=%s, parent=%s, child=%p\n",
                node->tag, node->parent->tag, node->child);

        if (attribute)
        {
            for (int i = 0; i < node->attributes->size; i++)
            {
                char* key = node->attributes->data[i].key;
                char* value = node->attributes->data[i].value;

                if(i < node->attributes->size - 1)
                {
                    printf("%s=%s, ", key, value);
                }
                else
                {
                    printf("%s=%s", key, value);
                }
            }
            printf("\n\n");
        }
    }
}

void ui_tree_inorder_traversal(ui_tree_node_list* list, ui_tree_node* node)
{
    if(node != NULL)
    {
        ui_tree_inorder_traversal(list, node->child);
        ui_tree_node_list_add(list, node);
        ui_tree_inorder_traversal(list, node->sibling);
    }
}

void ui_tree_preorder_traversal(ui_tree_node_list* list, ui_tree_node* node)
{
    if(node != NULL)
    {
        ui_tree_node_list_add(list, node);
        ui_tree_preorder_traversal(list, node->child);
        ui_tree_preorder_traversal(list, node->sibling);
    }
}

void ui_tree_postorder_traversal(ui_tree_node_list* list, ui_tree_node* node)
{
    if(node != NULL)
    {
        ui_tree_postorder_traversal(list, node->child);
        ui_tree_postorder_traversal(list, node->sibling);
        ui_tree_node_list_add(list, node);
    }
}

int ui_tree_get_node_count(ui_tree_node* node)
{
    if(node == NULL)
    {
        return 0;
    }

    int lcount = ui_tree_get_node_count(node->child);
    int rcount = ui_tree_get_node_count(node->sibling);

    return (lcount + rcount + 1);
}


/********************
 * N-ary Tree methods
 * 
 * ****************/

ui_tree* ui_nary_tree_init(void)
{
    return ui_tree_init();
}

ui_tree_node* ui_nary_tree_add_root(ui_tree* tree, sinxos_xml_attribute_list* attributes)
{
    return ui_tree_add_root(tree, attributes);
}

int ui_nary_tree_has_child(ui_tree_node* node)
{
    ui_tree_node* child = ui_tree_get_child(node);
    return child == NULL? 0 : 1;
}

ui_tree_node* ui_nary_tree_get_child(ui_tree_node* node)
{
    return ui_tree_get_child(node);
}

int ui_nary_tree_has_sibling(ui_tree_node* node)
{
    ui_tree_node* sibling = ui_tree_get_sibling(node);
    return sibling == NULL? 0 : 1;
}

ui_tree_node* ui_nary_tree_get_sibling(ui_tree_node* node)
{
    return ui_tree_get_sibling(node);
}

ui_tree_node* ui_nary_tree_add_sibling(ui_tree_node* node, char* tag, sinxos_xml_attribute_list* attributes)
{
    ui_tree_node* last = node;
    ui_tree_node* sibling = NULL;

    while (ui_nary_tree_has_sibling(last))
    {
        last = ui_nary_tree_get_sibling(last);
    }
    sibling = ui_tree_add_sibling(last, tag, attributes);

    return sibling;
}

ui_tree_node* ui_nary_tree_add_child(ui_tree_node* node, char* tag, sinxos_xml_attribute_list* attributes)
{
    ui_tree_node* child = NULL;

    if(!ui_nary_tree_has_child(node))
    {
        child = ui_tree_add_child(node, tag, attributes);
    }
    else
    {
        child = ui_nary_tree_add_sibling(ui_nary_tree_get_child(node), tag, attributes);
    }
    return child;
}

void ui_nary_tree_node_print(ui_tree_node* node)
{
    if(node)
    {
        printf("node.tag=%s, subparent=%s, parent=%s, child=%p\n",
                node->tag, node->logic_parent->tag, node->parent->tag, node->child);
    }
}

void ui_nary_tree_level_traversal(ui_tree_node_list* list, ui_tree_node* node, ui_tree_node* subparent)
{
    if(node == NULL)
    {
        return;
    }

    if(node->sibling)
    {
        node->sibling->logic_parent = subparent;
        ui_tree_node_list_add(list, node->sibling);
    }

    if(node->child)
    {
        node->child->logic_parent = node;
        ui_tree_node_list_add(list, node->child);
    }

    ui_nary_tree_level_traversal(list, node->child, node);
    ui_nary_tree_level_traversal(list, node->sibling, subparent);
}

void ui_nary_tree_build_private(ui_tree_node* node, sinxos_xml_node* xml_node)
{
    for (int i = 0; i < xml_node->children.size; i++) 
    {
        sinxos_xml_node* xml_child = xml_node->children.data[i];
        ui_tree_node* child= ui_nary_tree_add_child(node, xml_child->tag, &xml_child->attributes);

        if (xml_child->children.size == 0 && !xml_child->inner_text)
        {
            continue;
        }
        else
        {
            if (xml_child->children.size == 0)
            {
                ui_nary_tree_add_sibling(node, xml_child->tag, &xml_child->attributes);
            }
            else 
            {
                ui_nary_tree_build_private(child, xml_child);
            }
        }
    }
}


ui_tree* ui_nary_tree_build(sinxos_xml_doc* doc)
{
    ui_tree* tree = ui_nary_tree_init();
    ui_tree_node* root = ui_nary_tree_add_root(tree, NULL);
    ui_nary_tree_build_private(root, doc->root);

    ui_tree_node_list* list = ui_tree_node_list_init();
    ui_nary_tree_level_traversal(list, tree->root, tree->root);
    tree->nodes = list;

    for (int i = 0; i < list->size; i++)
    {
        ui_nary_tree_node_print(list->data[i]);
    }

    return tree;
}


ui_tree_node* sinxos_find_node_by_name(ui_tree* tree, char* name)
{
    ui_tree_node* node = NULL;

    for (int i = 0; i < tree->nodes->size; i++)
    {
        char* attribute = sinxos_ui_node_get_attribute(tree->nodes->data[i], "name");
        if(strequal(attribute, name))
        {
            node = tree->nodes->data[i];
            break;
        }
    }

    if(node == NULL)
    {
        printf("cannot find %s in ui tree.", name);
    }

    return node;
}


/********************
 * ui building command
 * 
 * ****************/


ui_command_list* ui_command_list_init(void)
{
    ui_command_list* list = (ui_command_list*)malloc(sizeof(ui_command_list));
    list->heap_size = 1;
    list->size = 0;
    list->data = (ui_command**)malloc(sizeof(ui_command*) * list->heap_size);

    return list;
}


void ui_command_list_add(ui_command_list* list, ui_command* command)
{
    while (list->size >= list->heap_size) {
        list->heap_size *= 2;
        list->data = (ui_command**) realloc(list->data, sizeof(ui_command*) * list->heap_size);
    }

    list->data[list->size++] = command;
}


ui_command_list* build_ui_command_list(ui_tree* tree)
{
    ui_tree_node_list* list = ui_tree_node_list_init();

    // printf("------------level traversal----------\n");
    ui_nary_tree_level_traversal(list, tree->root, tree->root);
    
    ui_command_list* cmdlist = ui_command_list_init();

    for (int i = 0; i < list->size; i++)
    {
        // ui_nary_tree_node_print(list->data[i]);

        ui_command* cmd = (ui_command*)malloc(sizeof(ui_command));
        cmd->object = list->data[i]->logic_parent;
        cmd->child = list->data[i];
        cmd->change_object = list->data[i]->child ? 1 : 0;

        ui_command_list_add(cmdlist, cmd);
    }

    return cmdlist;
}