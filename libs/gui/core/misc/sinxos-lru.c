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

#include "sinxos/gui/core/misc/sinxos-lru.h"
#include "sinxos/assert.h"
#include "sinxos/math/math.h"
#include "sinxos/string.h"
#include "sinxos/log/sinxos-log.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/stdint.h"


struct _sinxos_lru_item_t {
    void * value;
    void * key;
    size_t value_length;
    size_t key_length;
    uint64_t access_count;
    struct _sinxos_lru_item_t * next;
};


/**
 * MurmurHash2
 * @author Austin Appleby
 * @see http://sites.google.com/site/murmurhash/
 */
static uint32_t sinxos_lru_hash(sinxos_lru_t * cache, const void * key, uint32_t key_length);

/** compare a key against an existing item's key */
static int sinxos_lru_cmp_keys(sinxos_lru_item_t * item, const void * key, uint32_t key_length);

/** remove an item and push it to the free items queue */
static void sinxos_lru_remove_item(sinxos_lru_t * cache, sinxos_lru_item_t * prev, sinxos_lru_item_t * item, uint32_t hash_index);

/** pop an existing item off the free queue, or create a new one */
static sinxos_lru_item_t * sinxos_lru_pop_or_create_item(sinxos_lru_t * cache);

/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/

/* error helpers */
#define error_for(conditions, error)  if(conditions) {return error;}
#define test_for_missing_cache()      error_for(!cache, SINXOS_LRU_MISSING_CACHE)
#define test_for_missing_key()        error_for(!key, SINXOS_LRU_MISSING_KEY)
#define test_for_missing_value()      error_for(!value || value_length == 0, SINXOS_LRU_MISSING_VALUE)
#define test_for_value_too_large()    error_for(value_length > cache->total_memory, SINXOS_LRU_VALUE_TOO_LARGE)

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

uint32_t sinxos_rand(uint32_t min, uint32_t max)
{
    uint32_t rand_seed = 0x1234ABCD;
    /*Algorithm "xor" from p. 4 of Marsaglia, "Xorshift RNGs"*/
    uint32_t x = rand_seed;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rand_seed = x;

    return (rand_seed % (max - min + 1)) + min;
}

sinxos_lru_t * sinxos_lru_create(size_t cache_size, size_t average_length, sinxos_lru_free_cb_t value_free, sinxos_lru_free_cb_t key_free)
{
    // create the cache
    sinxos_lru_t * cache = calloc(1, sizeof(sinxos_lru_t));
    if(!cache) {
        SINXOS_LOG_WARN("LRU Cache unable to create cache object");
        return NULL;
    }
    cache->hash_table_size = cache_size / average_length;
    cache->average_item_length = average_length;
    cache->free_memory = cache_size;
    cache->total_memory = cache_size;
    cache->seed = sinxos_rand(1, UINT32_MAX);
    cache->value_free = value_free ? value_free : free;
    cache->key_free = key_free ? key_free : free;

    // size the hash table to a guestimate of the number of slots required (assuming a perfect hash)
    cache->items = calloc(1, sizeof(sinxos_lru_item_t *) * cache->hash_table_size);
    if(!cache->items) {
        SINXOS_LOG_WARN("LRU Cache unable to create cache hash table");
        free(cache);
        return NULL;
    }
    return cache;
}

void sinxos_lru_delete(sinxos_lru_t * cache)
{
    assert(cache);

    // free each of the cached items, and the hash table
    sinxos_lru_item_t * item = NULL, * next = NULL;
    uint32_t i = 0;
    if(cache->items) {
        for(; i < cache->hash_table_size; i++) {
            item = cache->items[i];
            while(item) {
                next = (sinxos_lru_item_t *) item->next;
                cache->value_free(item->value);
                cache->key_free(item->key);
                cache->free_memory += item->value_length;
                free(item);
                item = next;
            }
        }
        free(cache->items);
    }

    if(cache->free_items) {
        item = cache->free_items;
        while(item) {
            next = (sinxos_lru_item_t *) item->next;
            free(item);
            item = next;
        }
    }

    // free the cache
    free(cache);
}

sinxos_lru_res_t sinxos_lru_set(sinxos_lru_t * cache, const void * key, size_t key_length, void * value, size_t value_length)
{
    test_for_missing_cache();
    test_for_missing_key();
    test_for_missing_value();
    test_for_value_too_large();

    // see if the key already exists
    uint32_t hash_index = sinxos_lru_hash(cache, key, key_length);
    int required = 0;
    sinxos_lru_item_t * item = NULL, * prev = NULL;
    item = cache->items[hash_index];

    while(item && sinxos_lru_cmp_keys(item, key, key_length)) {
        prev = item;
        item = (sinxos_lru_item_t *) item->next;
    }

    if(item) {
        // update the value and value_lengths
        required = (int)(value_length - item->value_length);
        cache->value_free(item->value);
        item->value = value;
        item->value_length = value_length;

    }
    else {
        // insert a new item
        item = sinxos_lru_pop_or_create_item(cache);
        item->value = value;
        item->key = malloc(key_length);
        memcpy(item->key, key, key_length);
        item->value_length = value_length;
        item->key_length = key_length;
        required = (int) value_length;

        if(prev)
            prev->next = item;
        else
            cache->items[hash_index] = item;
    }
    item->access_count = ++cache->access_count;

    // remove as many items as necessary to free enough space
    if(required > 0 && (size_t) required > cache->free_memory) {
        while(cache->free_memory < (size_t) required)
            sinxos_lru_remove_lru_item(cache);
    }
    cache->free_memory -= required;
    return SINXOS_LRU_OK;
}

sinxos_lru_res_t sinxos_lru_get(sinxos_lru_t * cache, const void * key, size_t key_size, void ** value)
{
    test_for_missing_cache();
    test_for_missing_key();

    // loop until we find the item, or hit the end of a chain
    uint32_t hash_index = sinxos_lru_hash(cache, key, key_size);
    sinxos_lru_item_t * item = cache->items[hash_index];

    while(item && sinxos_lru_cmp_keys(item, key, key_size))
        item = (sinxos_lru_item_t *) item->next;

    if(item) {
        *value = item->value;
        item->access_count = ++cache->access_count;
    }
    else {
        *value = NULL;
    }

    return SINXOS_LRU_OK;
}

sinxos_lru_res_t sinxos_lru_remove(sinxos_lru_t * cache, const void * key, size_t key_size)
{
    test_for_missing_cache();
    test_for_missing_key();

    // loop until we find the item, or hit the end of a chain
    sinxos_lru_item_t * item = NULL, * prev = NULL;
    uint32_t hash_index = sinxos_lru_hash(cache, key, key_size);
    item = cache->items[hash_index];

    while(item && sinxos_lru_cmp_keys(item, key, key_size)) {
        prev = item;
        item = (sinxos_lru_item_t *) item->next;
    }

    if(item) {
        sinxos_lru_remove_item(cache, prev, item, hash_index);
    }

    return SINXOS_LRU_OK;
}

void sinxos_lru_remove_lru_item(sinxos_lru_t * cache)
{
    sinxos_lru_item_t * min_item = NULL, * min_prev = NULL;
    sinxos_lru_item_t * item = NULL, * prev = NULL;
    uint32_t i = 0, min_index = -1;
    uint64_t min_access_count = -1;

    for(; i < cache->hash_table_size; i++) {
        item = cache->items[i];
        prev = NULL;

        while(item) {
            if(item->access_count < min_access_count || (int64_t) min_access_count == -1) {
                min_access_count = item->access_count;
                min_item = item;
                min_prev = prev;
                min_index = i;
            }
            prev = item;
            item = item->next;
        }
    }

    if(min_item) {
        sinxos_lru_remove_item(cache, min_prev, min_item, min_index);
    }
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static uint32_t sinxos_lru_hash(sinxos_lru_t * cache, const void * key, uint32_t key_length)
{
    uint32_t m = 0x5bd1e995;
    uint32_t r = 24;
    uint32_t h = cache->seed ^ key_length;
    char * data = (char *) key;

    while(key_length >= 4) {
        uint32_t k = *(uint32_t *) data;
        k *= m;
        k ^= k >> r;
        k *= m;
        h *= m;
        h ^= k;
        data += 4;
        key_length -= 4;
    }

    if(key_length >= 3) {
        h ^= data[2] << 16;
    }
    if(key_length >= 2) {
        h ^= data[1] << 8;
    }
    if(key_length >= 1) {
        h ^= data[0];
        h *= m;
    }

    h ^= h >> 13;
    h *= m;
    h ^= h >> 15;
    return h % cache->hash_table_size;
}

static int sinxos_lru_cmp_keys(sinxos_lru_item_t * item, const void * key, uint32_t key_length)
{
    if(key_length != item->key_length) {
        return 1;
    }
    else {
        return memcmp(key, item->key, key_length);
    }
}

static void sinxos_lru_remove_item(sinxos_lru_t * cache, sinxos_lru_item_t * prev, sinxos_lru_item_t * item, uint32_t hash_index)
{
    if(prev) {
        prev->next = item->next;
    }
    else {
        cache->items[hash_index] = (sinxos_lru_item_t *) item->next;
    }

    // free memory and update the free memory counter
    cache->free_memory += item->value_length;
    cache->value_free(item->value);
    cache->key_free(item->key);

    // push the item to the free items queue
    memset(item, 0, sizeof(sinxos_lru_item_t));
    item->next = cache->free_items;
    cache->free_items = item;
}

static sinxos_lru_item_t * sinxos_lru_pop_or_create_item(sinxos_lru_t * cache)
{
    sinxos_lru_item_t * item = NULL;

    if(cache->free_items) {
        item = cache->free_items;
        cache->free_items = item->next;
        memset(item, 0, sizeof(sinxos_lru_item_t));
    }
    else {
        item = calloc(1, sizeof(sinxos_lru_item_t));
    }

    return item;
}
