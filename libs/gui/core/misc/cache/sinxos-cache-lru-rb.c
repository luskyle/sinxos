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

#include "sinxos/gui/core/misc/cache/sinxos-cache-lru-rb.h"
#include "sinxos/string.h"
#include "sinxos/sinxos-ll.h"
#include "sinxos/gui/core/misc/sinxos-rb.h"
#include "sinxos/log/sinxos-log.h"

typedef uint32_t (get_data_size_cb_t)(const void * data);

struct _sinxos_lru_rb_t {
    sinxos_cache_t cache;

    sinxos_rb_t rb;
    sinxos_ll_t ll;

    get_data_size_cb_t * get_data_size_cb;
};

typedef struct _sinxos_lru_rb_t sinxos_lru_rb_t_;


static void * alloc_cb(void);
static bool init_cnt_cb(sinxos_cache_t * cache);
static bool init_size_cb(sinxos_cache_t * cache);
static void  destroy_cb(sinxos_cache_t * cache, void * user_data);

static sinxos_cache_entry_t * get_cb(sinxos_cache_t * cache, const void * key, void * user_data);
static sinxos_cache_entry_t * add_cb(sinxos_cache_t * cache, const void * key, void * user_data);
static void remove_cb(sinxos_cache_t * cache, sinxos_cache_entry_t * entry, void * user_data);
static void drop_cb(sinxos_cache_t * cache, const void * key, void * user_data);
static void drop_all_cb(sinxos_cache_t * cache, void * user_data);

static void * alloc_new_node(sinxos_lru_rb_t_ * lru, void * key, void * user_data);
inline static void ** get_lru_node(sinxos_lru_rb_t_ * lru, sinxos_rb_node_t * node);

static uint32_t cnt_get_data_size_cb(const void * data);
static uint32_t size_get_data_size_cb(const void * data);

/**********************
 *  GLOBAL VARIABLES
 **********************/
const sinxos_cache_class_t sinxos_cache_class_lru_rb_count = {
    .alloc_cb = alloc_cb,
    .init_cb = init_cnt_cb,
    .destroy_cb = destroy_cb,

    .get_cb = get_cb,
    .add_cb = add_cb,
    .remove_cb = remove_cb,
    .drop_cb = drop_cb,
    .drop_all_cb = drop_all_cb
};

const sinxos_cache_class_t sinxos_cache_class_lru_rb_size = {
    .alloc_cb = alloc_cb,
    .init_cb = init_size_cb,
    .destroy_cb = destroy_cb,

    .get_cb = get_cb,
    .add_cb = add_cb,
    .remove_cb = remove_cb,
    .drop_cb = drop_cb,
    .drop_all_cb = drop_all_cb
};
/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

/**********************
 *   STATIC FUNCTIONS
 **********************/
static void * alloc_new_node(sinxos_lru_rb_t_ * lru, void * key, void * user_data)
{
    assert(lru);
    assert(key);

    if(lru == NULL || key == NULL) {
        return NULL;
    }

    sinxos_rb_node_t * node = sinxos_rb_insert(&lru->rb, key);
    if(node == NULL)
        goto FAILED_HANDLER2;

    void * data = node->data;
    sinxos_cache_entry_t * entry = sinxos_cache_entry_get_entry(data, lru->cache.node_size);
    memcpy(data, key, lru->cache.node_size);

    void * lru_node = sinxos_ll_ins_head(&lru->ll);
    if(lru_node == NULL)
        goto FAILED_HANDLER1;

    memcpy(lru_node, &node, sizeof(void *));
    memcpy(get_lru_node(lru, node), &lru_node, sizeof(void *));

    sinxos_cache_entry_init(entry, &lru->cache, lru->cache.node_size);
    goto FAILED_HANDLER2;

FAILED_HANDLER1:
    sinxos_rb_drop_node(&lru->rb, node);
    node = NULL;
FAILED_HANDLER2:
    return node;
}

inline static void ** get_lru_node(sinxos_lru_rb_t_ * lru, sinxos_rb_node_t * node)
{
    return (void **)((char *)node->data + lru->rb.size - sizeof(void *));
}

static void * alloc_cb(void)
{
    void * res = malloc(sizeof(sinxos_lru_rb_t_));
    assert(res);
    if(res == NULL) {
        SINXOS_LOG_ERROR("malloc failed");
        return NULL;
    }

    memset(res, 0, sizeof(sinxos_lru_rb_t_));
    return res;
}

static bool init_cnt_cb(sinxos_cache_t * cache)
{
    sinxos_lru_rb_t_ * lru = (sinxos_lru_rb_t_ *)cache;

    assert(lru->cache.ops.compare_cb);
    assert(lru->cache.ops.free_cb);
    assert(lru->cache.node_size > 0);

    if(lru->cache.node_size <= 0 || lru->cache.max_size <= 0
       || lru->cache.ops.compare_cb == NULL || lru->cache.ops.free_cb == NULL) {
        return false;
    }

    /*add void* to store the ll node pointer*/
    if(!sinxos_rb_init(&lru->rb, lru->cache.ops.compare_cb, sinxos_cache_entry_get_size(lru->cache.node_size) + sizeof(void *))) {
        return NULL;
    }
    sinxos_ll_init(&lru->ll, sizeof(void *));

    lru->get_data_size_cb = cnt_get_data_size_cb;

    return lru;
}

static bool init_size_cb(sinxos_cache_t * cache)
{
    sinxos_lru_rb_t_ * lru = (sinxos_lru_rb_t_ *)cache;

    assert(lru->cache.ops.compare_cb);
    assert(lru->cache.ops.free_cb);
    assert(lru->cache.node_size > 0);

    if(lru->cache.node_size <= 0 || lru->cache.max_size <= 0
       || lru->cache.ops.compare_cb == NULL || lru->cache.ops.free_cb == NULL) {
        return false;
    }

    /*add void* to store the ll node pointer*/
    if(!sinxos_rb_init(&lru->rb, lru->cache.ops.compare_cb, sinxos_cache_entry_get_size(lru->cache.node_size) + sizeof(void *))) {
        return NULL;
    }
    sinxos_ll_init(&lru->ll, sizeof(void *));

    lru->get_data_size_cb = size_get_data_size_cb;

    return lru;
}

static void destroy_cb(sinxos_cache_t * cache, void * user_data)
{
    sinxos_lru_rb_t_ * lru = (sinxos_lru_rb_t_ *)cache;

    assert(lru);

    if(lru == NULL) {
        return;
    }

    cache->clz->drop_all_cb(cache, user_data);
}

static sinxos_cache_entry_t * get_cb(sinxos_cache_t * cache, const void * key, void * user_data)
{
    sinxos_lru_rb_t_ * lru = (sinxos_lru_rb_t_ *)cache;

    assert(lru);
    assert(key);

    if(lru == NULL || key == NULL) {
        return NULL;
    }

    /*try the first ll node first*/
    void * head = sinxos_ll_get_head(&lru->ll);
    if(head) {
        sinxos_rb_node_t * node = *(sinxos_rb_node_t **)head;
        void * data = node->data;
        sinxos_cache_entry_t * entry = sinxos_cache_entry_get_entry(data, cache->node_size);
        if(lru->cache.ops.compare_cb(data, key) == 0) {
            return entry;
        }
    }

    sinxos_rb_node_t * node = sinxos_rb_find(&lru->rb, key);
    /*cache hit*/
    if(node) {
        void * lru_node = *get_lru_node(lru, node);
        head = sinxos_ll_get_head(&lru->ll);
        sinxos_ll_move_before(&lru->ll, lru_node, head);

        sinxos_cache_entry_t * entry = sinxos_cache_entry_get_entry(node->data, cache->node_size);
        return entry;
    }
    return NULL;
}

static sinxos_cache_entry_t * add_cb(sinxos_cache_t * cache, const void * key, void * user_data)
{
    sinxos_lru_rb_t_ * lru = (sinxos_lru_rb_t_ *)cache;

    assert(lru);
    assert(key);

    if(lru == NULL || key == NULL) {
        return NULL;
    }

    uint32_t data_size = lru->get_data_size_cb(key);
    if(data_size > lru->cache.max_size) {
        SINXOS_LOG_ERROR("data size (%" PRIu32 ") is larger than max size (%" PRIu32 ")", data_size,
                     (uint32_t)lru->cache.max_size);
        return NULL;
    }

    void * tail = sinxos_ll_get_tail(&lru->ll);
    void * curr = tail;
    while(cache->size + data_size > lru->cache.max_size) {
        if(curr == NULL) {
            SINXOS_LOG_ERROR("failed to drop cache");
            return NULL;
        }

        sinxos_rb_node_t * tail_node = *(sinxos_rb_node_t **)curr;
        void * search_key = tail_node->data;
        sinxos_cache_entry_t * entry = sinxos_cache_entry_get_entry(search_key, cache->node_size);
        if(sinxos_cache_entry_get_ref(entry) == 0) {
            cache->clz->drop_cb(cache, search_key, user_data);
            curr = sinxos_ll_get_tail(&lru->ll);
            continue;
        }

        curr = sinxos_ll_get_prev(&lru->ll, curr);
    }

    /*cache miss*/
    sinxos_rb_node_t * new_node = alloc_new_node(lru, (void *)key, user_data);
    if(new_node == NULL) {
        return NULL;
    }

    sinxos_cache_entry_t * entry = sinxos_cache_entry_get_entry(new_node->data, cache->node_size);

    cache->size += data_size;

    return entry;
}

static void remove_cb(sinxos_cache_t * cache, sinxos_cache_entry_t * entry, void * user_data)
{
    sinxos_lru_rb_t_ * lru = (sinxos_lru_rb_t_ *)cache;

    assert(lru);
    assert(entry);

    if(lru == NULL || entry == NULL) {
        return;
    }

    void * data = sinxos_cache_entry_get_data(entry);
    sinxos_rb_node_t * node = sinxos_rb_find(&lru->rb, data);
    if(node == NULL) {
        return;
    }

    void * lru_node = *get_lru_node(lru, node);
    sinxos_rb_remove_node(&lru->rb, node);
    sinxos_ll_remove(&lru->ll, lru_node);
    free(lru_node);

    cache->size -= lru->get_data_size_cb(data);
}

static void drop_cb(sinxos_cache_t * cache, const void * key, void * user_data)
{
    sinxos_lru_rb_t_ * lru = (sinxos_lru_rb_t_ *)cache;

    assert(lru);
    assert(key);

    if(lru == NULL || key == NULL) {
        return;
    }

    sinxos_rb_node_t * node = sinxos_rb_find(&lru->rb, key);
    if(node == NULL) {
        return;
    }

    void * data = node->data;

    lru->cache.ops.free_cb(data, user_data);
    cache->size -= lru->get_data_size_cb(data);

    sinxos_cache_entry_t * entry = sinxos_cache_entry_get_entry(data, cache->node_size);
    void * lru_node = *get_lru_node(lru, node);

    sinxos_rb_remove_node(&lru->rb, node);
    sinxos_cache_entry_delete(entry);

    sinxos_ll_remove(&lru->ll, lru_node);
    free(lru_node);
}

static void drop_all_cb(sinxos_cache_t * cache, void * user_data)
{
    sinxos_lru_rb_t_ * lru = (sinxos_lru_rb_t_ *)cache;

    assert(lru);

    if(lru == NULL) {
        return;
    }

    uint32_t used_cnt = 0;
    sinxos_rb_node_t ** node;
    SINXOS_LL_READ(&lru->ll, node) {
        /*free user handled data and do other clean up*/
        void * search_key = (*node)->data;
        sinxos_cache_entry_t * entry = sinxos_cache_entry_get_entry(search_key, cache->node_size);
        if(sinxos_cache_entry_get_ref(entry) == 0) {
            lru->cache.ops.free_cb(search_key, user_data);
        }
        else {
            SINXOS_LOG_WARN("entry (%p) is still referenced (%" PRIu32 ")", entry, sinxos_cache_entry_get_ref(entry));
            used_cnt++;
        }
    }
    if(used_cnt > 0) {
        SINXOS_LOG_WARN("%" PRIu32 " entries are still referenced", used_cnt);
    }

    sinxos_rb_destroy(&lru->rb);
    sinxos_ll_clear(&lru->ll);

    cache->size = 0;
}

static uint32_t cnt_get_data_size_cb(const void * data)
{
    return 1;
}

static uint32_t size_get_data_size_cb(const void * data)
{
    sinxos_cache_slot_size_t * slot = (sinxos_cache_slot_size_t *)data;
    return slot->size;
}
