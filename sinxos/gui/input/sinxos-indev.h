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

#include "kernel/core/sinxos-timer.h"
#include "sinxos/gui/core/sinxos-group.h"
#include "sinxos/gui/core/misc/sinxos-area.h"
#include "sinxos/gui/core/misc/sinxos-anim.h"
#include "sinxos/gui/events/sinxos-base-event.h"


struct _sinxos_indev_t;
typedef struct _sinxos_indev_t sinxos_indev_t;

struct _sinxos_indev_data_t;
typedef struct _sinxos_indev_data_t sinxos_indev_data_t;


typedef void (*sinxos_indev_read_cb_t)(sinxos_indev_t * indev, sinxos_indev_data_t * data);


/** Possible input device types*/
typedef enum {
    SINXOS_INDEV_TYPE_NONE,    /**< Uninitialized state*/
    SINXOS_INDEV_TYPE_POINTER, /**< Touch pad, mouse, external button*/
    SINXOS_INDEV_TYPE_KEYPAD,  /**< Keypad or keyboard*/
    SINXOS_INDEV_TYPE_BUTTON,  /**< External (hardware button) which is assigned to a specific point of the screen*/
    SINXOS_INDEV_TYPE_ENCODER, /**< Encoder with only Left, Right turn and a Button*/
} sinxos_indev_type_t;

/** States for input devices*/
typedef enum {
    SINXOS_INDEV_STATE_RELEASED = 0,
    SINXOS_INDEV_STATE_PRESSED
} sinxos_indev_state_t;

typedef enum {
    SINXOS_INDEV_MODE_NONE = 0,
    SINXOS_INDEV_MODE_TIMER,
    SINXOS_INDEV_MODE_EVENT,
} sinxos_indev_mode_t;


struct _sinxos_indev_t {
    /**< Input device type*/
    sinxos_indev_type_t type;

    /**< Function pointer to read input device data.*/
    sinxos_indev_read_cb_t read_cb;

    sinxos_indev_state_t state; /**< Current state of the input device.*/
    sinxos_indev_mode_t mode;

    /*Flags*/
    uint8_t long_pr_sent : 1;
    uint8_t reset_query : 1;
    uint8_t disabled : 1;
    uint8_t wait_until_release : 1;

    uint32_t pr_timestamp;         /**< Pressed time stamp*/
    uint32_t longpr_rep_timestamp; /**< Long press repeat time stamp*/

    void * driver_data;
    void * user_data;

    /**< Pointer to the assigned display*/
    sinxos_display_t * disp;

    /**< Timer to periodically read the input device*/
    sinxos_timer_t * read_timer;

    /**< Number of pixels to slide before actually drag the object*/
    uint8_t scroll_limit;

    /**< Drag throw slow-down in [%]. Greater value means faster slow-down*/
    uint8_t scroll_throw;

    /**< At least this difference should be between two points to evaluate as gesture*/
    uint8_t gesture_min_velocity;

    /**< At least this difference should be to send a gesture*/
    uint8_t gesture_limit;

    /**< Long press time in milliseconds*/
    uint16_t long_press_time;

    /**< Repeated trigger period in long press [ms]*/
    uint16_t long_press_repeat_time;

    struct {
        /*Pointer and button data*/
        sinxos_point_t act_point; /**< Current point of input device.*/
        sinxos_point_t last_point; /**< Last point of input device.*/
        sinxos_point_t last_raw_point; /**< Last point read from read_cb. */
        sinxos_point_t vect; /**< Difference between `act_point` and `last_point`.*/
        sinxos_point_t scroll_sum; /*Count the dragged pixels to check SINXOS_INDEV_DEF_SCROLL_LIMIT*/
        sinxos_point_t scroll_throw_vect;
        sinxos_point_t scroll_throw_vect_ori;
        sinxos_obj_t * act_obj;      /*The object being pressed*/
        sinxos_obj_t * last_obj;     /*The last object which was pressed*/
        sinxos_obj_t * scroll_obj;   /*The object being scrolled*/
        sinxos_obj_t * last_pressed; /*The lastly pressed object*/
        sinxos_area_t scroll_area;
        sinxos_point_t gesture_sum; /*Count the gesture pixels to check SINXOS_INDEV_DEF_GESTURE_LIMIT*/

        /*Flags*/
        sinxos_dir_t scroll_dir : 4;
        sinxos_dir_t gesture_dir : 4;
        uint8_t gesture_sent : 1;
    } pointer;

    struct {
        /*Keypad data*/
        sinxos_indev_state_t last_state;
        uint32_t last_key;
    } keypad;

    sinxos_obj_t * cursor;     /**< Cursor for SINXOS_INPUT_TYPE_POINTER*/
    sinxos_group_t * group;   /**< Keypad destination group*/
    const sinxos_point_t * btn_points; /**< Array points assigned to the button ()screen will be pressed here by the buttons*/

    sinxos_event_list_t event_list;
    sinxos_anim_t * scroll_throw_anim;
};


/** Data structure passed to an input driver to fill*/
struct _sinxos_indev_data_t{
    sinxos_point_t point; /**< For SINXOS_INDEV_TYPE_POINTER the currently pressed point*/
    uint32_t key;     /**< For SINXOS_INDEV_TYPE_KEYPAD the currently pressed key*/
    uint32_t btn_id;  /**< For SINXOS_INDEV_TYPE_BUTTON the currently pressed button*/
    int16_t enc_diff; /**< For SINXOS_INDEV_TYPE_ENCODER number of steps since the previous read*/

    sinxos_indev_state_t state; /**< SINXOS_INDEV_STATE_RELEASED or SINXOS_INDEV_STATE_PRESSED*/
    bool continue_reading;  /**< If set to true, the read callback is invoked again*/
};


/**********************
 * GLOBAL PROTOTYPES
 **********************/

sinxos_indev_t * sinxos_indev_create(void);

/**
 * Remove the provided input device. Make sure not to use the provided input device afterwards anymore.
 * @param indev pointer to delete
 */
void sinxos_indev_delete(sinxos_indev_t * indev);

/**
 * Get the next input device.
 * @param indev pointer to the current input device. NULL to initialize.
 * @return the next input device or NULL if there are no more. Provide the first input device when
 * the parameter is NULL
 */
sinxos_indev_t * sinxos_indev_get_next(sinxos_indev_t * indev);

/**
 * Read data from an input device.
 * @param indev pointer to an input device
 */
void sinxos_indev_read(sinxos_indev_t * indev);

/**
 * Called periodically to read the input devices
 * @param timer pointer to a timer to read
 */
void sinxos_indev_read_timer_cb(sinxos_timer_t * timer);

/**
 * Enable or disable one or all input devices (default enabled)
 * @param indev pointer to an input device or NULL to enable/disable all of them
 * @param en true to enable, false to disable
 */
void sinxos_indev_enable(sinxos_indev_t * indev, bool en);

/**
 * Get the currently processed input device. Can be used in action functions too.
 * @return pointer to the currently processed input device or NULL if no input device processing
 * right now
 */
sinxos_indev_t * sinxos_indev_active(void);

/**
 * Set the type of an input device
 * @param indev pointer to an input device
 * @param indev_type the type of the input device from `sinxos_indev_type_t` (`SINXOS_INDEV_TYPE_...`)
 */
void sinxos_indev_set_type(sinxos_indev_t * indev, sinxos_indev_type_t indev_type);

void sinxos_indev_set_read_cb(sinxos_indev_t * indev,  sinxos_indev_read_cb_t read_cb);

void sinxos_indev_set_user_data(sinxos_indev_t * indev, void * user_data);

void sinxos_indev_set_driver_data(sinxos_indev_t * indev, void * driver_data);

/**
 * Get the type of an input device
 * @param indev pointer to an input device
 * @return the type of the input device from `sinxos_hal_indev_type_t` (`SINXOS_INDEV_TYPE_...`)
 */
sinxos_indev_type_t sinxos_indev_get_type(const sinxos_indev_t * indev);

sinxos_indev_read_cb_t sinxos_indev_get_read_cb(sinxos_indev_t * indev);

sinxos_indev_state_t sinxos_indev_get_state(const sinxos_indev_t * indev);

sinxos_group_t * sinxos_indev_get_group(const sinxos_indev_t * indev);

void sinxos_indev_set_display(sinxos_indev_t * indev, struct _sinxos_display_t * disp);

sinxos_display_t * sinxos_indev_get_display(const sinxos_indev_t * indev);

void * sinxos_indev_get_user_data(const sinxos_indev_t * indev);

void * sinxos_indev_get_driver_data(const sinxos_indev_t * indev);

/**
 * Reset one or all input devices
 * @param indev pointer to an input device to reset or NULL to reset all of them
 * @param obj pointer to an object which triggers the reset.
 */
void sinxos_indev_reset(sinxos_indev_t * indev, sinxos_obj_t * obj);

/**
 * Reset the long press state of an input device
 * @param indev pointer to an input device
 */
void sinxos_indev_reset_long_press(sinxos_indev_t * indev);

/**
 * Set a cursor for a pointer input device (for SINXOS_INPUT_TYPE_POINTER and SINXOS_INPUT_TYPE_BUTTON)
 * @param indev pointer to an input device
 * @param cur_obj pointer to an object to be used as cursor
 */
void sinxos_indev_set_cursor(sinxos_indev_t * indev, sinxos_obj_t * cur_obj);

/**
 * Set a destination group for a keypad input device (for SINXOS_INDEV_TYPE_KEYPAD)
 * @param indev pointer to an input device
 * @param group pointer to a group
 */
void sinxos_indev_set_group(sinxos_indev_t * indev, sinxos_group_t * group);

/**
 * Set the an array of points for SINXOS_INDEV_TYPE_BUTTON.
 * These points will be assigned to the buttons to press a specific point on the screen
 * @param indev pointer to an input device
 * @param points array of points
 */
void sinxos_indev_set_button_points(sinxos_indev_t * indev, const sinxos_point_t points[]);

/**
 * Get the last point of an input device (for SINXOS_INDEV_TYPE_POINTER and SINXOS_INDEV_TYPE_BUTTON)
 * @param indev pointer to an input device
 * @param point pointer to a point to store the result
 */
void sinxos_indev_get_point(const sinxos_indev_t * indev, sinxos_point_t * point);

/**
* Get the current gesture direct
* @param indev pointer to an input device
* @return current gesture direct
*/
sinxos_dir_t sinxos_indev_get_gesture_dir(const sinxos_indev_t * indev);

/**
 * Get the last pressed key of an input device (for SINXOS_INDEV_TYPE_KEYPAD)
 * @param indev pointer to an input device
 * @return the last pressed key (0 on error)
 */
uint32_t sinxos_indev_get_key(const sinxos_indev_t * indev);

/**
 * Check the current scroll direction of an input device (for SINXOS_INDEV_TYPE_POINTER and
 * SINXOS_INDEV_TYPE_BUTTON)
 * @param indev pointer to an input device
 * @return SINXOS_DIR_NONE: no scrolling now
 *         SINXOS_DIR_HOR/VER
 */
sinxos_dir_t sinxos_indev_get_scroll_dir(const sinxos_indev_t * indev);

/**
 * Get the currently scrolled object (for SINXOS_INDEV_TYPE_POINTER and
 * SINXOS_INDEV_TYPE_BUTTON)
 * @param indev pointer to an input device
 * @return pointer to the currently scrolled object or NULL if no scrolling by this indev
 */
sinxos_obj_t * sinxos_indev_get_scroll_obj(const sinxos_indev_t * indev);

/**
 * Get the movement vector of an input device (for SINXOS_INDEV_TYPE_POINTER and
 * SINXOS_INDEV_TYPE_BUTTON)
 * @param indev pointer to an input device
 * @param point pointer to a point to store the types.pointer.vector
 */
void sinxos_indev_get_vect(const sinxos_indev_t * indev, sinxos_point_t * point);

/**
 * Do nothing until the next release
 * @param indev pointer to an input device
 */
void sinxos_indev_wait_release(sinxos_indev_t * indev);

/**
 * Gets a pointer to the currently active object in the currently processed input device.
 * @return pointer to currently active object or NULL if no active object
 */
sinxos_obj_t * sinxos_indev_get_active_obj(void);

/**
 * Get a pointer to the indev read timer to
 * modify its parameters with `sinxos_timer_...` functions.
 * @param indev pointer to an input device
 * @return pointer to the indev read refresher timer. (NULL on error)
 */
sinxos_timer_t * sinxos_indev_get_read_timer(sinxos_indev_t * indev);

/**
* Set the input device's event model: event-driven mode or timer mode.
* @param indev pointer to an input device
* @param mode the mode of input device
*/
void sinxos_indev_set_mode(sinxos_indev_t * indev, sinxos_indev_mode_t mode);

/**
 * Get the input device's running mode.
 * @param indev pointer to an input device
 * @return the running mode for the specified input device.
 */
sinxos_indev_mode_t sinxos_indev_get_mode(sinxos_indev_t * indev);

/**
 * Search the most top, clickable object by a point
 * @param obj pointer to a start object, typically the screen
 * @param point pointer to a point for searching the most top child
 * @return pointer to the found object or NULL if there was no suitable object
 */
sinxos_obj_t * sinxos_indev_search_obj(sinxos_obj_t * obj, sinxos_point_t * point);

/**
 * Add an event handler to the indev
 * @param indev          pointer to an indev
 * @param event_cb      an event callback
 * @param filter        event code to react or `GUI_EVENT_ALL`
 * @param user_data     optional user_data
 */
void sinxos_indev_add_event_cb(sinxos_indev_t * indev, sinxos_event_cb_t event_cb, sinxos_gui_event_code_t filter, void * user_data);

/**
 * Get the number of event attached to an indev
 * @param indev          pointer to an indev
 * @return              number of events
 */
uint32_t sinxos_indev_get_event_count(sinxos_indev_t * indev);

/**
 * Get an event descriptor for an event
 * @param indev          pointer to an indev
 * @param index         the index of the event
 * @return              the event descriptor
 */
sinxos_event_t * sinxos_indev_get_event_dsc(sinxos_indev_t * indev, uint32_t index);

/**
 * Remove an event
 * @param indev         pointer to an indev
 * @param index         the index of the event to remove
 * @return              true: and event was removed; false: no event was removed
 */
bool sinxos_indev_remove_event(sinxos_indev_t * indev, uint32_t index);

/**
 * Remove an event_cb with user_data
 * @param indev         pointer to a indev
 * @param event_cb      the event_cb of the event to remove
 * @param user_data     user_data
 * @return              the count of the event removed
 */
uint32_t sinxos_indev_remove_event_cb_with_user_data(sinxos_indev_t * indev, sinxos_event_cb_t event_cb, void * user_data);

/**
 * Send an event to an indev
 * @param indev         pointer to an indev
 * @param code          an event code. SINXOS_EVENT_...
 * @param param         optional param
 * @return              true: indev wasn't deleted in the event.
 */
bool sinxos_indev_send_event(sinxos_indev_t * indev, sinxos_gui_event_code_t code, void * param);

#ifdef __cplusplus
} /*extern "C"*/
#endif
