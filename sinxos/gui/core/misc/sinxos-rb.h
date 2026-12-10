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


#include "sinxos/gui/core/misc/ltd-gui-types.h"
#include "stdbool.h"
#include "sinxos/assert.h"


typedef enum {
    LTD_RB_COLOR_RED,
    LTD_RB_COLOR_BLACK
} ltd_rb_color_t;

typedef struct ltd_rb_node_t {
    struct ltd_rb_node_t * parent;
    struct ltd_rb_node_t * left;
    struct ltd_rb_node_t * right;
    ltd_rb_color_t color;
    void * data;
} ltd_rb_node_t;

typedef int8_t ltd_rb_compare_res_t;

typedef ltd_rb_compare_res_t (*ltd_rb_compare_t)(const void * a, const void * b);

typedef struct {
    ltd_rb_node_t * root;
    ltd_rb_compare_t compare;
    size_t size;
} ltd_rb_t;


bool ltd_rb_init(ltd_rb_t* tree, ltd_rb_compare_t compare, size_t node_size);

ltd_rb_node_t* ltd_rb_insert(ltd_rb_t* tree, void* key);

ltd_rb_node_t* ltd_rb_find(ltd_rb_t* tree, const void* key);

void* ltd_rb_remove_node(ltd_rb_t* tree, ltd_rb_node_t* node);

void* ltd_rb_remove(ltd_rb_t* tree, const void * key);

bool ltd_rb_drop_node(ltd_rb_t* tree, ltd_rb_node_t* node);

bool ltd_rb_drop(ltd_rb_t* tree, const void* key);

ltd_rb_node_t* ltd_rb_minimum(ltd_rb_t* node);

ltd_rb_node_t* ltd_rb_maximum(ltd_rb_t* node);

ltd_rb_node_t* ltd_rb_minimum_from(ltd_rb_node_t* node);

ltd_rb_node_t* ltd_rb_maximum_from(ltd_rb_node_t* node);

void ltd_rb_destroy(ltd_rb_t * tree);


#ifdef __cplusplus
} /*extern "C"*/
#endif
