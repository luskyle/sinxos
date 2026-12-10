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

#include "sinxos/gui/controls/sinxos-fragment.h"

#ifdef CONFIG_USE_FRAGMENT

#include "sinxos/sinxos-ll.h"
#include "sinxos/string.h"

typedef struct _sinxos_fragment_stack_item_t {
    sinxos_fragment_managed_states_t * states;
} sinxos_fragment_stack_item_t;

struct _sinxos_fragment_manager_t {
    sinxos_fragment_t * parent;
    /**
     * Linked list to store attached fragments
     */
    sinxos_ll_t attached;
    /**
     * Linked list to store fragments in stack
     */
    sinxos_ll_t stack;
};

/**********************
 *  STATIC PROTOTYPES
 **********************/

static void item_create_obj(sinxos_fragment_managed_states_t * item);

static void item_delete_obj(sinxos_fragment_managed_states_t * item);

static void item_delete_fragment(sinxos_fragment_managed_states_t * item);

static sinxos_fragment_managed_states_t * fragment_attach(sinxos_fragment_manager_t * manager, sinxos_fragment_t * fragment, sinxos_obj_t * const * container);


sinxos_fragment_manager_t * sinxos_fragment_manager_create(sinxos_fragment_t * parent)
{
    sinxos_fragment_manager_t * instance = calloc(1, sizeof(sinxos_fragment_manager_t));
    instance->parent = parent;
    sinxos_ll_init(&instance->attached, sizeof(sinxos_fragment_managed_states_t));
    sinxos_ll_init(&instance->stack, sizeof(sinxos_fragment_stack_item_t));
    return instance;
}

void sinxos_fragment_manager_delete(sinxos_fragment_manager_t * manager)
{
    assert(manager);
    sinxos_fragment_managed_states_t * states;
    SINXOS_LL_READ_BACK(&manager->attached, states) {
        item_delete_obj(states);
        item_delete_fragment(states);
    }
    sinxos_ll_clear(&manager->attached);
    sinxos_ll_clear(&manager->stack);
    free(manager);
}

void sinxos_fragment_manager_create_obj(sinxos_fragment_manager_t * manager)
{
    assert(manager);
    sinxos_fragment_stack_item_t * top = sinxos_ll_get_tail(&manager->stack);
    sinxos_fragment_managed_states_t * states = NULL;
    SINXOS_LL_READ(&manager->attached, states) {
        if(states->in_stack && top->states != states) {
            /*Only create obj for top item in stack*/
            continue;
        }
        item_create_obj(states);
    }
}

void sinxos_fragment_manager_delete_obj(sinxos_fragment_manager_t * manager)
{
    assert(manager);
    sinxos_fragment_managed_states_t * states = NULL;
    SINXOS_LL_READ_BACK(&manager->attached, states) {
        item_delete_obj(states);
    }
}

void sinxos_fragment_manager_add(sinxos_fragment_manager_t * manager, sinxos_fragment_t * fragment, sinxos_obj_t * const * container)
{
    sinxos_fragment_managed_states_t * states = fragment_attach(manager, fragment, container);
    if(!manager->parent || manager->parent->managed->obj_created) {
        item_create_obj(states);
    }
}

void sinxos_fragment_manager_remove(sinxos_fragment_manager_t * manager, sinxos_fragment_t * fragment)
{
    assert(manager);
    assert(fragment);
    assert(fragment->managed);
    assert(fragment->managed->manager == manager);
    sinxos_fragment_managed_states_t * states = fragment->managed;
    sinxos_fragment_managed_states_t * prev = NULL;
    bool was_top = false;
    if(states->in_stack) {
        void * stack_top = sinxos_ll_get_tail(&manager->stack);
        sinxos_fragment_stack_item_t * item = NULL;
        SINXOS_LL_READ_BACK(&manager->stack, item) {
            if(item->states == states) {
                was_top = stack_top == item;
                void * stack_prev = sinxos_ll_get_prev(&manager->stack, item);
                if(!stack_prev) break;
                prev = ((sinxos_fragment_stack_item_t *) stack_prev)->states;
                break;
            }
        }
        if(item) {
            sinxos_ll_remove(&manager->stack, item);
            free(item);
        }
    }
    item_delete_obj(states);
    item_delete_fragment(states);
    sinxos_ll_remove(&manager->attached, states);
    free(states);
    if(prev && was_top) {
        item_create_obj(prev);
    }
}

void sinxos_fragment_manager_push(sinxos_fragment_manager_t * manager, sinxos_fragment_t * fragment, sinxos_obj_t * const * container)
{
    sinxos_fragment_stack_item_t * top = sinxos_ll_get_tail(&manager->stack);
    if(top != NULL) {
        item_delete_obj(top->states);
    }
    sinxos_fragment_managed_states_t * states = fragment_attach(manager, fragment, container);
    states->in_stack = true;
    /*Add fragment to the top of the stack*/
    sinxos_fragment_stack_item_t * item = sinxos_ll_ins_tail(&manager->stack);
    memset(item, 0, sizeof(sinxos_fragment_stack_item_t));
    item->states = states;
    item_create_obj(states);
}

bool sinxos_fragment_manager_pop(sinxos_fragment_manager_t * manager)
{
    sinxos_fragment_t * top = sinxos_fragment_manager_get_top(manager);
    if(top == NULL) return false;
    sinxos_fragment_manager_remove(manager, top);
    return true;
}

void sinxos_fragment_manager_replace(sinxos_fragment_manager_t * manager, sinxos_fragment_t * fragment,
                                 sinxos_obj_t * const * container)
{
    sinxos_fragment_t * top = sinxos_fragment_manager_find_by_container(manager, *container);
    if(top != NULL) {
        sinxos_fragment_manager_remove(manager, top);
    }
    sinxos_fragment_manager_add(manager, fragment, container);
}

bool sinxos_fragment_manager_send_event(sinxos_fragment_manager_t * manager, int code, void * userdata)
{
    assert(manager);
    sinxos_fragment_managed_states_t * p = NULL;
    SINXOS_LL_READ_BACK(&manager->attached, p) {
        if(!p->obj_created || p->destroying_obj) continue;
        sinxos_fragment_t * instance = p->instance;
        if(!instance) continue;
        if(sinxos_fragment_manager_send_event(instance->child_manager, code, userdata)) return true;
        if(p->cls->event_cb && p->cls->event_cb(instance, code, userdata)) return true;
    }
    return false;
}

size_t sinxos_fragment_manager_get_stack_size(sinxos_fragment_manager_t * manager)
{
    assert(manager);
    return sinxos_ll_get_len(&manager->stack);
}

sinxos_fragment_t * sinxos_fragment_manager_get_top(sinxos_fragment_manager_t * manager)
{
    assert(manager);
    sinxos_fragment_stack_item_t * top = sinxos_ll_get_tail(&manager->stack);
    if(!top)return NULL;
    return top->states->instance;
}

sinxos_fragment_t * sinxos_fragment_manager_find_by_container(sinxos_fragment_manager_t * manager, const sinxos_obj_t * container)
{
    assert(manager);
    sinxos_fragment_managed_states_t * states;
    SINXOS_LL_READ(&manager->attached, states) {
        if(*states->container == container) return states->instance;
    }
    return NULL;
}

sinxos_fragment_t * sinxos_fragment_manager_get_parent_fragment(sinxos_fragment_manager_t * manager)
{
    assert(manager);
    return manager->parent;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void item_create_obj(sinxos_fragment_managed_states_t * item)
{
    assert(item->instance);
    sinxos_fragment_create_obj(item->instance, item->container ? *item->container : NULL);
}

static void item_delete_obj(sinxos_fragment_managed_states_t * item)
{
    sinxos_fragment_delete_obj(item->instance);
}

/**
 * Detach, then destroy fragment
 * @param item fragment states
 */
static void item_delete_fragment(sinxos_fragment_managed_states_t * item)
{
    sinxos_fragment_t * instance = item->instance;
    if(instance->cls->detached_cb) {
        instance->cls->detached_cb(instance);
    }
    instance->managed = NULL;
    sinxos_fragment_delete(instance);
    item->instance = NULL;
}

static sinxos_fragment_managed_states_t * fragment_attach(sinxos_fragment_manager_t * manager, sinxos_fragment_t * fragment,
                                                      sinxos_obj_t * const * container)
{
    assert(manager);
    assert(fragment);
    assert(fragment->managed == NULL);
    sinxos_fragment_managed_states_t * states = sinxos_ll_ins_tail(&manager->attached);
    memset(states, 0, sizeof(sinxos_fragment_managed_states_t));
    states->cls = fragment->cls;
    states->manager = manager;
    states->container = container;
    states->instance = fragment;
    fragment->managed = states;
    if(fragment->cls->attached_cb) {
        fragment->cls->attached_cb(fragment);
    }
    return states;
}

#endif /*CONFIG_USE_FRAGMENT*/
