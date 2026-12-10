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
#include "sinxos/gui/core/misc/cache/sinxos-cache-private.h"


uint32_t sinxos_cache_entry_get_size(const uint32_t node_size);

int32_t  sinxos_cache_entry_get_ref(sinxos_cache_entry_t * entry);

uint32_t sinxos_cache_entry_get_node_size(sinxos_cache_entry_t * entry);

bool sinxos_cache_entry_is_invalid(sinxos_cache_entry_t * entry);

void*  sinxos_cache_entry_get_data(sinxos_cache_entry_t * entry);

const sinxos_cache_t* sinxos_cache_entry_get_cache(const sinxos_cache_entry_t * entry);

sinxos_cache_entry_t* sinxos_cache_entry_get_entry(void * data, const uint32_t node_size);

sinxos_cache_entry_t* sinxos_cache_entry_alloc(const uint32_t node_size, const sinxos_cache_t * cache);

void sinxos_cache_entry_init(sinxos_cache_entry_t * entry, const sinxos_cache_t * cache, const uint32_t node_size);

void sinxos_cache_entry_delete(sinxos_cache_entry_t * entry);


#ifdef __cplusplus
} /*extern "C"*/
#endif
