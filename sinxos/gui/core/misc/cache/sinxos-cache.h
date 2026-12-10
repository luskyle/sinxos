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


#include "sinxos/gui/core/misc/cache/sinxos-cache-entry.h"
#include "sinxos/gui/core/misc/cache/sinxos-cache-private.h"
#include "sinxos/gui/core/misc/cache/sinxos-cache-lru-rb.h"
#include "sinxos/gui/core/misc/cache/sinxos-image-cache.h"


sinxos_cache_t * sinxos_cache_create(const sinxos_cache_class_t * cache_class, size_t node_size, size_t max_size, sinxos_cache_ops_t ops);
void sinxos_cache_destroy(sinxos_cache_t * cache, void * user_data);

sinxos_cache_entry_t* sinxos_cache_acquire(sinxos_cache_t * cache, const void * key, void * user_data);
sinxos_cache_entry_t* sinxos_cache_acquire_or_create(sinxos_cache_t * cache, const void * key, void * user_data);
sinxos_cache_entry_t* sinxos_cache_add(sinxos_cache_t * cache, const void * key, void * user_data);

void sinxos_cache_release(sinxos_cache_t * cache, sinxos_cache_entry_t * entry, void * user_data);
void sinxos_cache_drop(sinxos_cache_t * cache, const void * key, void * user_data);
void sinxos_cache_drop_all(sinxos_cache_t * cache, void * user_data);

void sinxos_cache_set_max_size(sinxos_cache_t * cache, size_t max_size, void * user_data);
size_t sinxos_cache_get_max_size(sinxos_cache_t * cache, void * user_data);
size_t sinxos_cache_get_size(sinxos_cache_t * cache, void * user_data);
size_t sinxos_cache_get_free_size(sinxos_cache_t * cache, void * user_data);

void sinxos_cache_set_compare_cb(sinxos_cache_t * cache, sinxos_cache_compare_cb_t compare_cb, void * user_data);
void sinxos_cache_set_create_cb(sinxos_cache_t * cache, sinxos_cache_create_cb_t alloc_cb, void * user_data);
void sinxos_cache_set_free_cb(sinxos_cache_t * cache, sinxos_cache_free_cb_t free_cb, void * user_data);


#ifdef __cplusplus
} /*extern "C"*/
#endif

