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
#include "sinxos/gui/core/sinxos-obj.h"


typedef struct _sinxos_fragment_manager_t          sinxos_fragment_manager_t;
typedef struct _sinxos_fragment_t                  sinxos_fragment_t;
typedef struct _sinxos_fragment_class_t            sinxos_fragment_class_t;
typedef struct _sinxos_fragment_managed_states_t   sinxos_fragment_managed_states_t;

struct _sinxos_fragment_t {
    /**
     * Class of this fragment
     */
    const sinxos_fragment_class_t * cls;
    /**
     * Managed fragment states. If not null, then this fragment is managed.
     *
     * @warning Don't modify values inside this struct!
     */
    sinxos_fragment_managed_states_t * managed;
    /**
     * Child fragment manager
     */
    sinxos_fragment_manager_t * child_manager;
    /**
     * lv_obj returned by create_obj_cb
     */
    sinxos_obj_t * obj;

};

struct _sinxos_fragment_class_t {
    /**
     * Constructor function for fragment class
     * @param self Fragment instance
     * @param args Arguments assigned by fragment manager
     */
    void (*constructor_cb)(sinxos_fragment_t * self, void * args);

    /**
     * Destructor function for fragment class
     * @param self Fragment instance, will be freed after this call
     */
    void (*destructor_cb)(sinxos_fragment_t * self);

    /**
     * Fragment attached to manager
     * @param self Fragment instance
     */
    void (*attached_cb)(sinxos_fragment_t * self);

    /**
     * Fragment detached from manager
     * @param self Fragment instance
     */
    void (*detached_cb)(sinxos_fragment_t * self);

    /**
     * Create objects
     * @param self Fragment instance
     * @param container Container of the objects should be created upon
     * @return Created object, NULL if multiple objects has been created
     */
    sinxos_obj_t * (*create_obj_cb)(sinxos_fragment_t * self, sinxos_obj_t * container);

    /**
     *
     * @param self Fragment instance
     * @param obj lv_obj returned by create_obj_cb
     */
    void (*obj_created_cb)(sinxos_fragment_t * self, sinxos_obj_t * obj);

    /**
     * Called before objects in the fragment will be deleted.
     *
     * @param self Fragment instance
     * @param obj object with this fragment
     */
    void (*obj_will_delete_cb)(sinxos_fragment_t * self, sinxos_obj_t * obj);

    /**
     * Called when the object created by fragment received `GUI_EVENT_DELETE` event
     * @param self Fragment instance
     * @param obj object with this fragment
     */
    void (*obj_deleted_cb)(sinxos_fragment_t * self, sinxos_obj_t * obj);

    /**
     * Handle event
     * @param self Fragment instance
     * @param which User-defined ID of event
     * @param data1 User-defined data
     * @param data2 User-defined data
     */
    bool (*event_cb)(sinxos_fragment_t * self, int code, void * userdata);

    /**
     * *REQUIRED*: Allocation size of fragment
     */
    size_t instance_size;
};

/**
 * Fragment states
 */
struct _sinxos_fragment_managed_states_t  {
    /**
     * Class of the fragment
     */
    const sinxos_fragment_class_t * cls;
    /**
     * Manager the fragment attached to
     */
    sinxos_fragment_manager_t * manager;
    /**
     * Container object the fragment adding view to
     */
    sinxos_obj_t * const * container;
    /**
     * Fragment instance
     */
    sinxos_fragment_t * instance;
    /**
     * true between `create_obj_cb` and `obj_deleted_cb`
     */
    bool obj_created;
    /**
     * true before `sinxos_fragment_delete_obj` is called. Don't touch any object if this is true
     */
    bool destroying_obj;
    /**
     * true if this fragment is in navigation stack that can be popped
     */
    bool in_stack;
};

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create fragment manager instance
 * @param parent Parent fragment if this manager is placed inside another fragment, can be null.
 * @return Fragment manager instance
 */
sinxos_fragment_manager_t * sinxos_fragment_manager_create(sinxos_fragment_t * parent);

/**
 * Destroy fragment manager instance
 * @param manager Fragment manager instance
 */
void sinxos_fragment_manager_delete(sinxos_fragment_manager_t * manager);

/**
 * Create object of all fragments managed by this manager.
 * @param manager Fragment manager instance
 */
void sinxos_fragment_manager_create_obj(sinxos_fragment_manager_t * manager);

/**
 * Delete object created by all fragments managed by this manager. Instance of fragments will not be deleted.
 * @param manager Fragment manager instance
 */
void sinxos_fragment_manager_delete_obj(sinxos_fragment_manager_t * manager);

/**
 * Attach fragment to manager, and add to container.
 * @param manager Fragment manager instance
 * @param fragment Fragment instance
 * @param container Pointer to container object for manager to add objects to
 */
void sinxos_fragment_manager_add(sinxos_fragment_manager_t * manager, sinxos_fragment_t * fragment, sinxos_obj_t * const * container);

/**
 * Detach and destroy fragment. If fragment is in navigation stack, remove from it.
 * @param manager Fragment manager instance
 * @param fragment Fragment instance
 */
void sinxos_fragment_manager_remove(sinxos_fragment_manager_t * manager, sinxos_fragment_t * fragment);

/**
 * Attach fragment to manager and add to navigation stack.
 * @param manager Fragment manager instance
 * @param fragment Fragment instance
 * @param container Pointer to container object for manager to add objects to
 */
void sinxos_fragment_manager_push(sinxos_fragment_manager_t * manager, sinxos_fragment_t * fragment, sinxos_obj_t * const * container);

/**
 * Remove the top-most fragment for stack
 * @param manager Fragment manager instance
 * @return true if there is fragment to pop
 */
bool sinxos_fragment_manager_pop(sinxos_fragment_manager_t * manager);

/**
 * Replace fragment. Old item in the stack will be removed.
 * @param manager Fragment manager instance
 * @param fragment Fragment instance
 * @param container Pointer to container object for manager to add objects to
 */
void sinxos_fragment_manager_replace(sinxos_fragment_manager_t * manager, sinxos_fragment_t * fragment, sinxos_obj_t * const * container);

/**
 * Send event to top-most fragment
 * @param manager Fragment manager instance
 * @param code User-defined ID of event
 * @param userdata User-defined data
 * @return true if fragment returned true
 */
bool sinxos_fragment_manager_send_event(sinxos_fragment_manager_t * manager, int code, void * userdata);

/**
 * Get stack size of this fragment manager
 * @param manager Fragment manager instance
 * @return Stack size of this fragment manager
 */
size_t sinxos_fragment_manager_get_stack_size(sinxos_fragment_manager_t * manager);

/**
 * Get top most fragment instance
 * @param manager Fragment manager instance
 * @return Top most fragment instance
 */
sinxos_fragment_t * sinxos_fragment_manager_get_top(sinxos_fragment_manager_t * manager);

/**
 * Find first fragment instance in the container
 * @param manager Fragment manager instance
 * @param container Container which target fragment added to
 * @return First fragment instance in the container
 */
sinxos_fragment_t * sinxos_fragment_manager_find_by_container(sinxos_fragment_manager_t * manager, const sinxos_obj_t * container);

/**
 * Get parent fragment
 * @param manager Fragment manager instance
 * @return Parent fragment instance
 */
sinxos_fragment_t * sinxos_fragment_manager_get_parent_fragment(sinxos_fragment_manager_t * manager);

/**
 * Create a fragment instance.
 *
 * @param cls Fragment class. This fragment must return non null object.
 * @param args Arguments assigned by fragment manager
 * @return Fragment instance
 */
sinxos_fragment_t * sinxos_fragment_create(const sinxos_fragment_class_t * cls, void * args);

/**
 * Destroy a fragment.
 * @param fragment Fragment instance.
 */
void sinxos_fragment_delete(sinxos_fragment_t * fragment);

/**
 * Get associated manager of this fragment
 * @param fragment Fragment instance
 * @return Fragment manager instance
 */
sinxos_fragment_manager_t * sinxos_fragment_get_manager(sinxos_fragment_t * fragment);

/**
 * Get container object of this fragment
 * @param fragment Fragment instance
 * @return Reference to container object
 */
sinxos_obj_t * const * sinxos_fragment_get_container(sinxos_fragment_t * fragment);

/**
 * Get parent fragment of this fragment
 * @param fragment Fragment instance
 * @return Parent fragment
 */
sinxos_fragment_t * sinxos_fragment_get_parent(sinxos_fragment_t * fragment);

/**
 * Create object by fragment.
 *
 * @param fragment Fragment instance.
 * @param container Container of the objects should be created upon.
 * @return Created object
 */
sinxos_obj_t * sinxos_fragment_create_obj(sinxos_fragment_t * fragment, sinxos_obj_t * container);

/**
 * Delete created object of a fragment
 *
 * @param fragment Fragment instance.
 */
void sinxos_fragment_delete_obj(sinxos_fragment_t * fragment);

/**
 * Destroy obj in fragment, and recreate them.
 * @param fragment Fragment instance
 */
void sinxos_fragment_recreate_obj(sinxos_fragment_t * fragment);


#ifdef __cplusplus
} /*extern "C"*/
#endif
