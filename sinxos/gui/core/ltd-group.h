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


#include "sinxos/gui/ltd-gui.h"
#include "sinxos/stdint.h"
#include "sinxos/stdbool.h"
#include "sinxos/ltd-ll.h"
#include "sinxos/gui/core/misc/ltd-gui-types.h"


/*Predefined keys to control the focused object via lv_group_send(group, c)*/
enum _ltd_key_t {
    LTD_KEY_UP        = 17,  /*0x11*/
    LTD_KEY_DOWN      = 18,  /*0x12*/
    LTD_KEY_RIGHT     = 19,  /*0x13*/
    LTD_KEY_LEFT      = 20,  /*0x14*/
    LTD_KEY_ESC       = 27,  /*0x1B*/
    LTD_KEY_DEL       = 127, /*0x7F*/
    LTD_KEY_BACKSPACE = 8,   /*0x08*/
    LTD_KEY_ENTER     = 10,  /*0x0A, '\n'*/
    LTD_KEY_NEXT      = 9,   /*0x09, '\t'*/
    LTD_KEY_PREV      = 11,  /*0x0B, '*/
    LTD_KEY_HOME      = 2,   /*0x02, STX*/
    LTD_KEY_END       = 3,   /*0x03, ETX*/
};


typedef void (*ltd_group_focus_cb_t)(ltd_group_t *);
typedef void (*ltd_group_edge_cb_t)(ltd_group_t *, bool);

/**
 * Groups can be used to logically hold objects so that they can be individually focused.
 * They are NOT for laying out objects on a screen (try layouts for that).
 */
struct _ltd_group_t {
    ltd_ll_t obj_ll;        /**< Linked list to store the objects in the group*/
    ltd_obj_t ** obj_focus; /**< The object in focus*/

    ltd_group_focus_cb_t focus_cb;              /**< A function to call when a new object is focused (optional)*/
    ltd_group_edge_cb_t  edge_cb;               /**< A function to call when an edge is reached, no more focus targets are available in this direction (to allow edge feedback like a sound or a scroll bounce) */

    void * user_data;

    uint8_t frozen : 1;         /**< 1: can't focus to new object*/
    uint8_t editing : 1;        /**< 1: Edit mode, 0: Navigate mode*/
    uint8_t refocus_policy : 1; /**< 1: Focus prev if focused on deletion. 0: Focus next if focused on deletion.*/
    uint8_t wrap : 1;           /**< 1: Focus next/prev can wrap at end of list. 0: Focus next/prev stops at end of list.*/
};

typedef enum {
    LTD_GROUP_REFOCUS_POLICY_NEXT = 0,
    LTD_GROUP_REFOCUS_POLICY_PREV = 1
} ltd_group_refocus_policy_t;


/**
 * Init the group module
 * @remarks Internal function, do not call directly.
 */
void _ltd_group_init(void);

/**
 * Deinit the group module
 * @remarks Internal function, do not call directly.
 */
void _ltd_group_deinit(void);

/**
 * Create a new object group
 * @return          pointer to the new object group
 */
ltd_group_t * ltd_group_create(void);

/**
 * Delete a group object
 * @param group     pointer to a group
 */
void ltd_group_delete(ltd_group_t * group);

/**
 * Set a default group. New object are added to this group if it's enabled in their class with `add_to_def_group = true`
 * @param group     pointer to a group (can be `NULL`)
 */
void ltd_group_set_default(ltd_group_t * group);

/**
 * Get the default group
 * @return          pointer to the default group
 */
ltd_group_t * ltd_group_get_default(void);

/**
 * Add an object to a group
 * @param group     pointer to a group
 * @param obj       pointer to an object to add
 */
void ltd_group_add_obj(ltd_group_t * group, ltd_obj_t * obj);

/**
 * Swap 2 object in a group. The object must be in the same group
 * @param obj1  pointer to an object
 * @param obj2  pointer to an other object
 */
void ltd_group_swap_obj(ltd_obj_t * obj1, ltd_obj_t * obj2);

/**
 * Remove an object from its group
 * @param obj       pointer to an object to remove
 */
void ltd_group_remove_obj(ltd_obj_t * obj);

/**
 * Remove all objects from a group
 * @param group     pointer to a group
 */
void ltd_group_remove_all_objs(ltd_group_t * group);

/**
 * Focus on an object (defocus the current)
 * @param obj       pointer to an object to focus on
 */
void ltd_group_focus_obj(ltd_obj_t * obj);

/**
 * Focus the next object in a group (defocus the current)
 * @param group     pointer to a group
 */
void ltd_group_focus_next(ltd_group_t * group);

/**
 * Focus the previous object in a group (defocus the current)
 * @param group     pointer to a group
 */
void ltd_group_focus_prev(ltd_group_t * group);

/**
 * Do not let to change the focus from the current object
 * @param group     pointer to a group
 * @param en        true: freeze, false: release freezing (normal mode)
 */
void ltd_group_focus_freeze(ltd_group_t * group, bool en);

/**
 * Send a control character to the focuses object of a group
 * @param group     pointer to a group
 * @param c         a character (use LV_KEY_.. to navigate)
 * @return          result of focused object in group.
 */
bool ltd_group_send_data(ltd_group_t * group, uint32_t c);

/**
 * Set a function for a group which will be called when a new object is focused
 * @param group         pointer to a group
 * @param focus_cb      the call back function or NULL if unused
 */
void ltd_group_set_focus_cb(ltd_group_t * group, ltd_group_focus_cb_t focus_cb);

/**
 * Set a function for a group which will be called when a focus edge is reached
 * @param group         pointer to a group
 * @param edge_cb      the call back function or NULL if unused
 */
void ltd_group_set_edge_cb(ltd_group_t * group, ltd_group_edge_cb_t edge_cb);

/**
 * Set whether the next or previous item in a group is focused if the currently focused obj is
 * deleted.
 * @param group         pointer to a group
 * @param policy        new refocus policy enum
 */
void ltd_group_set_refocus_policy(ltd_group_t * group, ltd_group_refocus_policy_t policy);

/**
 * Manually set the current mode (edit or navigate).
 * @param group         pointer to group
 * @param edit          true: edit mode; false: navigate mode
 */
void ltd_group_set_editing(ltd_group_t * group, bool edit);

/**
 * Set whether focus next/prev will allow wrapping from first->last or last->first object.
 * @param group         pointer to group
 * @param               en true: wrapping enabled; false: wrapping disabled
 */
void ltd_group_set_wrap(ltd_group_t * group, bool en);

/**
 * Get the focused object or NULL if there isn't one
 * @param group         pointer to a group
 * @return              pointer to the focused object
 */
ltd_obj_t * ltd_group_get_focused(const ltd_group_t * group);

/**
 * Get the focus callback function of a group
 * @param group pointer to a group
 * @return the call back function or NULL if not set
 */
ltd_group_focus_cb_t ltd_group_get_focus_cb(const ltd_group_t * group);

/**
 * Get the edge callback function of a group
 * @param group pointer to a group
 * @return the call back function or NULL if not set
 */
ltd_group_edge_cb_t ltd_group_get_edge_cb(const ltd_group_t * group);

/**
 * Get the current mode (edit or navigate).
 * @param group         pointer to group
 * @return              true: edit mode; false: navigate mode
 */
bool ltd_group_get_editing(const ltd_group_t * group);

/**
 * Get whether focus next/prev will allow wrapping from first->last or last->first object.
 * @param group         pointer to group
 * @param               en true: wrapping enabled; false: wrapping disabled
 */
bool ltd_group_get_wrap(ltd_group_t * group);

/**
 * Get the number of object in the group
 * @param group         pointer to a group
 * @return              number of objects in the group
 */
uint32_t ltd_group_get_obj_count(ltd_group_t * group);

/**
 * Get the number of groups
 * @return              number of groups
 */
uint32_t ltd_group_get_count(void);

/**
 * Get a group by its index
 * @return              pointer to the group
 */
ltd_group_t* ltd_group_by_index(uint32_t index);


#ifdef __cplusplus
} /*extern "C"*/
#endif
