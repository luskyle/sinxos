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

#include "sinxos/gui/core/misc/cache/sinxos-cache-entry-private.h"
#include "sinxos/assert.h"
#include "sinxos/gui/core/misc/cache/sinxos-cache.h"
#include "sinxos/gui/core/misc/cache/sinxos-cache-private.h"
#include "sinxos/gui/core/misc/cache/sinxos-cache-entry.h"
#include "sinxos/log/sinxos-log.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"

struct _sinxos_cache_entry_t {
    const sinxos_cache_t * cache;
    int32_t ref_cnt;
    uint32_t node_size;

    bool is_invalid;
};


void sinxos_cache_entry_reset_ref(sinxos_cache_entry_t * entry)
{
    assert(entry);
    entry->ref_cnt = 0;
}
void sinxos_cache_entry_inc_ref(sinxos_cache_entry_t * entry)
{
    assert(entry);
    entry->ref_cnt++;
}
void sinxos_cache_entry_dec_ref(sinxos_cache_entry_t * entry)
{
    assert(entry);
    entry->ref_cnt--;
    if(entry->ref_cnt < 0) {
        SINXOS_LOG_WARN("ref_cnt(%" PRIu32 ") < 0", entry->ref_cnt);
        entry->ref_cnt = 0;
    }
}
int32_t sinxos_cache_entry_get_ref(sinxos_cache_entry_t * entry)
{
    assert(entry);
    return entry->ref_cnt;
}
uint32_t sinxos_cache_entry_get_node_size(sinxos_cache_entry_t * entry)
{
    return entry->node_size;
}
void sinxos_cache_entry_set_node_size(sinxos_cache_entry_t * entry, uint32_t node_size)
{
    assert(entry);
    entry->node_size = node_size;
}
void sinxos_cache_entry_set_invalid(sinxos_cache_entry_t * entry, bool is_invalid)
{
    assert(entry);
    entry->is_invalid = is_invalid;
}
bool sinxos_cache_entry_is_invalid(sinxos_cache_entry_t * entry)
{
    assert(entry);
    return entry->is_invalid;
}
void * sinxos_cache_entry_get_data(sinxos_cache_entry_t * entry)
{
    assert(entry);
    return (uint8_t *)entry - entry->node_size;
}
void * sinxos_cache_entry_acquire_data(sinxos_cache_entry_t * entry)
{
    assert(entry);

    sinxos_cache_entry_inc_ref(entry);
    return sinxos_cache_entry_get_data(entry);
}
void sinxos_cache_entry_release_data(sinxos_cache_entry_t * entry, void * user_data)
{
    assert(entry);
    if(sinxos_cache_entry_get_ref(entry) == 0) {
        SINXOS_LOG_ERROR("ref_cnt(%" PRIu32 ") == 0", entry->ref_cnt);
        return;
    }

    sinxos_cache_entry_dec_ref(entry);
}
sinxos_cache_entry_t * sinxos_cache_entry_get_entry(void * data, const uint32_t node_size)
{
    assert(data);
    return (sinxos_cache_entry_t *)((uint8_t *)data + node_size);
}
void sinxos_cache_entry_set_cache(sinxos_cache_entry_t * entry, const sinxos_cache_t * cache)
{
    assert(entry);
    entry->cache = cache;
}
const sinxos_cache_t * sinxos_cache_entry_get_cache(const sinxos_cache_entry_t * entry)
{
    assert(entry);
    return entry->cache;
}

uint32_t sinxos_cache_entry_get_size(const uint32_t node_size)
{
    return node_size + sizeof(sinxos_cache_entry_t);
}

sinxos_cache_entry_t * sinxos_cache_entry_alloc(const uint32_t node_size, const sinxos_cache_t * cache)
{
    void * res = calloc(1, sinxos_cache_entry_get_size(node_size));
    assert(res);
    
    if(res == NULL) {
        SINXOS_LOG_ERROR("malloc failed");
        return NULL;
    }
    sinxos_cache_entry_t * entry = (sinxos_cache_entry_t *)res;
    sinxos_cache_entry_init(entry, cache, node_size);
    return (sinxos_cache_entry_t *)((uint8_t *)entry + node_size);
}
void sinxos_cache_entry_init(sinxos_cache_entry_t * entry, const sinxos_cache_t * cache, const uint32_t node_size)
{
    assert(entry);
    assert(cache);

    entry->cache = cache;
    entry->node_size = node_size;
    entry->ref_cnt = 0;
    entry->is_invalid = false;
}
void sinxos_cache_entry_delete(sinxos_cache_entry_t * entry)
{
    assert(entry);

    void * data = sinxos_cache_entry_get_data(entry);
    free(data);
}
/**********************
 *   STATIC FUNCTIONS
 **********************/
