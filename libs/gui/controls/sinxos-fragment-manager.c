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

#include "sinxos/gui/controls/ltd-fragment.h"

#ifdef CONFIG_USE_FRAGMENT

#include "sinxos/ltd-ll.h"
#include "sinxos/string.h"

typedef struct _ltd_fragment_stack_item_t {
    ltd_fragment_managed_states_t * states;
} ltd_fragment_stack_item_t;

struct _ltd_fragment_manager_t {
    ltd_fragment_t * parent;
    /**
     * Linked list to store attached fragments
     */
    ltd_ll_t attached;
    /**
     * Linked list to store fragments in stack
     */
    ltd_ll_t stack;
};

/**********************
 *  STATIC PROTOTYPES
 **********************/

static void item_create_obj(ltd_fragment_managed_states_t * item);

static void item_delete_obj(ltd_fragment_managed_states_t * item);

static void item_delete_fragment(ltd_fragment_managed_states_t * item);

static ltd_fragment_managed_states_t * fragment_attach(ltd_fragment_manager_t * manager, ltd_fragment_t * fragment, ltd_obj_t * const * container);


ltd_fragment_manager_t * ltd_fragment_manager_create(ltd_fragment_t * parent)
{
    ltd_fragment_manager_t * instance = calloc(1, sizeof(ltd_fragment_manager_t));
    instance->parent = parent;
    ltd_ll_init(&instance->attached, sizeof(ltd_fragment_managed_states_t));
    ltd_ll_init(&instance->stack, sizeof(ltd_fragment_stack_item_t));
    return instance;
}

void ltd_fragment_manager_delete(ltd_fragment_manager_t * manager)
{
    assert(manager);
    ltd_fragment_managed_states_t * states;
    LTD_LL_READ_BACK(&manager->attached, states) {
        item_delete_obj(states);
        item_delete_fragment(states);
    }
    ltd_ll_clear(&manager->attached);
    ltd_ll_clear(&manager->stack);
    free(manager);
}

void ltd_fragment_manager_create_obj(ltd_fragment_manager_t * manager)
{
    assert(manager);
    ltd_fragment_stack_item_t * top = ltd_ll_get_tail(&manager->stack);
    ltd_fragment_managed_states_t * states = NULL;
    LTD_LL_READ(&manager->attached, states) {
        if(states->in_stack && top->states != states) {
            /*Only create obj for top item in stack*/
            continue;
        }
        item_create_obj(states);
    }
}

void ltd_fragment_manager_delete_obj(ltd_fragment_manager_t * manager)
{
    assert(manager);
    ltd_fragment_managed_states_t * states = NULL;
    LTD_LL_READ_BACK(&manager->attached, states) {
        item_delete_obj(states);
    }
}

void ltd_fragment_manager_add(ltd_fragment_manager_t * manager, ltd_fragment_t * fragment, ltd_obj_t * const * container)
{
    ltd_fragment_managed_states_t * states = fragment_attach(manager, fragment, container);
    if(!manager->parent || manager->parent->managed->obj_created) {
        item_create_obj(states);
    }
}

void ltd_fragment_manager_remove(ltd_fragment_manager_t * manager, ltd_fragment_t * fragment)
{
    assert(manager);
    assert(fragment);
    assert(fragment->managed);
    assert(fragment->managed->manager == manager);
    ltd_fragment_managed_states_t * states = fragment->managed;
    ltd_fragment_managed_states_t * prev = NULL;
    bool was_top = false;
    if(states->in_stack) {
        void * stack_top = ltd_ll_get_tail(&manager->stack);
        ltd_fragment_stack_item_t * item = NULL;
        LTD_LL_READ_BACK(&manager->stack, item) {
            if(item->states == states) {
                was_top = stack_top == item;
                void * stack_prev = ltd_ll_get_prev(&manager->stack, item);
                if(!stack_prev) break;
                prev = ((ltd_fragment_stack_item_t *) stack_prev)->states;
                break;
            }
        }
        if(item) {
            ltd_ll_remove(&manager->stack, item);
            free(item);
        }
    }
    item_delete_obj(states);
    item_delete_fragment(states);
    ltd_ll_remove(&manager->attached, states);
    free(states);
    if(prev && was_top) {
        item_create_obj(prev);
    }
}

void ltd_fragment_manager_push(ltd_fragment_manager_t * manager, ltd_fragment_t * fragment, ltd_obj_t * const * container)
{
    ltd_fragment_stack_item_t * top = ltd_ll_get_tail(&manager->stack);
    if(top != NULL) {
        item_delete_obj(top->states);
    }
    ltd_fragment_managed_states_t * states = fragment_attach(manager, fragment, container);
    states->in_stack = true;
    /*Add fragment to the top of the stack*/
    ltd_fragment_stack_item_t * item = ltd_ll_ins_tail(&manager->stack);
    memset(item, 0, sizeof(ltd_fragment_stack_item_t));
    item->states = states;
    item_create_obj(states);
}

bool ltd_fragment_manager_pop(ltd_fragment_manager_t * manager)
{
    ltd_fragment_t * top = ltd_fragment_manager_get_top(manager);
    if(top == NULL) return false;
    ltd_fragment_manager_remove(manager, top);
    return true;
}

void ltd_fragment_manager_replace(ltd_fragment_manager_t * manager, ltd_fragment_t * fragment,
                                 ltd_obj_t * const * container)
{
    ltd_fragment_t * top = ltd_fragment_manager_find_by_container(manager, *container);
    if(top != NULL) {
        ltd_fragment_manager_remove(manager, top);
    }
    ltd_fragment_manager_add(manager, fragment, container);
}

bool ltd_fragment_manager_send_event(ltd_fragment_manager_t * manager, int code, void * userdata)
{
    assert(manager);
    ltd_fragment_managed_states_t * p = NULL;
    LTD_LL_READ_BACK(&manager->attached, p) {
        if(!p->obj_created || p->destroying_obj) continue;
        ltd_fragment_t * instance = p->instance;
        if(!instance) continue;
        if(ltd_fragment_manager_send_event(instance->child_manager, code, userdata)) return true;
        if(p->cls->event_cb && p->cls->event_cb(instance, code, userdata)) return true;
    }
    return false;
}

size_t ltd_fragment_manager_get_stack_size(ltd_fragment_manager_t * manager)
{
    assert(manager);
    return ltd_ll_get_len(&manager->stack);
}

ltd_fragment_t * ltd_fragment_manager_get_top(ltd_fragment_manager_t * manager)
{
    assert(manager);
    ltd_fragment_stack_item_t * top = ltd_ll_get_tail(&manager->stack);
    if(!top)return NULL;
    return top->states->instance;
}

ltd_fragment_t * ltd_fragment_manager_find_by_container(ltd_fragment_manager_t * manager, const ltd_obj_t * container)
{
    assert(manager);
    ltd_fragment_managed_states_t * states;
    LTD_LL_READ(&manager->attached, states) {
        if(*states->container == container) return states->instance;
    }
    return NULL;
}

ltd_fragment_t * ltd_fragment_manager_get_parent_fragment(ltd_fragment_manager_t * manager)
{
    assert(manager);
    return manager->parent;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void item_create_obj(ltd_fragment_managed_states_t * item)
{
    assert(item->instance);
    ltd_fragment_create_obj(item->instance, item->container ? *item->container : NULL);
}

static void item_delete_obj(ltd_fragment_managed_states_t * item)
{
    ltd_fragment_delete_obj(item->instance);
}

/**
 * Detach, then destroy fragment
 * @param item fragment states
 */
static void item_delete_fragment(ltd_fragment_managed_states_t * item)
{
    ltd_fragment_t * instance = item->instance;
    if(instance->cls->detached_cb) {
        instance->cls->detached_cb(instance);
    }
    instance->managed = NULL;
    ltd_fragment_delete(instance);
    item->instance = NULL;
}

static ltd_fragment_managed_states_t * fragment_attach(ltd_fragment_manager_t * manager, ltd_fragment_t * fragment,
                                                      ltd_obj_t * const * container)
{
    assert(manager);
    assert(fragment);
    assert(fragment->managed == NULL);
    ltd_fragment_managed_states_t * states = ltd_ll_ins_tail(&manager->attached);
    memset(states, 0, sizeof(ltd_fragment_managed_states_t));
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
