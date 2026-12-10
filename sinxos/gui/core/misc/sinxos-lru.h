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
#include "sinxos/stdint.h"
#include "sinxos/stddef.h"
#include "sinxos/gui/core/misc/ltd-gui-types.h"


typedef enum {
    LTD_LRU_OK = 0,
    LTD_LRU_MISSING_CACHE,
    LTD_LRU_MISSING_KEY,
    LTD_LRU_MISSING_VALUE,
    LTD_LRU_LOCK_ERROR,
    LTD_LRU_VALUE_TOO_LARGE
} ltd_lru_res_t;

typedef void (*ltd_lru_free_cb_t)(void * v);

typedef struct _ltd_lru_item_t ltd_lru_item_t;

typedef struct ltd_lru_t {
    ltd_lru_item_t ** items;
    uint64_t access_count;
    size_t free_memory;
    size_t total_memory;
    size_t average_item_length;
    size_t hash_table_size;
    uint32_t seed;
    ltd_lru_free_cb_t value_free;
    ltd_lru_free_cb_t key_free;
    ltd_lru_item_t * free_items;
} ltd_lru_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

ltd_lru_t * ltd_lru_create(size_t cache_size, size_t average_length, ltd_lru_free_cb_t value_free, ltd_lru_free_cb_t key_free);

void ltd_lru_delete(ltd_lru_t * cache);

ltd_lru_res_t ltd_lru_set(ltd_lru_t * cache, const void * key, size_t key_length, void * value, size_t value_length);

ltd_lru_res_t ltd_lru_get(ltd_lru_t * cache, const void * key, size_t key_size, void ** value);

ltd_lru_res_t ltd_lru_remove(ltd_lru_t * cache, const void * key, size_t key_size);

/**
 * remove the least recently used item
 *
 * @todo we can optimise this by finding the n lru items, where n = required_space / average_length
 */
void ltd_lru_remove_lru_item(ltd_lru_t * cache);


#ifdef __cplusplus
} /*extern "C"*/
#endif
