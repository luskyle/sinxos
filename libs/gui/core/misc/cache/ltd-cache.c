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

#include "sinxos/gui/core/misc/cache/ltd-cache.h"
#include "sinxos/assert.h"
#include "sinxos/gui/core/misc/cache/ltd-cache-entry-private.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/log/ltd-log.h"

static void cache_drop_internal_no_lock(ltd_cache_t * cache, const void * key, void * user_data);

ltd_cache_t * ltd_cache_create(const ltd_cache_class_t * cache_class, size_t node_size, size_t max_size, ltd_cache_ops_t ops)
{
    ltd_cache_t * cache = cache_class->alloc_cb();
    assert(cache);

    cache->clz = cache_class;
    cache->node_size = node_size;
    cache->max_size = max_size;
    cache->size = 0;
    cache->ops = ops;

    if(cache->clz->init_cb(cache) == false) {
        LTD_LOG_ERROR("Cache init failed");
        free(cache);
        return NULL;
    }

    return cache;
}

void ltd_cache_destroy(ltd_cache_t * cache, void * user_data)
{
    assert(cache);

    cache->clz->destroy_cb(cache, user_data);
    free(cache);
}

ltd_cache_entry_t * ltd_cache_acquire(ltd_cache_t * cache, const void * key, void * user_data)
{
    assert(cache);
    assert(key);

    ltd_cache_entry_t * entry = cache->clz->get_cb(cache, key, user_data);
    if(entry != NULL) {
        ltd_cache_entry_acquire_data(entry);
    }
    return entry;
}
void ltd_cache_release(ltd_cache_t * cache, ltd_cache_entry_t * entry, void * user_data)
{
    assert(entry);

    ltd_cache_entry_release_data(entry, user_data);

    if(ltd_cache_entry_get_ref(entry) == 0 && ltd_cache_entry_is_invalid(entry)) {
        cache->ops.free_cb(ltd_cache_entry_get_data(entry), user_data);
        ltd_cache_entry_delete(entry);
    }
}
ltd_cache_entry_t * ltd_cache_add(ltd_cache_t * cache, const void * key, void * user_data)
{
    assert(cache);
    assert(key);

    ltd_cache_entry_t * entry = cache->clz->add_cb(cache, key, user_data);
    if(entry != NULL) {
        ltd_cache_entry_acquire_data(entry);
    }
    return entry;
}
ltd_cache_entry_t * ltd_cache_acquire_or_create(ltd_cache_t * cache, const void * key, void * user_data)
{
    assert(cache);
    assert(key);

    ltd_cache_entry_t * entry = cache->clz->get_cb(cache, key, user_data);
    if(entry != NULL) {
        ltd_cache_entry_acquire_data(entry);
        return entry;
    }
    entry = cache->clz->add_cb(cache, key, user_data);
    if(entry == NULL) {
        return NULL;
    }
    bool create_res = cache->ops.create_cb(ltd_cache_entry_get_data(entry), user_data);
    if(create_res == false) {
        cache->clz->remove_cb(cache, entry, user_data);
        ltd_cache_entry_delete(entry);
        entry = NULL;
    }
    else {
        ltd_cache_entry_acquire_data(entry);
    }
    return entry;
}
void ltd_cache_drop(ltd_cache_t * cache, const void * key, void * user_data)
{
    assert(cache);
    assert(key);

    cache_drop_internal_no_lock(cache, key, user_data);
}
void ltd_cache_drop_all(ltd_cache_t * cache, void * user_data)
{
    assert(cache);

    cache->clz->drop_all_cb(cache, user_data);
}

void ltd_cache_set_max_size(ltd_cache_t * cache, size_t max_size, void * user_data)
{
    cache->max_size = max_size;
}
size_t ltd_cache_get_max_size(ltd_cache_t * cache, void * user_data)
{
    return cache->max_size;
}
size_t ltd_cache_get_size(ltd_cache_t * cache, void * user_data)
{
    return cache->size;
}
size_t ltd_cache_get_free_size(ltd_cache_t * cache, void * user_data)
{
    return cache->max_size - cache->size;
}
void ltd_cache_set_compare_cb(ltd_cache_t * cache, ltd_cache_compare_cb_t compare_cb, void * user_data)
{
    cache->ops.compare_cb = compare_cb;
}
void ltd_cache_set_create_cb(ltd_cache_t * cache, ltd_cache_create_cb_t alloc_cb, void * user_data)
{
    cache->ops.create_cb = alloc_cb;
}
void ltd_cache_set_free_cb(ltd_cache_t * cache, ltd_cache_free_cb_t free_cb, void * user_data)
{
    cache->ops.free_cb = free_cb;
}
/**********************
 *   STATIC FUNCTIONS
 **********************/
static void cache_drop_internal_no_lock(ltd_cache_t * cache, const void * key, void * user_data)
{
    ltd_cache_entry_t * entry = cache->clz->get_cb(cache, key, user_data);
    if(entry == NULL) {
        return;
    }

    if(ltd_cache_entry_get_ref(entry) == 0) {
        cache->clz->remove_cb(cache, entry, user_data);
        cache->ops.free_cb(ltd_cache_entry_get_data(entry), user_data);
        ltd_cache_entry_delete(entry);
    }
    else {
        ltd_cache_entry_set_invalid(entry, true);
        cache->clz->remove_cb(cache, entry, user_data);
    }
}
