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

#include "sinxos/gui/core/misc/cache/ltd-cache-lru-rb.h"
#include "sinxos/string.h"
#include "sinxos/ltd-ll.h"
#include "sinxos/gui/core/misc/ltd-rb.h"
#include "sinxos/log/ltd-log.h"

typedef uint32_t (get_data_size_cb_t)(const void * data);

struct _ltd_lru_rb_t {
    ltd_cache_t cache;

    ltd_rb_t rb;
    ltd_ll_t ll;

    get_data_size_cb_t * get_data_size_cb;
};

typedef struct _ltd_lru_rb_t ltd_lru_rb_t_;


static void * alloc_cb(void);
static bool init_cnt_cb(ltd_cache_t * cache);
static bool init_size_cb(ltd_cache_t * cache);
static void  destroy_cb(ltd_cache_t * cache, void * user_data);

static ltd_cache_entry_t * get_cb(ltd_cache_t * cache, const void * key, void * user_data);
static ltd_cache_entry_t * add_cb(ltd_cache_t * cache, const void * key, void * user_data);
static void remove_cb(ltd_cache_t * cache, ltd_cache_entry_t * entry, void * user_data);
static void drop_cb(ltd_cache_t * cache, const void * key, void * user_data);
static void drop_all_cb(ltd_cache_t * cache, void * user_data);

static void * alloc_new_node(ltd_lru_rb_t_ * lru, void * key, void * user_data);
inline static void ** get_lru_node(ltd_lru_rb_t_ * lru, ltd_rb_node_t * node);

static uint32_t cnt_get_data_size_cb(const void * data);
static uint32_t size_get_data_size_cb(const void * data);

/**********************
 *  GLOBAL VARIABLES
 **********************/
const ltd_cache_class_t ltd_cache_class_lru_rb_count = {
    .alloc_cb = alloc_cb,
    .init_cb = init_cnt_cb,
    .destroy_cb = destroy_cb,

    .get_cb = get_cb,
    .add_cb = add_cb,
    .remove_cb = remove_cb,
    .drop_cb = drop_cb,
    .drop_all_cb = drop_all_cb
};

const ltd_cache_class_t ltd_cache_class_lru_rb_size = {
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
static void * alloc_new_node(ltd_lru_rb_t_ * lru, void * key, void * user_data)
{
    assert(lru);
    assert(key);

    if(lru == NULL || key == NULL) {
        return NULL;
    }

    ltd_rb_node_t * node = ltd_rb_insert(&lru->rb, key);
    if(node == NULL)
        goto FAILED_HANDLER2;

    void * data = node->data;
    ltd_cache_entry_t * entry = ltd_cache_entry_get_entry(data, lru->cache.node_size);
    memcpy(data, key, lru->cache.node_size);

    void * lru_node = ltd_ll_ins_head(&lru->ll);
    if(lru_node == NULL)
        goto FAILED_HANDLER1;

    memcpy(lru_node, &node, sizeof(void *));
    memcpy(get_lru_node(lru, node), &lru_node, sizeof(void *));

    ltd_cache_entry_init(entry, &lru->cache, lru->cache.node_size);
    goto FAILED_HANDLER2;

FAILED_HANDLER1:
    ltd_rb_drop_node(&lru->rb, node);
    node = NULL;
FAILED_HANDLER2:
    return node;
}

inline static void ** get_lru_node(ltd_lru_rb_t_ * lru, ltd_rb_node_t * node)
{
    return (void **)((char *)node->data + lru->rb.size - sizeof(void *));
}

static void * alloc_cb(void)
{
    void * res = malloc(sizeof(ltd_lru_rb_t_));
    assert(res);
    if(res == NULL) {
        LTD_LOG_ERROR("malloc failed");
        return NULL;
    }

    memset(res, 0, sizeof(ltd_lru_rb_t_));
    return res;
}

static bool init_cnt_cb(ltd_cache_t * cache)
{
    ltd_lru_rb_t_ * lru = (ltd_lru_rb_t_ *)cache;

    assert(lru->cache.ops.compare_cb);
    assert(lru->cache.ops.free_cb);
    assert(lru->cache.node_size > 0);

    if(lru->cache.node_size <= 0 || lru->cache.max_size <= 0
       || lru->cache.ops.compare_cb == NULL || lru->cache.ops.free_cb == NULL) {
        return false;
    }

    /*add void* to store the ll node pointer*/
    if(!ltd_rb_init(&lru->rb, lru->cache.ops.compare_cb, ltd_cache_entry_get_size(lru->cache.node_size) + sizeof(void *))) {
        return NULL;
    }
    ltd_ll_init(&lru->ll, sizeof(void *));

    lru->get_data_size_cb = cnt_get_data_size_cb;

    return lru;
}

static bool init_size_cb(ltd_cache_t * cache)
{
    ltd_lru_rb_t_ * lru = (ltd_lru_rb_t_ *)cache;

    assert(lru->cache.ops.compare_cb);
    assert(lru->cache.ops.free_cb);
    assert(lru->cache.node_size > 0);

    if(lru->cache.node_size <= 0 || lru->cache.max_size <= 0
       || lru->cache.ops.compare_cb == NULL || lru->cache.ops.free_cb == NULL) {
        return false;
    }

    /*add void* to store the ll node pointer*/
    if(!ltd_rb_init(&lru->rb, lru->cache.ops.compare_cb, ltd_cache_entry_get_size(lru->cache.node_size) + sizeof(void *))) {
        return NULL;
    }
    ltd_ll_init(&lru->ll, sizeof(void *));

    lru->get_data_size_cb = size_get_data_size_cb;

    return lru;
}

static void destroy_cb(ltd_cache_t * cache, void * user_data)
{
    ltd_lru_rb_t_ * lru = (ltd_lru_rb_t_ *)cache;

    assert(lru);

    if(lru == NULL) {
        return;
    }

    cache->clz->drop_all_cb(cache, user_data);
}

static ltd_cache_entry_t * get_cb(ltd_cache_t * cache, const void * key, void * user_data)
{
    ltd_lru_rb_t_ * lru = (ltd_lru_rb_t_ *)cache;

    assert(lru);
    assert(key);

    if(lru == NULL || key == NULL) {
        return NULL;
    }

    /*try the first ll node first*/
    void * head = ltd_ll_get_head(&lru->ll);
    if(head) {
        ltd_rb_node_t * node = *(ltd_rb_node_t **)head;
        void * data = node->data;
        ltd_cache_entry_t * entry = ltd_cache_entry_get_entry(data, cache->node_size);
        if(lru->cache.ops.compare_cb(data, key) == 0) {
            return entry;
        }
    }

    ltd_rb_node_t * node = ltd_rb_find(&lru->rb, key);
    /*cache hit*/
    if(node) {
        void * lru_node = *get_lru_node(lru, node);
        head = ltd_ll_get_head(&lru->ll);
        ltd_ll_move_before(&lru->ll, lru_node, head);

        ltd_cache_entry_t * entry = ltd_cache_entry_get_entry(node->data, cache->node_size);
        return entry;
    }
    return NULL;
}

static ltd_cache_entry_t * add_cb(ltd_cache_t * cache, const void * key, void * user_data)
{
    ltd_lru_rb_t_ * lru = (ltd_lru_rb_t_ *)cache;

    assert(lru);
    assert(key);

    if(lru == NULL || key == NULL) {
        return NULL;
    }

    uint32_t data_size = lru->get_data_size_cb(key);
    if(data_size > lru->cache.max_size) {
        LTD_LOG_ERROR("data size (%" PRIu32 ") is larger than max size (%" PRIu32 ")", data_size,
                     (uint32_t)lru->cache.max_size);
        return NULL;
    }

    void * tail = ltd_ll_get_tail(&lru->ll);
    void * curr = tail;
    while(cache->size + data_size > lru->cache.max_size) {
        if(curr == NULL) {
            LTD_LOG_ERROR("failed to drop cache");
            return NULL;
        }

        ltd_rb_node_t * tail_node = *(ltd_rb_node_t **)curr;
        void * search_key = tail_node->data;
        ltd_cache_entry_t * entry = ltd_cache_entry_get_entry(search_key, cache->node_size);
        if(ltd_cache_entry_get_ref(entry) == 0) {
            cache->clz->drop_cb(cache, search_key, user_data);
            curr = ltd_ll_get_tail(&lru->ll);
            continue;
        }

        curr = ltd_ll_get_prev(&lru->ll, curr);
    }

    /*cache miss*/
    ltd_rb_node_t * new_node = alloc_new_node(lru, (void *)key, user_data);
    if(new_node == NULL) {
        return NULL;
    }

    ltd_cache_entry_t * entry = ltd_cache_entry_get_entry(new_node->data, cache->node_size);

    cache->size += data_size;

    return entry;
}

static void remove_cb(ltd_cache_t * cache, ltd_cache_entry_t * entry, void * user_data)
{
    ltd_lru_rb_t_ * lru = (ltd_lru_rb_t_ *)cache;

    assert(lru);
    assert(entry);

    if(lru == NULL || entry == NULL) {
        return;
    }

    void * data = ltd_cache_entry_get_data(entry);
    ltd_rb_node_t * node = ltd_rb_find(&lru->rb, data);
    if(node == NULL) {
        return;
    }

    void * lru_node = *get_lru_node(lru, node);
    ltd_rb_remove_node(&lru->rb, node);
    ltd_ll_remove(&lru->ll, lru_node);
    free(lru_node);

    cache->size -= lru->get_data_size_cb(data);
}

static void drop_cb(ltd_cache_t * cache, const void * key, void * user_data)
{
    ltd_lru_rb_t_ * lru = (ltd_lru_rb_t_ *)cache;

    assert(lru);
    assert(key);

    if(lru == NULL || key == NULL) {
        return;
    }

    ltd_rb_node_t * node = ltd_rb_find(&lru->rb, key);
    if(node == NULL) {
        return;
    }

    void * data = node->data;

    lru->cache.ops.free_cb(data, user_data);
    cache->size -= lru->get_data_size_cb(data);

    ltd_cache_entry_t * entry = ltd_cache_entry_get_entry(data, cache->node_size);
    void * lru_node = *get_lru_node(lru, node);

    ltd_rb_remove_node(&lru->rb, node);
    ltd_cache_entry_delete(entry);

    ltd_ll_remove(&lru->ll, lru_node);
    free(lru_node);
}

static void drop_all_cb(ltd_cache_t * cache, void * user_data)
{
    ltd_lru_rb_t_ * lru = (ltd_lru_rb_t_ *)cache;

    assert(lru);

    if(lru == NULL) {
        return;
    }

    uint32_t used_cnt = 0;
    ltd_rb_node_t ** node;
    LTD_LL_READ(&lru->ll, node) {
        /*free user handled data and do other clean up*/
        void * search_key = (*node)->data;
        ltd_cache_entry_t * entry = ltd_cache_entry_get_entry(search_key, cache->node_size);
        if(ltd_cache_entry_get_ref(entry) == 0) {
            lru->cache.ops.free_cb(search_key, user_data);
        }
        else {
            LTD_LOG_WARN("entry (%p) is still referenced (%" PRIu32 ")", entry, ltd_cache_entry_get_ref(entry));
            used_cnt++;
        }
    }
    if(used_cnt > 0) {
        LTD_LOG_WARN("%" PRIu32 " entries are still referenced", used_cnt);
    }

    ltd_rb_destroy(&lru->rb);
    ltd_ll_clear(&lru->ll);

    cache->size = 0;
}

static uint32_t cnt_get_data_size_cb(const void * data)
{
    return 1;
}

static uint32_t size_get_data_size_cb(const void * data)
{
    ltd_cache_slot_size_t * slot = (ltd_cache_slot_size_t *)data;
    return slot->size;
}
