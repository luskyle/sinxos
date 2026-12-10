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
#include "sinxos/stdbool.h"
#include "sinxos/gui/core/misc/sinxos-gui-types.h"
#include "sinxos-base-event.h"
#include "sinxos/gui/input/sinxos-indev.h"

/** Cover check results.*/
typedef enum {
    SINXOS_COVER_RES_COVER      = 0,
    SINXOS_COVER_RES_NOT_COVER  = 1,
    SINXOS_COVER_RES_MASKED     = 2,
} sinxos_cover_res_t;

/**
 * Used as the event parameter of ::GUI_EVENT_COVER_CHECK to check if an area is covered by the object or not.
 * In the event use `const sinxos_area_t * area = sinxos_event_get_cover_area(e)` to get the area to check
 * and `sinxos_event_set_cover_res(e, res)` to set the result.
 */
typedef struct {
    sinxos_cover_res_t res;
    const sinxos_area_t * area;
} sinxos_cover_check_info_t;


/**
 * Send an event to the object
 * @param obj           pointer to an object
 * @param event_code    the type of the event from `sinxos_event_t`
 * @param param         arbitrary data depending on the widget type and the event. (Usually `NULL`)
 * @return true: `obj` was not deleted in the event; false: `obj` was deleted in the event_code
 */
bool sinxos_obj_send_event(sinxos_obj_t * obj, sinxos_gui_event_code_t event_code, void * param);

/**
 * Used by the widgets internally to call the ancestor widget types's event handler
 * @param class_p   pointer to the class of the widget (NOT the ancestor class)
 * @param e         pointer to the event descriptor
 * @return          true: the target object was not deleted in the event; false: it was deleted in the event_code
 */
bool sinxos_obj_event_base(const sinxos_obj_class_t * class_p, sinxos_event_t * e);

/**
 * Get the current target of the event. It's the object which event handler being called.
 * If the event is not bubbled it's the same as "original" target.
 * @param e     pointer to the event descriptor
 * @return      the target of the event_code
 */
sinxos_obj_t * sinxos_event_get_current_target_obj(sinxos_event_t * e);

/**
 * Get the object originally targeted by the event. It's the same even if the event is bubbled.
 * @param e     pointer to the event descriptor
 * @return      pointer to the original target of the event_code
 */
sinxos_obj_t * sinxos_event_get_target_obj(sinxos_event_t * e);

/**
 * Add an event handler function for an object.
 * Used by the user to react on event which happens with the object.
 * An object can have multiple event handler. They will be called in the same order as they were added.
 * @param obj       pointer to an object
 * @param filter    an event code (e.g. `GUI_EVENT_CLICKED`) on which the event should be called. `GUI_EVENT_ALL` can be used to receive all the events.
 * @param event_cb  the new event function
 * @param           user_data custom data data will be available in `event_cb`
 */
void sinxos_obj_add_event_cb(sinxos_obj_t * obj, sinxos_event_cb_t event_cb, sinxos_gui_event_code_t filter, void * user_data);

uint32_t sinxos_obj_get_event_count(sinxos_obj_t * obj);

sinxos_event_t * sinxos_obj_get_event_dsc(sinxos_obj_t * obj, uint32_t index);

bool sinxos_obj_remove_event(sinxos_obj_t * obj, uint32_t index);

bool sinxos_obj_remove_event_cb(sinxos_obj_t * obj, sinxos_event_cb_t event_cb);

/**
 * Remove an event_cb with user_data
 * @param obj           pointer to a obj
 * @param event_cb      the event_cb of the event to remove
 * @param user_data     user_data
 * @return              the count of the event removed
 */
uint32_t sinxos_obj_remove_event_cb_with_user_data(sinxos_obj_t * obj, sinxos_event_cb_t event_cb, void * user_data);

/**
 * Get the input device passed as parameter to indev related events.
 * @param e     pointer to an event
 * @return      the indev that triggered the event or NULL if called on a not indev related event
 */
sinxos_indev_t * sinxos_event_get_indev(sinxos_event_t * e);

/**
 * Get the draw context which should be the first parameter of the draw functions.
 * Namely: `GUI_EVENT_DRAW_MAIN/POST`, `GUI_EVENT_DRAW_MAIN/POST_BEGIN`, `GUI_EVENT_DRAW_MAIN/POST_END`
 * @param e     pointer to an event
 * @return      pointer to a draw context or NULL if called on an unrelated event
 */
sinxos_layer_t * sinxos_event_get_layer(sinxos_event_t * e);

/**
 * Get the old area of the object before its size was changed. Can be used in `GUI_EVENT_SIZE_CHANGED`
 * @param e     pointer to an event
 * @return      the old absolute area of the object or NULL if called on an unrelated event
 */
const sinxos_area_t * sinxos_event_get_old_size(sinxos_event_t * e);

/**
 * Get the key passed as parameter to an event. Can be used in `GUI_EVENT_KEY`
 * @param e     pointer to an event
 * @return      the triggering key or NULL if called on an unrelated event
 */
uint32_t sinxos_event_get_key(sinxos_event_t * e);

/**
 * Get the animation descriptor of a scrolling. Can be used in `GUI_EVENT_SCROLL_BEGIN`
 * @param e     pointer to an event
 * @return      the animation that will scroll the object. (can be modified as required)
 */
sinxos_anim_t * sinxos_event_get_scroll_anim(sinxos_event_t * e);

/**
 * Set the new extra draw size. Can be used in `GUI_EVENT_REFR_EXT_DRAW_SIZE`
 * @param e     pointer to an event
 * @param size  The new extra draw size
 */
void sinxos_event_set_ext_draw_size(sinxos_event_t * e, int32_t size);

/**
 * Get a pointer to an `sinxos_point_t` variable in which the self size should be saved (width in `point->x` and height `point->y`).
 * Can be used in `GUI_EVENT_GET_SELF_SIZE`
 * @param e     pointer to an event
 * @return      pointer to `sinxos_point_t` or NULL if called on an unrelated event
 */
sinxos_point_t * sinxos_event_get_self_size_info(sinxos_event_t * e);

/**
 * Get a pointer to an area which should be examined whether the object fully covers it or not.
 * Can be used in `GUI_EVENT_HIT_TEST`
 * @param e     pointer to an event
 * @return      an area with absolute coordinates to check
 */
const sinxos_area_t * sinxos_event_get_cover_area(sinxos_event_t * e);

/**
 * Set the result of cover checking. Can be used in `GUI_EVENT_COVER_CHECK`
 * @param e     pointer to an event
 * @param res   an element of ::sinxos_cover_check_info_t
 */
void sinxos_event_set_cover_res(sinxos_event_t * e, sinxos_cover_res_t res);

/**
 * Get the draw task which was just added.
 * Can be used in `GUI_EVENT_DRAW_TASK_ADDED event`
 * @param e     pointer to an event
 * @return      the added draw task
 */
sinxos_draw_task_t * sinxos_event_get_draw_task(sinxos_event_t * e);


#ifdef __cplusplus
} /*extern "C"*/
#endif
