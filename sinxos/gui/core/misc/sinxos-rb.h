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

#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#include "sinxos/gui/core/misc/sinxos-gui-types.h"
#include "stdbool.h"
#include "sinxos/assert.h"


typedef enum {
    SINXOS_RB_COLOR_RED,
    SINXOS_RB_COLOR_BLACK
} sinxos_rb_color_t;

typedef struct sinxos_rb_node_t {
    struct sinxos_rb_node_t * parent;
    struct sinxos_rb_node_t * left;
    struct sinxos_rb_node_t * right;
    sinxos_rb_color_t color;
    void * data;
} sinxos_rb_node_t;

typedef int8_t sinxos_rb_compare_res_t;

typedef sinxos_rb_compare_res_t (*sinxos_rb_compare_t)(const void * a, const void * b);

typedef struct {
    sinxos_rb_node_t * root;
    sinxos_rb_compare_t compare;
    size_t size;
} sinxos_rb_t;


bool sinxos_rb_init(sinxos_rb_t* tree, sinxos_rb_compare_t compare, size_t node_size);

sinxos_rb_node_t* sinxos_rb_insert(sinxos_rb_t* tree, void* key);

sinxos_rb_node_t* sinxos_rb_find(sinxos_rb_t* tree, const void* key);

void* sinxos_rb_remove_node(sinxos_rb_t* tree, sinxos_rb_node_t* node);

void* sinxos_rb_remove(sinxos_rb_t* tree, const void * key);

bool sinxos_rb_drop_node(sinxos_rb_t* tree, sinxos_rb_node_t* node);

bool sinxos_rb_drop(sinxos_rb_t* tree, const void* key);

sinxos_rb_node_t* sinxos_rb_minimum(sinxos_rb_t* node);

sinxos_rb_node_t* sinxos_rb_maximum(sinxos_rb_t* node);

sinxos_rb_node_t* sinxos_rb_minimum_from(sinxos_rb_node_t* node);

sinxos_rb_node_t* sinxos_rb_maximum_from(sinxos_rb_node_t* node);

void sinxos_rb_destroy(sinxos_rb_t * tree);


#ifdef __cplusplus
} /*extern "C"*/
#endif
