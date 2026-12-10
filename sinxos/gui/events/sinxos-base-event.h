/*************************************************************************************
* 
* LGPL Licence
* 
* Copyright (C) 2024-2029 luzhanhui, BOE. All right reserved.
*
* sinxos-ext-gui is free software: you can redistribute it and/or modify
* it under the terms of the GNU Lesser General Public License as published by 
* the Free Software Foundation, either version 3 of the License, or 
* (at your option) any later version.
*
* This program is distributed in the hope that it will be useful, but
* WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY 
* or FITNESS FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License for 
* more details.
*
* You should have received a copy of the GNU Lesser General Public License along 
* with sinxos-ext-gui. If not, see <https://www.gnu.org/licenses/>.
*
*************************************************************************************/

#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/core/misc/sinxos-gui-types.h"
#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"
#include "sinxos/sinxos-array.h"


#define GUI_SIGRTNO (SIGRTMIN + 4)

typedef void (*sinxos_event_cb_t)(sinxos_event_t * e);

typedef struct _sinxos_base_event
{
    int32_t code;
    void* data1;
    void* data2;
}sinxos_base_event;

/**
 * Type of event being sent to the object.
 */
typedef enum {
    GUI_EVENT_ALL = 0,

    /** Input device events*/
    GUI_EVENT_PRESSED,             /**< The object has been pressed*/
    GUI_EVENT_PRESSING,            /**< The object is being pressed (called continuously while pressing)*/
    GUI_EVENT_PRESS_LOST,          /**< The object is still being pressed but slid cursor/finger off of the object */
    GUI_EVENT_SHORT_CLICKED,       /**< The object was pressed for a short period of time, then released it. Not called if scrolled.*/
    GUI_EVENT_LONG_PRESSED,        /**< Object has been pressed for at least `long_press_time`.  Not called if scrolled.*/
    GUI_EVENT_LONG_PRESSED_REPEAT, /**< Called after `long_press_time` in every `long_press_repeat_time` ms.  Not called if scrolled.*/
    GUI_EVENT_CLICKED,             /**< Called on release if not scrolled (regardless to long press)*/
    GUI_EVENT_RELEASED,            /**< Called in every cases when the object has been released*/
    GUI_EVENT_SCROLL_BEGIN,        /**< Scrolling begins. The event parameter is a pointer to the animation of the scroll. Can be modified*/
    GUI_EVENT_SCROLL_THROW_BEGIN,
    GUI_EVENT_SCROLL_END,          /**< Scrolling ends*/
    GUI_EVENT_SCROLL,              /**< Scrolling*/
    GUI_EVENT_GESTURE,             /**< A gesture is detected. Get the gesture with `sinxos_indev_get_gesture_dir(sinxos_indev_active());` */
    GUI_EVENT_KEY,                 /**< A key is sent to the object. Get the key with `sinxos_indev_get_key(sinxos_indev_active());`*/
    GUI_EVENT_FOCUSED,             /**< The object is focused*/
    GUI_EVENT_DEFOCUSED,           /**< The object is defocused*/
    GUI_EVENT_LEAVE,               /**< The object is defocused but still selected*/
    GUI_EVENT_INDEV_RESET,         /**< Indev has been reset*/

    /** Drawing events*/
    GUI_EVENT_COVER_CHECK,        /**< Check if the object fully covers an area. The event parameter is `sinxos_cover_check_info_t *`.*/
    GUI_EVENT_REFR_EXT_DRAW_SIZE, /**< Get the required extra draw area around the object (e.g. for shadow). The event parameter is `int32_t *` to store the size.*/
    GUI_EVENT_DRAW_MAIN_BEGIN,    /**< Starting the main drawing phase*/
    GUI_EVENT_DRAW_MAIN,          /**< Perform the main drawing*/
    GUI_EVENT_DRAW_MAIN_END,      /**< Finishing the main drawing phase*/
    GUI_EVENT_DRAW_POST_BEGIN,    /**< Starting the post draw phase (when all children are drawn)*/
    GUI_EVENT_DRAW_POST,          /**< Perform the post draw phase (when all children are drawn)*/
    GUI_EVENT_DRAW_POST_END,      /**< Finishing the post draw phase (when all children are drawn)*/
    GUI_EVENT_DRAW_TASK_ADDED,      /**< Adding a draw task */

    /** Special events*/
    GUI_EVENT_VALUE_CHANGED,       /**< The object's value has changed (i.e. slider moved)*/
    GUI_EVENT_INSERT,              /**< A text is inserted to the object. The event data is `char *` being inserted.*/
    GUI_EVENT_REFRESH,             /**< Notify the object to refresh something on it (for the user)*/
    GUI_EVENT_READY,               /**< A process has finished*/
    GUI_EVENT_CANCEL,              /**< A process has been cancelled */

    /** Other events*/
    GUI_EVENT_CREATE,              /**< Object is being created*/
    GUI_EVENT_DELETE,              /**< Object is being deleted*/
    GUI_EVENT_CHILD_CHANGED,       /**< Child was removed, added, or its size, position were changed */
    GUI_EVENT_CHILD_CREATED,       /**< Child was created, always bubbles up to all parents*/
    GUI_EVENT_CHILD_DELETED,       /**< Child was deleted, always bubbles up to all parents*/
    GUI_EVENT_SCREEN_UNLOAD_START, /**< A screen unload started, fired immediately when scr_load is called*/
    GUI_EVENT_SCREEN_LOAD_START,   /**< A screen load started, fired when the screen change delay is expired*/
    GUI_EVENT_SCREEN_LOADED,       /**< A screen was loaded*/
    GUI_EVENT_SCREEN_UNLOADED,     /**< A screen was unloaded*/
    GUI_EVENT_SIZE_CHANGED,        /**< Object coordinates/size have changed*/
    GUI_EVENT_STYLE_CHANGED,       /**< Object's style has changed*/
    GUI_EVENT_LAYOUT_CHANGED,      /**< The children position has changed due to a layout recalculation*/
    GUI_EVENT_GET_SELF_SIZE,       /**< Get the internal size of a widget*/

    /** Events of optional LVGL components*/
    GUI_EVENT_INVALIDATE_AREA,
    GUI_EVENT_RESOLUTION_CHANGED,
    GUI_EVENT_COLOR_FORMAT_CHANGED,
    GUI_EVENT_REFR_REQUEST,
    GUI_EVENT_REFR_START,
    GUI_EVENT_REFR_READY,
    GUI_EVENT_RENDER_START,
    GUI_EVENT_RENDER_READY,
    GUI_EVENT_FLUSH_START,
    GUI_EVENT_FLUSH_FINISH,

    GUI_EVENT_VSYNC,

    GUI_EVENT_LAST,                 /** Number of default events*/

    GUI_EVENT_PREPROCESS = 0x8000,   /** This is a flag that can be set with an event so it's processed
                                      before the class default event processing */

    GUI_EVENT_TYPE_ANY,
    GUI_EVENT_TYPE_CLEAN,

} sinxos_gui_event_code_t;

typedef sinxos_array_t sinxos_event_list_t;

struct _sinxos_event_t {
    sinxos_event_t* prev;

    void* current_target;
    void* original_target;

    pid_t pid;
    sinxos_gui_event_code_t code;
    void* user_data;
    sinxos_event_cb_t cb;
    void* param;
    uint32_t filter;
    
    uint8_t deleted : 1;
    uint8_t stop_processing : 1;
    uint8_t stop_bubbling : 1;
};


bool sinxos_base_event_send(pid_t pid, sinxos_base_event* e);



/**
 * @brief Event callback.
 * Events are used to notify the user of some action being taken on the object.
 * For details, see ::sinxos_event_t.
 */

/**********************
 * GLOBAL PROTOTYPES
 **********************/

void _sinxos_event_push(sinxos_event_t* e);

void _sinxos_event_pop(sinxos_event_t* e);

bool sinxos_event_send(sinxos_event_list_t* list, sinxos_event_t* e, bool preprocess);

void _sinxos_event_add(sinxos_event_list_t* list, sinxos_event_cb_t cb, sinxos_gui_event_code_t filter, void* user_data);

uint32_t sinxos_event_get_count(sinxos_event_list_t* list);

sinxos_event_t* sinxos_event_get_dsc(sinxos_event_list_t* list, uint32_t index);

sinxos_event_cb_t sinxos_event_dsc_get_cb(sinxos_event_t* dsc);

void * sinxos_event_dsc_get_user_data(sinxos_event_t* dsc);

bool sinxos_event_remove(sinxos_event_list_t* list, uint32_t index);

void sinxos_event_remove_all(sinxos_event_list_t* list);

/**
 * Get the object originally targeted by the event. It's the same even if the event is bubbled.
 * @param e     pointer to the event descriptor
 * @return      the target of the event_code
 */
void * sinxos_event_get_target(sinxos_event_t * e);

/**
 * Get the current target of the event. It's the object which event handler being called.
 * If the event is not bubbled it's the same as "normal" target.
 * @param e     pointer to the event descriptor
 * @return      pointer to the current target of the event_code
 */
void * sinxos_event_get_current_target(sinxos_event_t * e);

/**
 * Get the event code of an event
 * @param e     pointer to the event descriptor
 * @return      the event code. (E.g. `GUI_EVENT_CLICKED`, `GUI_EVENT_FOCUSED`, etc)
 */
sinxos_gui_event_code_t sinxos_event_get_code(sinxos_event_t * e);

/**
 * Get the parameter passed when the event was sent
 * @param e     pointer to the event descriptor
 * @return      pointer to the parameter
 */
void * sinxos_event_get_param(sinxos_event_t * e);

/**
 * Get the user_data passed when the event was registered on the object
 * @param e     pointer to the event descriptor
 * @return      pointer to the user_data
 */
void * sinxos_event_get_user_data(sinxos_event_t * e);

/**
 * Stop the event from bubbling.
 * This is only valid when called in the middle of an event processing chain.
 * @param e     pointer to the event descriptor
 */
void sinxos_event_stop_bubbling(sinxos_event_t * e);

/**
 * Stop processing this event.
 * This is only valid when called in the middle of an event processing chain.
 * @param e     pointer to the event descriptor
 */
void sinxos_event_stop_processing(sinxos_event_t * e);

/**
 * Register a new, custom event ID.
 * It can be used the same way as e.g. `GUI_EVENT_CLICKED` to send custom events
 * @return      the new event id
 * @example
 * uint32_t LV_EVENT_MINE = 0;
 * ...
 * e = sinxos_event_register_id();
 * ...
 * sinxos_obj_send_event(obj, LV_EVENT_MINE, &some_data);
 */
uint32_t sinxos_event_register_id(void);

/**
 * Nested events can be called and one of them might belong to an object that is being deleted.
 * Mark this object's `event_temp_data` deleted to know that its `sinxos_obj_send_event` should return `false`
 * @param target     pointer to an event target which was deleted
 */
void _sinxos_event_mark_deleted(void * target);


/******************
 * PUBLIC METHODS *
 ******************/

void sinxos_event_add_gesture(sinxos_obj_t* obj, sinxos_event_cb_t event_cb);

void sinxos_event_add_pressed(sinxos_obj_t* obj, sinxos_event_cb_t event_cb);

void sinxos_event_add_pressing(sinxos_obj_t* obj, sinxos_event_cb_t event_cb);

void sinxos_event_add_long_pressed(sinxos_obj_t* obj, sinxos_event_cb_t event_cb);

// void sinxos_event_add(sinxos_obj_t* obj, sinxos_event_cb_t event_cb, sinxos_gui_event_code_t code);

void sinxos_event_add_with_data(sinxos_obj_t* obj, sinxos_event_cb_t event_cb, sinxos_gui_event_code_t code, void* user_data);


#ifdef __cplusplus
} /*extern "C"*/
#endif