/******************************************************************************
* MIT licence
*
* Copyright (c) 2021 LVGL Kft
* 
* Permission is hereby granted, free of charge, to any person obtaining a copy 
* of this software and associated documentation files (the “Software”), to deal 
* in the Software without restriction, including without limitation the rights 
* to use, copy, modify, merge, publish, distribute, sublicense, and/or sell 
* copies of the Software, and to permit persons to whom the Software is furnished
* to do so, subject to the following conditions:
* 
* The above copyright notice and this permission notice shall be included in all 
* copies or substantial portions of the Software.
* 
* THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, 
* INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR 
* PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE 
* FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR 
* OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER 
* DEALINGS IN THE SOFTWARE.
*
********************************************************************************/

#include "sinxos/gui/core/misc/ltd-rb.h"
#include "sinxos/string.h"
#include "sinxos/log/ltd-log.h"

static ltd_rb_node_t * rb_create_node(ltd_rb_t * tree);
static ltd_rb_node_t * rb_find_leaf_parent(ltd_rb_t * tree, ltd_rb_node_t * node);
static void rb_right_rotate(ltd_rb_t * tree, ltd_rb_node_t * node);
static void rb_left_rotate(ltd_rb_t * tree, ltd_rb_node_t * node);
static void rb_insert_color(ltd_rb_t * tree, ltd_rb_node_t * node);
static void rb_delete_color(ltd_rb_t * tree, ltd_rb_node_t * node1, ltd_rb_node_t * node2);

bool ltd_rb_init(ltd_rb_t * tree, ltd_rb_compare_t compare, size_t node_size)
{
    assert(tree);
    assert(compare);
    assert(node_size > 0);

    if(tree == NULL || compare == NULL || node_size == 0) {
        return false;
    }

    memset(tree, 0, sizeof(ltd_rb_t));

    tree->root = NULL;
    tree->compare = compare;
    tree->size = node_size;

    return true;
}

ltd_rb_node_t * ltd_rb_insert(ltd_rb_t * tree, void * key)
{
    assert(tree);
    if(tree == NULL) {
        return NULL;
    }

    ltd_rb_node_t * node = ltd_rb_find(tree, key);
    if(node) return node;
    else {
        node = rb_create_node(tree);
        if(node == NULL) return NULL;

        if(tree->root == NULL) {
            tree->root = node;
            node->parent = NULL;
            node->color = LTD_RB_COLOR_BLACK;
            return node;
        }
    }

    void * new_data = node->data;
    node->data = key;
    ltd_rb_node_t * parent = rb_find_leaf_parent(tree, node);

    node->parent = parent;
    node->color = LTD_RB_COLOR_RED;

    if(tree->compare(key, parent->data) < 0) parent->left = node;
    else parent->right = node;

    rb_insert_color(tree, node);

    node->data = new_data;
    return node;
}

ltd_rb_node_t * ltd_rb_find(ltd_rb_t * tree, const void * key)
{
    assert(tree);
    if(tree == NULL) {
        return NULL;
    }

    ltd_rb_node_t * current = tree->root;

    while(current != NULL) {
        ltd_rb_compare_res_t cmp = tree->compare(key, current->data);

        if(cmp == 0) {
            return current;
        }
        else if(cmp < 0) {
            current = current->left;
        }
        else {
            current = current->right;
        }
    }

    return NULL;
}

void * ltd_rb_remove_node(ltd_rb_t * tree, ltd_rb_node_t * node)
{
    ltd_rb_node_t * child = NULL;
    ltd_rb_node_t * parent = NULL;
    ltd_rb_color_t color = LTD_RB_COLOR_BLACK;

    if(node->left != NULL && node->right != NULL) {
        ltd_rb_node_t * replace = node;
        replace = ltd_rb_minimum_from(replace->right);

        if(node->parent != NULL) {
            if(node->parent->left == node) {
                node->parent->left = replace;
            }
            else {
                node->parent->right = replace;
            }
        }
        else {
            tree->root = replace;
        }

        child = replace->right;
        parent = replace->parent;
        color = replace->color;

        if(parent == node) {
            parent = replace;
        }
        else {
            if(child != NULL) {
                child->parent = parent;
            }
            parent->left = child;
            replace->right = node->right;
            node->right->parent = replace;
        }

        replace->parent = node->parent;
        replace->color = node->color;
        replace->left = node->left;
        node->left->parent = replace;

        if(color == LTD_RB_COLOR_BLACK) {
            rb_delete_color(tree, child, parent);
        }

        void * data = node->data;
        free(node);
        return data;
    }

    child = node->right != NULL ? node->right : node->left;
    parent = node->parent;
    color = node->color;

    if(child != NULL) {
        child->parent = parent;
    }

    if(parent != NULL) {
        if(parent->left == node) {
            parent->left = child;
        }
        else {
            parent->right = child;
        }
    }
    else {
        tree->root = child;
    }

    if(color == LTD_RB_COLOR_BLACK) {
        rb_delete_color(tree, child, parent);
    }

    void * data = node->data;
    free(node);
    return data;
}

void * ltd_rb_remove(ltd_rb_t * tree, const void * key)
{
    assert(tree);
    if(tree == NULL) {
        return NULL;
    }

    ltd_rb_node_t * node = ltd_rb_find(tree, key);
    assert(node);
    if(node == NULL) {
        LTD_LOG_WARN("rb delete %d not found", (int)(uintptr_t)key);
        return NULL;
    }

    return ltd_rb_remove_node(tree, node);
}

bool ltd_rb_drop_node(ltd_rb_t * tree, ltd_rb_node_t * node)
{
    assert(tree);
    if(tree == NULL) {
        return false;
    }

    void * data = ltd_rb_remove_node(tree, node);
    if(data) {
        free(data);
        return true;
    }
    return false;
}

bool ltd_rb_drop(ltd_rb_t * tree, const void * key)
{
    assert(tree);
    if(tree == NULL) {
        return NULL;
    }

    void * data = ltd_rb_remove(tree, key);
    if(data) {
        free(data);
        return true;
    }
    return false;
}

void ltd_rb_destroy(ltd_rb_t * tree)
{
    assert(tree);

    if(tree == NULL) {
        return;
    }

    ltd_rb_node_t * node = tree->root;
    ltd_rb_node_t * parent = NULL;

    while(node != NULL) {
        if(node->left != NULL) {
            node = node->left;
        }
        else if(node->right != NULL) {
            node = node->right;
        }
        else {
            parent = node->parent;
            if(parent != NULL) {
                if(parent->left == node) {
                    parent->left = NULL;
                }
                else {
                    parent->right = NULL;
                }
            }
            free(node->data);
            free(node);
            node = parent;
        }
    }
    tree->root = NULL;
}

ltd_rb_node_t * ltd_rb_minimum(ltd_rb_t * tree)
{
    assert(tree);
    if(tree == NULL) {
        return NULL;
    }
    return ltd_rb_minimum_from(tree->root);
}

ltd_rb_node_t * ltd_rb_maximum(ltd_rb_t * tree)
{
    assert(tree);
    if(tree == NULL) {
        return NULL;
    }
    return ltd_rb_maximum_from(tree->root);
}

ltd_rb_node_t * ltd_rb_minimum_from(ltd_rb_node_t * node)
{
    while(node->left != NULL) {
        node = node->left;
    }

    return node;
}

ltd_rb_node_t * ltd_rb_maximum_from(ltd_rb_node_t * node)
{
    while(node->right != NULL) {
        node = node->right;
    }

    return node;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static ltd_rb_node_t * rb_create_node(ltd_rb_t * tree)
{
    ltd_rb_node_t * node = calloc(1, sizeof(ltd_rb_node_t));
    assert(node);
    if(node == NULL) {
        return NULL;
    }

    node->data = calloc(1, tree->size);
    assert(node->data);
    if(node->data == NULL) {
        free(node);
        return NULL;
    }

    node->color = LTD_RB_COLOR_RED;
    node->left = NULL;
    node->right = NULL;

    return node;
}

static ltd_rb_node_t * rb_find_leaf_parent(ltd_rb_t * tree, ltd_rb_node_t * node)
{
    ltd_rb_node_t * current = tree->root;
    ltd_rb_node_t * parent = current;

    while(current != NULL) {
        parent = current;

        if(tree->compare(node->data, current->data) < 0) {
            current = current->left;
        }
        else {
            current = current->right;
        }
    }

    return parent;
}

static void rb_right_rotate(ltd_rb_t * tree, ltd_rb_node_t * node)
{
    ltd_rb_node_t * left = node->left;
    node->left = left->right;

    if(left->right != NULL) {
        left->right->parent = node;
    }

    left->parent = node->parent;

    if(node->parent == NULL) {
        tree->root = left;
    }
    else if(node == node->parent->right) {
        node->parent->right = left;
    }
    else {
        node->parent->left = left;
    }

    left->right = node;
    node->parent = left;
}

static void rb_left_rotate(ltd_rb_t * tree, ltd_rb_node_t * node)
{
    ltd_rb_node_t * right = node->right;
    node->right = right->left;

    if(right->left != NULL) {
        right->left->parent = node;
    }

    right->parent = node->parent;

    if(node->parent == NULL) {
        tree->root = right;
    }
    else if(node == node->parent->left) {
        node->parent->left = right;
    }
    else {
        node->parent->right = right;
    }

    right->left = node;
    node->parent = right;
}

static void rb_insert_color(ltd_rb_t * tree, ltd_rb_node_t * node)
{
    ltd_rb_node_t * parent = NULL;
    ltd_rb_node_t * gparent = NULL;

    while((parent = node->parent) && parent->color == LTD_RB_COLOR_RED) {
        gparent = parent->parent;

        if(parent == gparent->left) {
            {
                ltd_rb_node_t * uncle = gparent->right;
                if(uncle && uncle->color == LTD_RB_COLOR_RED) {
                    uncle->color = LTD_RB_COLOR_BLACK;
                    parent->color = LTD_RB_COLOR_BLACK;
                    gparent->color = LTD_RB_COLOR_RED;
                    node = gparent;
                    continue;
                }
            }

            if(parent->right == node) {
                ltd_rb_node_t * tmp;
                rb_left_rotate(tree, parent);
                tmp = parent;
                parent = node;
                node = tmp;
            }

            parent->color = LTD_RB_COLOR_BLACK;
            gparent->color = LTD_RB_COLOR_RED;
            rb_right_rotate(tree, gparent);
        }
        else {
            {
                ltd_rb_node_t * uncle = gparent->left;
                if(uncle && uncle->color == LTD_RB_COLOR_RED) {
                    uncle->color = LTD_RB_COLOR_BLACK;
                    parent->color = LTD_RB_COLOR_BLACK;
                    gparent->color = LTD_RB_COLOR_RED;
                    node = gparent;
                    continue;
                }
            }

            if(parent->left == node) {
                ltd_rb_node_t * tmp;
                rb_right_rotate(tree, parent);
                tmp = parent;
                parent = node;
                node = tmp;
            }

            parent->color = LTD_RB_COLOR_BLACK;
            gparent->color = LTD_RB_COLOR_RED;
            rb_left_rotate(tree, gparent);
        }
    }

    tree->root->color = LTD_RB_COLOR_BLACK;
}

static void rb_delete_color(ltd_rb_t * tree, ltd_rb_node_t * node1, ltd_rb_node_t * node2)
{
    assert(tree);
    if(tree == NULL) {
        return;
    }

    while((node1 == NULL || node1->color == LTD_RB_COLOR_BLACK) && node1 != tree->root) {
        if(node2->left == node1) {
            ltd_rb_node_t * pNode2 = node2->right;
            if(pNode2->color == LTD_RB_COLOR_RED) {
                pNode2->color = LTD_RB_COLOR_BLACK;
                node2->color = LTD_RB_COLOR_RED;
                rb_left_rotate(tree, node2);
                pNode2 = node2->right;
            }

            if((pNode2->left == NULL || pNode2->left->color == LTD_RB_COLOR_BLACK)
               && (pNode2->right == NULL || pNode2->right->color == LTD_RB_COLOR_BLACK)) {
                pNode2->color = LTD_RB_COLOR_RED;
                node1 = node2;
                node2 = node2->parent;
            }
            else {
                if(pNode2->right == NULL || pNode2->right->color == LTD_RB_COLOR_BLACK) {
                    pNode2->left->color = LTD_RB_COLOR_BLACK;
                    pNode2->color = LTD_RB_COLOR_RED;
                    rb_right_rotate(tree, pNode2);
                    pNode2 = node2->right;
                }
                pNode2->color = node2->color;
                node2->color = LTD_RB_COLOR_BLACK;
                pNode2->right->color = LTD_RB_COLOR_BLACK;
                rb_left_rotate(tree, node2);
                node1 = tree->root;
                break;
            }
        }
        else {
            ltd_rb_node_t * pNode2 = node2->left;
            if(pNode2->color == LTD_RB_COLOR_RED) {
                pNode2->color = LTD_RB_COLOR_BLACK;
                node2->color = LTD_RB_COLOR_RED;
                rb_right_rotate(tree, node2);
                pNode2 = node2->left;
            }

            if((pNode2->left == NULL || pNode2->left->color == LTD_RB_COLOR_BLACK)
               && (pNode2->right == NULL || pNode2->right->color == LTD_RB_COLOR_BLACK)) {
                pNode2->color = LTD_RB_COLOR_RED;
                node1 = node2;
                node2 = node2->parent;
            }
            else {
                if(pNode2->left == NULL || pNode2->left->color == LTD_RB_COLOR_BLACK) {
                    pNode2->right->color = LTD_RB_COLOR_BLACK;
                    pNode2->color = LTD_RB_COLOR_RED;
                    rb_left_rotate(tree, pNode2);
                    pNode2 = node2->left;
                }
                pNode2->color = node2->color;
                node2->color = LTD_RB_COLOR_BLACK;
                pNode2->left->color = LTD_RB_COLOR_BLACK;
                rb_right_rotate(tree, node2);
                node1 = tree->root;
                break;
            }
        }
    }
    if(node1 != NULL)
        node1->color = LTD_RB_COLOR_BLACK;
}
