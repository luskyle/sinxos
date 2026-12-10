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


#include "sinxos/gui/ltd-gui.h"
// #include "sinxos/gui/core/ltd-obj.h"
#include "sinxos/sys/types.h"


/*-----------------
 * Cache entry slot
 *----------------*/
struct _ltd_cache_ops_t;
struct _ltd_cache_t;
struct _ltd_cache_class_t;
struct _ltd_cache_entry_t;

typedef struct _ltd_cache_ops_t     ltd_cache_ops_t;
typedef struct _ltd_cache_t         ltd_cache_t;
typedef struct _ltd_cache_class_t   ltd_cache_class_t;
typedef struct _ltd_cache_entry_t   ltd_cache_entry_t;

typedef int8_t ltd_cache_compare_res_t;
typedef bool (*ltd_cache_create_cb_t)(void * node, void * user_data);
typedef void (*ltd_cache_free_cb_t)(void * node, void * user_data);
typedef ltd_cache_compare_res_t (*ltd_cache_compare_cb_t)(const void * a, const void * b);

typedef void * (*ltd_cache_alloc_cb_t)(void);
typedef bool (*ltd_cache_init_cb_t)(ltd_cache_t * cache);
typedef void (*ltd_cache_destroy_cb_t)(ltd_cache_t * cache, void * user_data);
typedef ltd_cache_entry_t * (*ltd_cache_get_cb_t)(ltd_cache_t * cache, const void * key, void * user_data);
typedef ltd_cache_entry_t * (*ltd_cache_add_cb_t)(ltd_cache_t * cache, const void * key, void * user_data);
typedef void (*ltd_cache_remove_cb_t)(ltd_cache_t * cache, ltd_cache_entry_t * entry, void * user_data);
typedef void (*ltd_cache_drop_cb_t)(ltd_cache_t * cache, const void * key, void * user_data);
typedef void (*ltd_cache_clear_cb_t)(ltd_cache_t * cache, void * user_data);

struct _ltd_cache_ops_t {
    ltd_cache_compare_cb_t compare_cb;
    ltd_cache_create_cb_t create_cb;
    ltd_cache_free_cb_t free_cb;
};

struct _ltd_cache_t {
    const ltd_cache_class_t * clz;

    size_t node_size;

    size_t max_size;
    size_t size;

    ltd_cache_ops_t ops;
};

struct _ltd_cache_class_t {
    ltd_cache_alloc_cb_t alloc_cb;
    ltd_cache_init_cb_t init_cb;
    ltd_cache_destroy_cb_t destroy_cb;

    ltd_cache_get_cb_t get_cb;
    ltd_cache_add_cb_t add_cb;
    ltd_cache_remove_cb_t remove_cb;
    ltd_cache_drop_cb_t drop_cb;
    ltd_cache_clear_cb_t drop_all_cb;
};

/*-----------------
 * Cache entry slot
 *----------------*/

struct _ltd_cache_slot_size_t;

typedef struct _ltd_cache_slot_size_t ltd_cache_slot_size_t;

struct _ltd_cache_slot_size_t {
    size_t size;
};


#ifdef __cplusplus
} /*extern "C"*/
#endif
