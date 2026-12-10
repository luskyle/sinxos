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


#include "sinxos/gui/sinxos-gui.h"
// #include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/sys/types.h"


/*-----------------
 * Cache entry slot
 *----------------*/
struct _sinxos_cache_ops_t;
struct _sinxos_cache_t;
struct _sinxos_cache_class_t;
struct _sinxos_cache_entry_t;

typedef struct _sinxos_cache_ops_t     sinxos_cache_ops_t;
typedef struct _sinxos_cache_t         sinxos_cache_t;
typedef struct _sinxos_cache_class_t   sinxos_cache_class_t;
typedef struct _sinxos_cache_entry_t   sinxos_cache_entry_t;

typedef int8_t sinxos_cache_compare_res_t;
typedef bool (*sinxos_cache_create_cb_t)(void * node, void * user_data);
typedef void (*sinxos_cache_free_cb_t)(void * node, void * user_data);
typedef sinxos_cache_compare_res_t (*sinxos_cache_compare_cb_t)(const void * a, const void * b);

typedef void * (*sinxos_cache_alloc_cb_t)(void);
typedef bool (*sinxos_cache_init_cb_t)(sinxos_cache_t * cache);
typedef void (*sinxos_cache_destroy_cb_t)(sinxos_cache_t * cache, void * user_data);
typedef sinxos_cache_entry_t * (*sinxos_cache_get_cb_t)(sinxos_cache_t * cache, const void * key, void * user_data);
typedef sinxos_cache_entry_t * (*sinxos_cache_add_cb_t)(sinxos_cache_t * cache, const void * key, void * user_data);
typedef void (*sinxos_cache_remove_cb_t)(sinxos_cache_t * cache, sinxos_cache_entry_t * entry, void * user_data);
typedef void (*sinxos_cache_drop_cb_t)(sinxos_cache_t * cache, const void * key, void * user_data);
typedef void (*sinxos_cache_clear_cb_t)(sinxos_cache_t * cache, void * user_data);

struct _sinxos_cache_ops_t {
    sinxos_cache_compare_cb_t compare_cb;
    sinxos_cache_create_cb_t create_cb;
    sinxos_cache_free_cb_t free_cb;
};

struct _sinxos_cache_t {
    const sinxos_cache_class_t * clz;

    size_t node_size;

    size_t max_size;
    size_t size;

    sinxos_cache_ops_t ops;
};

struct _sinxos_cache_class_t {
    sinxos_cache_alloc_cb_t alloc_cb;
    sinxos_cache_init_cb_t init_cb;
    sinxos_cache_destroy_cb_t destroy_cb;

    sinxos_cache_get_cb_t get_cb;
    sinxos_cache_add_cb_t add_cb;
    sinxos_cache_remove_cb_t remove_cb;
    sinxos_cache_drop_cb_t drop_cb;
    sinxos_cache_clear_cb_t drop_all_cb;
};

/*-----------------
 * Cache entry slot
 *----------------*/

struct _sinxos_cache_slot_size_t;

typedef struct _sinxos_cache_slot_size_t sinxos_cache_slot_size_t;

struct _sinxos_cache_slot_size_t {
    size_t size;
};


#ifdef __cplusplus
} /*extern "C"*/
#endif
