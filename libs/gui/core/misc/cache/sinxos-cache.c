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

#include "sinxos/gui/core/misc/cache/sinxos-cache.h"
#include "sinxos/assert.h"
#include "sinxos/gui/core/misc/cache/sinxos-cache-entry-private.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/log/sinxos-log.h"

static void cache_drop_internal_no_lock(sinxos_cache_t * cache, const void * key, void * user_data);

sinxos_cache_t * sinxos_cache_create(const sinxos_cache_class_t * cache_class, size_t node_size, size_t max_size, sinxos_cache_ops_t ops)
{
    sinxos_cache_t * cache = cache_class->alloc_cb();
    assert(cache);

    cache->clz = cache_class;
    cache->node_size = node_size;
    cache->max_size = max_size;
    cache->size = 0;
    cache->ops = ops;

    if(cache->clz->init_cb(cache) == false) {
        SINXOS_LOG_ERROR("Cache init failed");
        free(cache);
        return NULL;
    }

    return cache;
}

void sinxos_cache_destroy(sinxos_cache_t * cache, void * user_data)
{
    assert(cache);

    cache->clz->destroy_cb(cache, user_data);
    free(cache);
}

sinxos_cache_entry_t * sinxos_cache_acquire(sinxos_cache_t * cache, const void * key, void * user_data)
{
    assert(cache);
    assert(key);

    sinxos_cache_entry_t * entry = cache->clz->get_cb(cache, key, user_data);
    if(entry != NULL) {
        sinxos_cache_entry_acquire_data(entry);
    }
    return entry;
}
void sinxos_cache_release(sinxos_cache_t * cache, sinxos_cache_entry_t * entry, void * user_data)
{
    assert(entry);

    sinxos_cache_entry_release_data(entry, user_data);

    if(sinxos_cache_entry_get_ref(entry) == 0 && sinxos_cache_entry_is_invalid(entry)) {
        cache->ops.free_cb(sinxos_cache_entry_get_data(entry), user_data);
        sinxos_cache_entry_delete(entry);
    }
}
sinxos_cache_entry_t * sinxos_cache_add(sinxos_cache_t * cache, const void * key, void * user_data)
{
    assert(cache);
    assert(key);

    sinxos_cache_entry_t * entry = cache->clz->add_cb(cache, key, user_data);
    if(entry != NULL) {
        sinxos_cache_entry_acquire_data(entry);
    }
    return entry;
}
sinxos_cache_entry_t * sinxos_cache_acquire_or_create(sinxos_cache_t * cache, const void * key, void * user_data)
{
    assert(cache);
    assert(key);

    sinxos_cache_entry_t * entry = cache->clz->get_cb(cache, key, user_data);
    if(entry != NULL) {
        sinxos_cache_entry_acquire_data(entry);
        return entry;
    }
    entry = cache->clz->add_cb(cache, key, user_data);
    if(entry == NULL) {
        return NULL;
    }
    bool create_res = cache->ops.create_cb(sinxos_cache_entry_get_data(entry), user_data);
    if(create_res == false) {
        cache->clz->remove_cb(cache, entry, user_data);
        sinxos_cache_entry_delete(entry);
        entry = NULL;
    }
    else {
        sinxos_cache_entry_acquire_data(entry);
    }
    return entry;
}
void sinxos_cache_drop(sinxos_cache_t * cache, const void * key, void * user_data)
{
    assert(cache);
    assert(key);

    cache_drop_internal_no_lock(cache, key, user_data);
}
void sinxos_cache_drop_all(sinxos_cache_t * cache, void * user_data)
{
    assert(cache);

    cache->clz->drop_all_cb(cache, user_data);
}

void sinxos_cache_set_max_size(sinxos_cache_t * cache, size_t max_size, void * user_data)
{
    cache->max_size = max_size;
}
size_t sinxos_cache_get_max_size(sinxos_cache_t * cache, void * user_data)
{
    return cache->max_size;
}
size_t sinxos_cache_get_size(sinxos_cache_t * cache, void * user_data)
{
    return cache->size;
}
size_t sinxos_cache_get_free_size(sinxos_cache_t * cache, void * user_data)
{
    return cache->max_size - cache->size;
}
void sinxos_cache_set_compare_cb(sinxos_cache_t * cache, sinxos_cache_compare_cb_t compare_cb, void * user_data)
{
    cache->ops.compare_cb = compare_cb;
}
void sinxos_cache_set_create_cb(sinxos_cache_t * cache, sinxos_cache_create_cb_t alloc_cb, void * user_data)
{
    cache->ops.create_cb = alloc_cb;
}
void sinxos_cache_set_free_cb(sinxos_cache_t * cache, sinxos_cache_free_cb_t free_cb, void * user_data)
{
    cache->ops.free_cb = free_cb;
}
/**********************
 *   STATIC FUNCTIONS
 **********************/
static void cache_drop_internal_no_lock(sinxos_cache_t * cache, const void * key, void * user_data)
{
    sinxos_cache_entry_t * entry = cache->clz->get_cb(cache, key, user_data);
    if(entry == NULL) {
        return;
    }

    if(sinxos_cache_entry_get_ref(entry) == 0) {
        cache->clz->remove_cb(cache, entry, user_data);
        cache->ops.free_cb(sinxos_cache_entry_get_data(entry), user_data);
        sinxos_cache_entry_delete(entry);
    }
    else {
        sinxos_cache_entry_set_invalid(entry, true);
        cache->clz->remove_cb(cache, entry, user_data);
    }
}
