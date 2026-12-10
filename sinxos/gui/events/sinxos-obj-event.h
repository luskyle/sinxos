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
#include "sinxos/stdbool.h"
#include "sinxos/gui/core/misc/ltd-gui-types.h"
#include "ltd-base-event.h"
#include "sinxos/gui/input/ltd-indev.h"

/** Cover check results.*/
typedef enum {
    LTD_COVER_RES_COVER      = 0,
    LTD_COVER_RES_NOT_COVER  = 1,
    LTD_COVER_RES_MASKED     = 2,
} ltd_cover_res_t;

/**
 * Used as the event parameter of ::GUI_EVENT_COVER_CHECK to check if an area is covered by the object or not.
 * In the event use `const ltd_area_t * area = ltd_event_get_cover_area(e)` to get the area to check
 * and `ltd_event_set_cover_res(e, res)` to set the result.
 */
typedef struct {
    ltd_cover_res_t res;
    const ltd_area_t * area;
} ltd_cover_check_info_t;


/**
 * Send an event to the object
 * @param obj           pointer to an object
 * @param event_code    the type of the event from `ltd_event_t`
 * @param param         arbitrary data depending on the widget type and the event. (Usually `NULL`)
 * @return true: `obj` was not deleted in the event; false: `obj` was deleted in the event_code
 */
bool ltd_obj_send_event(ltd_obj_t * obj, ltd_gui_event_code_t event_code, void * param);

/**
 * Used by the widgets internally to call the ancestor widget types's event handler
 * @param class_p   pointer to the class of the widget (NOT the ancestor class)
 * @param e         pointer to the event descriptor
 * @return          true: the target object was not deleted in the event; false: it was deleted in the event_code
 */
bool ltd_obj_event_base(const ltd_obj_class_t * class_p, ltd_event_t * e);

/**
 * Get the current target of the event. It's the object which event handler being called.
 * If the event is not bubbled it's the same as "original" target.
 * @param e     pointer to the event descriptor
 * @return      the target of the event_code
 */
ltd_obj_t * ltd_event_get_current_target_obj(ltd_event_t * e);

/**
 * Get the object originally targeted by the event. It's the same even if the event is bubbled.
 * @param e     pointer to the event descriptor
 * @return      pointer to the original target of the event_code
 */
ltd_obj_t * ltd_event_get_target_obj(ltd_event_t * e);

/**
 * Add an event handler function for an object.
 * Used by the user to react on event which happens with the object.
 * An object can have multiple event handler. They will be called in the same order as they were added.
 * @param obj       pointer to an object
 * @param filter    an event code (e.g. `GUI_EVENT_CLICKED`) on which the event should be called. `GUI_EVENT_ALL` can be used to receive all the events.
 * @param event_cb  the new event function
 * @param           user_data custom data data will be available in `event_cb`
 */
void ltd_obj_add_event_cb(ltd_obj_t * obj, ltd_event_cb_t event_cb, ltd_gui_event_code_t filter, void * user_data);

uint32_t ltd_obj_get_event_count(ltd_obj_t * obj);

ltd_event_t * ltd_obj_get_event_dsc(ltd_obj_t * obj, uint32_t index);

bool ltd_obj_remove_event(ltd_obj_t * obj, uint32_t index);

bool ltd_obj_remove_event_cb(ltd_obj_t * obj, ltd_event_cb_t event_cb);

/**
 * Remove an event_cb with user_data
 * @param obj           pointer to a obj
 * @param event_cb      the event_cb of the event to remove
 * @param user_data     user_data
 * @return              the count of the event removed
 */
uint32_t ltd_obj_remove_event_cb_with_user_data(ltd_obj_t * obj, ltd_event_cb_t event_cb, void * user_data);

/**
 * Get the input device passed as parameter to indev related events.
 * @param e     pointer to an event
 * @return      the indev that triggered the event or NULL if called on a not indev related event
 */
ltd_indev_t * ltd_event_get_indev(ltd_event_t * e);

/**
 * Get the draw context which should be the first parameter of the draw functions.
 * Namely: `GUI_EVENT_DRAW_MAIN/POST`, `GUI_EVENT_DRAW_MAIN/POST_BEGIN`, `GUI_EVENT_DRAW_MAIN/POST_END`
 * @param e     pointer to an event
 * @return      pointer to a draw context or NULL if called on an unrelated event
 */
ltd_layer_t * ltd_event_get_layer(ltd_event_t * e);

/**
 * Get the old area of the object before its size was changed. Can be used in `GUI_EVENT_SIZE_CHANGED`
 * @param e     pointer to an event
 * @return      the old absolute area of the object or NULL if called on an unrelated event
 */
const ltd_area_t * ltd_event_get_old_size(ltd_event_t * e);

/**
 * Get the key passed as parameter to an event. Can be used in `GUI_EVENT_KEY`
 * @param e     pointer to an event
 * @return      the triggering key or NULL if called on an unrelated event
 */
uint32_t ltd_event_get_key(ltd_event_t * e);

/**
 * Get the animation descriptor of a scrolling. Can be used in `GUI_EVENT_SCROLL_BEGIN`
 * @param e     pointer to an event
 * @return      the animation that will scroll the object. (can be modified as required)
 */
ltd_anim_t * ltd_event_get_scroll_anim(ltd_event_t * e);

/**
 * Set the new extra draw size. Can be used in `GUI_EVENT_REFR_EXT_DRAW_SIZE`
 * @param e     pointer to an event
 * @param size  The new extra draw size
 */
void ltd_event_set_ext_draw_size(ltd_event_t * e, int32_t size);

/**
 * Get a pointer to an `ltd_point_t` variable in which the self size should be saved (width in `point->x` and height `point->y`).
 * Can be used in `GUI_EVENT_GET_SELF_SIZE`
 * @param e     pointer to an event
 * @return      pointer to `ltd_point_t` or NULL if called on an unrelated event
 */
ltd_point_t * ltd_event_get_self_size_info(ltd_event_t * e);

/**
 * Get a pointer to an area which should be examined whether the object fully covers it or not.
 * Can be used in `GUI_EVENT_HIT_TEST`
 * @param e     pointer to an event
 * @return      an area with absolute coordinates to check
 */
const ltd_area_t * ltd_event_get_cover_area(ltd_event_t * e);

/**
 * Set the result of cover checking. Can be used in `GUI_EVENT_COVER_CHECK`
 * @param e     pointer to an event
 * @param res   an element of ::ltd_cover_check_info_t
 */
void ltd_event_set_cover_res(ltd_event_t * e, ltd_cover_res_t res);

/**
 * Get the draw task which was just added.
 * Can be used in `GUI_EVENT_DRAW_TASK_ADDED event`
 * @param e     pointer to an event
 * @return      the added draw task
 */
ltd_draw_task_t * ltd_event_get_draw_task(ltd_event_t * e);


#ifdef __cplusplus
} /*extern "C"*/
#endif
