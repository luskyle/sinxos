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
#include "sinxos/stdint.h"
#include "sinxos/stddef.h"
#include "sinxos/gui/core/misc/sinxos-gui-types.h"


typedef enum {
    SINXOS_LRU_OK = 0,
    SINXOS_LRU_MISSING_CACHE,
    SINXOS_LRU_MISSING_KEY,
    SINXOS_LRU_MISSING_VALUE,
    SINXOS_LRU_LOCK_ERROR,
    SINXOS_LRU_VALUE_TOO_LARGE
} sinxos_lru_res_t;

typedef void (*sinxos_lru_free_cb_t)(void * v);

typedef struct _sinxos_lru_item_t sinxos_lru_item_t;

typedef struct sinxos_lru_t {
    sinxos_lru_item_t ** items;
    uint64_t access_count;
    size_t free_memory;
    size_t total_memory;
    size_t average_item_length;
    size_t hash_table_size;
    uint32_t seed;
    sinxos_lru_free_cb_t value_free;
    sinxos_lru_free_cb_t key_free;
    sinxos_lru_item_t * free_items;
} sinxos_lru_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

sinxos_lru_t * sinxos_lru_create(size_t cache_size, size_t average_length, sinxos_lru_free_cb_t value_free, sinxos_lru_free_cb_t key_free);

void sinxos_lru_delete(sinxos_lru_t * cache);

sinxos_lru_res_t sinxos_lru_set(sinxos_lru_t * cache, const void * key, size_t key_length, void * value, size_t value_length);

sinxos_lru_res_t sinxos_lru_get(sinxos_lru_t * cache, const void * key, size_t key_size, void ** value);

sinxos_lru_res_t sinxos_lru_remove(sinxos_lru_t * cache, const void * key, size_t key_size);

/**
 * remove the least recently used item
 *
 * @todo we can optimise this by finding the n lru items, where n = required_space / average_length
 */
void sinxos_lru_remove_lru_item(sinxos_lru_t * cache);


#ifdef __cplusplus
} /*extern "C"*/
#endif
