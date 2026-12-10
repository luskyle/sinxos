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
#include "sinxos/string.h"

#ifdef CONFIG_USE_FRAGMENT

static void cb_delete_assertion(sinxos_event_t * event);


sinxos_fragment_t * sinxos_fragment_create(const sinxos_fragment_class_t * cls, void * args)
{
    assert(cls);
    assert(cls->create_obj_cb);
    assert(cls->instance_size >= sizeof(sinxos_fragment_t));
    sinxos_fragment_t * instance = calloc(1, cls->instance_size);
    instance->cls = cls;
    instance->child_manager = sinxos_fragment_manager_create(instance);
    if(cls->constructor_cb) {
        cls->constructor_cb(instance, args);
    }
    return instance;
}

void sinxos_fragment_delete(sinxos_fragment_t * fragment)
{
    assert(fragment);
    if(fragment->managed) {
        sinxos_fragment_manager_remove(fragment->managed->manager, fragment);
        return;
    }
    if(fragment->obj) {
        sinxos_fragment_delete_obj(fragment);
    }
    /* Objects will leak if this function called before objects deleted */
    const sinxos_fragment_class_t * cls = fragment->cls;
    if(cls->destructor_cb) {
        cls->destructor_cb(fragment);
    }
    sinxos_fragment_manager_delete(fragment->child_manager);
    free(fragment);
}

sinxos_fragment_manager_t * sinxos_fragment_get_manager(sinxos_fragment_t * fragment)
{
    assert(fragment);
    assert(fragment->managed);
    return fragment->managed->manager;
}

sinxos_obj_t * const * sinxos_fragment_get_container(sinxos_fragment_t * fragment)
{
    assert(fragment);
    assert(fragment->managed);
    return fragment->managed->container;
}

sinxos_fragment_t * sinxos_fragment_get_parent(sinxos_fragment_t * fragment)
{
    assert(fragment);
    assert(fragment->managed);
    return sinxos_fragment_manager_get_parent_fragment(fragment->managed->manager);
}

sinxos_obj_t * sinxos_fragment_create_obj(sinxos_fragment_t * fragment, sinxos_obj_t * container)
{
    sinxos_fragment_managed_states_t * states = fragment->managed;
    if(states) {
        states->destroying_obj = false;
    }
    const sinxos_fragment_class_t * cls = fragment->cls;
    sinxos_obj_t * obj = cls->create_obj_cb(fragment, container);
    assert(obj);
    fragment->obj = obj;
    sinxos_fragment_manager_create_obj(fragment->child_manager);
    if(states) {
        states->obj_created = true;
        sinxos_obj_add_event_cb(obj, cb_delete_assertion, GUI_EVENT_DELETE, NULL);
    }
    if(cls->obj_created_cb) {
        cls->obj_created_cb(fragment, obj);
    }
    return obj;
}

void sinxos_fragment_delete_obj(sinxos_fragment_t * fragment)
{
    assert(fragment);
    sinxos_fragment_manager_delete_obj(fragment->child_manager);
    sinxos_fragment_managed_states_t * states = fragment->managed;
    if(states) {
        if(!states->obj_created) return;
        states->destroying_obj = true;

        uint32_t i;
        uint32_t event_cnt = sinxos_obj_get_event_count(fragment->obj);
        bool cb_removed = false;
        for(i = 0; i < event_cnt; i++) {
            sinxos_event_t * event_dsc = sinxos_obj_get_event_dsc(fragment->obj, i);
            if(sinxos_event_dsc_get_cb(event_dsc) == cb_delete_assertion) {
                cb_removed = sinxos_obj_remove_event(fragment->obj, i);
                break;
            }
        }

        assert(cb_removed);
    }
    assert(fragment->obj);
    const sinxos_fragment_class_t * cls = fragment->cls;
    if(cls->obj_will_delete_cb) {
        cls->obj_will_delete_cb(fragment, fragment->obj);
    }
    sinxos_obj_delete(fragment->obj);
    if(cls->obj_deleted_cb) {
        cls->obj_deleted_cb(fragment, fragment->obj);
    }
    if(states) {
        states->obj_created = false;
    }
    fragment->obj = NULL;
}

void sinxos_fragment_recreate_obj(sinxos_fragment_t * fragment)
{
    assert(fragment);
    assert(fragment->managed);
    sinxos_fragment_delete_obj(fragment);
    sinxos_fragment_create_obj(fragment, *fragment->managed->container);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void cb_delete_assertion(sinxos_event_t * event)
{
}

#endif /*CONFIG_USE_FRAGMENT*/
