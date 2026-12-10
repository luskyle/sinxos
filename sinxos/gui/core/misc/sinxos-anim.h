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
#include "sinxos/stdint.h"
#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/gui/core/misc/sinxos-gui-types.h"
#include "sinxos/sinxos-ll.h"
#include "sinxos/math/math.h"
#include "kernel/core/sinxos-timer.h"

/*********************
 *      DEFINES
 *********************/

#define CONFIG_ANIM_REPEAT_INFINITE      0xFFFF
#define CONFIG_ANIM_PLAYTIME_INFINITE    0xFFFFFFFF

/*
 * Macros used to set cubic-bezier anim parameter.
 * Parameters come from https://easings.net/
 *
 * Usage:
 *
 * sinxos_anim_t a;
 * sinxos_anim_init(&a);
 * ...
 * sinxos_anim_set_path_cb(&a, sinxos_anim_path_custom_bezier3);
 * SINXOS_ANIM_SET_EASE_IN_SINE(&a); //Set cubic-bezier anim parameter to easeInSine
 * ...
 * sinxos_anim_start(&a);
 */

#define SINXOS_BEZIER_VAL_SHIFT 10 /**< log2(SINXOS_BEZIER_VAL_MAX): used to normalize up scaled values*/
#define SINXOS_BEZIER_VAL_MAX (1L << SINXOS_BEZIER_VAL_SHIFT) /**< Max time in Bezier functions (not [0..1] to use integers)*/
#define SINXOS_BEZIER_VAL_FLOAT(f) ((int32_t)((f) * SINXOS_BEZIER_VAL_MAX)) /**< Convert const float number cubic-bezier values to fix-point value*/

#define _PARA(a, x1, y1, x2, y2) ((a)->parameter.bezier3 =                                  \
(struct _sinxos_anim_bezier3_para_t) {                      \
    SINXOS_BEZIER_VAL_FLOAT(x1), SINXOS_BEZIER_VAL_FLOAT(y1),   \
    SINXOS_BEZIER_VAL_FLOAT(x2), SINXOS_BEZIER_VAL_FLOAT(y2) }  \
                                 )

#define SINXOS_ANIM_SET_EASE_IN_SINE(a) _PARA(a, 0.12, 0, 0.39, 0)
#define SINXOS_ANIM_SET_EASE_OUT_SINE(a) _PARA(a, 0.61, 1, 0.88, 1)
#define SINXOS_ANIM_SET_EASE_IN_OUT_SINE(a) _PARA(a, 0.37, 0, 0.63, 1)
#define SINXOS_ANIM_SET_EASE_IN_QUAD(a) _PARA(a, 0.11, 0, 0.5, 0)
#define SINXOS_ANIM_SET_EASE_OUT_QUAD(a) _PARA(a, 0.5, 1, 0.89, 1)
#define SINXOS_ANIM_SET_EASE_IN_OUT_QUAD(a) _PARA(a, 0.45, 0, 0.55, 1)
#define SINXOS_ANIM_SET_EASE_IN_CUBIC(a) _PARA(a, 0.32, 0, 0.67, 0)
#define SINXOS_ANIM_SET_EASE_OUT_CUBIC(a) _PARA(a, 0.33, 1, 0.68, 1)
#define SINXOS_ANIM_SET_EASE_IN_OUT_CUBIC(a) _PARA(a, 0.65, 0, 0.35, 1)
#define SINXOS_ANIM_SET_EASE_IN_QUART(a) _PARA(a, 0.5, 0, 0.75, 0)
#define SINXOS_ANIM_SET_EASE_OUT_QUART(a) _PARA(a, 0.25, 1, 0.5, 1)
#define SINXOS_ANIM_SET_EASE_IN_OUT_QUART(a) _PARA(a, 0.76, 0, 0.24, 1)
#define SINXOS_ANIM_SET_EASE_IN_QUINT(a) _PARA(a, 0.64, 0, 0.78, 0)
#define SINXOS_ANIM_SET_EASE_OUT_QUINT(a) _PARA(a, 0.22, 1, 0.36, 1)
#define SINXOS_ANIM_SET_EASE_IN_OUT_QUINT(a) _PARA(a, 0.83, 0, 0.17, 1)
#define SINXOS_ANIM_SET_EASE_IN_EXPO(a) _PARA(a, 0.7, 0, 0.84, 0)
#define SINXOS_ANIM_SET_EASE_OUT_EXPO(a) _PARA(a, 0.16, 1, 0.3, 1)
#define SINXOS_ANIM_SET_EASE_IN_OUT_EXPO(a) _PARA(a, 0.87, 0, 0.13, 1)
#define SINXOS_ANIM_SET_EASE_IN_CIRC(a) _PARA(a, 0.55, 0, 1, 0.45)
#define SINXOS_ANIM_SET_EASE_OUT_CIRC(a) _PARA(a, 0, 0.55, 0.45, 1)
#define SINXOS_ANIM_SET_EASE_IN_OUT_CIRC(a) _PARA(a, 0.85, 0, 0.15, 1)
#define SINXOS_ANIM_SET_EASE_IN_BACK(a) _PARA(a, 0.36, 0, 0.66, -0.56)
#define SINXOS_ANIM_SET_EASE_OUT_BACK(a) _PARA(a, 0.34, 1.56, 0.64, 1)
#define SINXOS_ANIM_SET_EASE_IN_OUT_BACK(a) _PARA(a, 0.68, -0.6, 0.32, 1.6)

SINXOS_EXPORT_CONST_INT(CONFIG_ANIM_REPEAT_INFINITE);
SINXOS_EXPORT_CONST_INT(CONFIG_ANIM_PLAYTIME_INFINITE);

/**********************
 *      TYPEDEFS
 **********************/

/** Can be used to indicate if animations are enabled or disabled in a case*/
typedef enum {
    SINXOS_ANIM_OFF,
    SINXOS_ANIM_ON,
} sinxos_anim_enable_t;

typedef struct {
    bool anim_list_changed;
    bool anim_run_round;
    sinxos_timer_t * timer;
    sinxos_ll_t anim_ll;
} sinxos_anim_state_t;

/** Get the current value during an animation*/
typedef int32_t (*sinxos_anim_path_cb_t)(const sinxos_anim_t *);

/** Generic prototype of "animator" functions.
 * First parameter is the variable to animate.
 * Second parameter is the value to set.
 * Compatible with `lv_xxx_set_yyy(obj, value)` functions
 * The `x` in `_xcb_t` means it's not a fully generic prototype because
 * it doesn't receive `sinxos_anim_t *` as its first argument*/
typedef void (*sinxos_anim_exec_xcb_t)(void *, int32_t);

/** Same as `sinxos_anim_exec_xcb_t` but receives `sinxos_anim_t *` as the first parameter.
 * It's more consistent but less convenient. Might be used by binding generator functions.*/
typedef void (*sinxos_anim_custom_exec_cb_t)(sinxos_anim_t *, int32_t);

/** Callback to call when the animation is ready*/
typedef void (*sinxos_anim_completed_cb_t)(sinxos_anim_t *);

/** Callback to call when the animation really stars (considering `delay`)*/
typedef void (*sinxos_anim_start_cb_t)(sinxos_anim_t *);

/** Callback used when the animation values are relative to get the current value*/
typedef int32_t (*sinxos_anim_get_value_cb_t)(sinxos_anim_t *);

/** Callback used when the animation is deleted*/
typedef void (*sinxos_anim_deleted_cb_t)(sinxos_anim_t *);

typedef struct _sinxos_anim_bezier3_para_t {
    int16_t x1;
    int16_t y1;
    int16_t x2;
    int16_t y2;
}sinxos_anim_bezier3_para_t; /**< Parameter used when path is custom_bezier*/

/** Describes an animation*/
struct _sinxos_anim_t {
    void * var;                                 /**<Variable to animate*/
    sinxos_anim_exec_xcb_t exec_cb;                 /**< Function to execute to animate*/
    sinxos_anim_custom_exec_cb_t custom_exec_cb;/**< Function to execute to animate, same purpose as exec_cb but different parameters*/
    sinxos_anim_start_cb_t start_cb;         /**< Call it when the animation is starts (considering `delay`)*/
    sinxos_anim_completed_cb_t completed_cb; /**< Call it when the animation is fully completed*/
    sinxos_anim_deleted_cb_t deleted_cb;     /**< Call it when the animation is deleted*/
    sinxos_anim_get_value_cb_t get_value_cb; /**< Get the current value in relative mode*/
    void * user_data;                    /**< Custom user data*/
    sinxos_anim_path_cb_t path_cb;         /**< Describe the path (curve) of animations*/
    int32_t start_value;               /**< Start value*/
    int32_t current_value;             /**< Current value*/
    int32_t end_value;                 /**< End value*/
    int32_t duration;                /**< Animation time in ms*/
    int32_t act_time;            /**< Current time in animation. Set to negative to make delay.*/
    uint32_t playback_delay;     /**< Wait before play back*/
    uint32_t playback_duration;      /**< Duration of playback animation*/
    uint32_t repeat_delay;       /**< Wait before repeat*/
    uint16_t repeat_cnt;         /**< Repeat count for the animation*/

    union _sinxos_anim_path_para_t {
        sinxos_anim_bezier3_para_t bezier3; /**< Parameter used when path is custom_bezier*/
    } parameter;

    uint8_t early_apply  : 1;    /**< 1: Apply start value immediately even is there is `delay`*/

    /*Animation system use these - user shouldn't set*/
    uint32_t last_timer_run;
    uint8_t playback_now : 1; /**< Play back is in progress*/
    uint8_t run_round : 1;    /**< Indicates the animation has run in this round*/
    uint8_t start_cb_called : 1;    /**< Indicates that the `start_cb` was already called*/
};

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Init the animation module
 */
void _sinxos_anim_core_init(void);

/**
 * Deinit the animation module
 */
void _sinxos_anim_core_deinit(void);

/**
 * Initialize an animation variable.
 * E.g.:
 * sinxos_anim_t a;
 * sinxos_anim_init(&a);
 * lv_anim_set_...(&a);
 * sinxos_anim_start(&a);
 * @param a     pointer to an `sinxos_anim_t` variable to initialize
 */
void sinxos_anim_init(sinxos_anim_t * a);

/**
 * Set a variable to animate
 * @param a     pointer to an initialized `sinxos_anim_t` variable
 * @param var   pointer to a variable to animate
 */
static inline void sinxos_anim_set_var(sinxos_anim_t * a, void * var)
{
    a->var = var;
}

/**
 * Set a function to animate `var`
 * @param a         pointer to an initialized `sinxos_anim_t` variable
 * @param exec_cb   a function to execute during animation
 *                  LVGL's built-in functions can be used.
 *                  E.g. sinxos_obj_set_x
 */
static inline void sinxos_anim_set_exec_cb(sinxos_anim_t * a, sinxos_anim_exec_xcb_t exec_cb)
{
    a->exec_cb = exec_cb;
}

/**
 * Set the duration of an animation
 * @param a         pointer to an initialized `sinxos_anim_t` variable
 * @param duration  duration of the animation in milliseconds
 */
static inline void sinxos_anim_set_duration(sinxos_anim_t * a, uint32_t duration)
{
    a->duration = duration;
}

/**
 * Legacy `sinxos_anim_set_time` API will be removed soon, use `sinxos_anim_set_duration` instead.
 */
static inline void sinxos_anim_set_time(sinxos_anim_t * a, uint32_t duration)
{
    sinxos_anim_set_duration(a, duration);
}

/**
 * Set a delay before starting the animation
 * @param a         pointer to an initialized `sinxos_anim_t` variable
 * @param delay     delay before the animation in milliseconds
 */
static inline void sinxos_anim_set_delay(sinxos_anim_t * a, uint32_t delay)
{
    a->act_time = -(int32_t)(delay);
}

/**
 * Set the start and end values of an animation
 * @param a         pointer to an initialized `sinxos_anim_t` variable
 * @param start     the start value
 * @param end       the end value
 */
static inline void sinxos_anim_set_values(sinxos_anim_t * a, int32_t start, int32_t end)
{
    a->start_value = start;
    a->current_value = INT32_MIN;
    a->end_value = end;
}

/**
 * Similar to `sinxos_anim_set_exec_cb` but `sinxos_anim_custom_exec_cb_t` receives
 * `sinxos_anim_t * ` as its first parameter instead of `void *`.
 * This function might be used when LVGL is bound to other languages because
 * it's more consistent to have `sinxos_anim_t *` as first parameter.
 * @param a         pointer to an initialized `sinxos_anim_t` variable
 * @param exec_cb   a function to execute.
 */
static inline void sinxos_anim_set_custom_exec_cb(sinxos_anim_t * a, sinxos_anim_custom_exec_cb_t exec_cb)
{
    a->custom_exec_cb = exec_cb;
}

/**
 * Set the path (curve) of the animation.
 * @param a         pointer to an initialized `sinxos_anim_t` variable
 * @param path_cb a function to set the current value of the animation.
 */
static inline void sinxos_anim_set_path_cb(sinxos_anim_t * a, sinxos_anim_path_cb_t path_cb)
{
    a->path_cb = path_cb;
}

/**
 * Set a function call when the animation really starts (considering `delay`)
 * @param a         pointer to an initialized `sinxos_anim_t` variable
 * @param start_cb  a function call when the animation starts
 */
static inline void sinxos_anim_set_start_cb(sinxos_anim_t * a, sinxos_anim_start_cb_t start_cb)
{
    a->start_cb = start_cb;
}

/**
 * Set a function to use the current value of the variable and make start and end value
 * relative to the returned current value.
 * @param a             pointer to an initialized `sinxos_anim_t` variable
 * @param get_value_cb  a function call when the animation starts
 */
static inline void sinxos_anim_set_get_value_cb(sinxos_anim_t * a, sinxos_anim_get_value_cb_t get_value_cb)
{
    a->get_value_cb = get_value_cb;
}

/**
 * Set a function call when the animation is completed
 * @param a             pointer to an initialized `sinxos_anim_t` variable
 * @param completed_cb  a function call when the animation is fully completed
 */
static inline void sinxos_anim_set_completed_cb(sinxos_anim_t * a, sinxos_anim_completed_cb_t completed_cb)
{
    a->completed_cb = completed_cb;
}

/**
 * Set a function call when the animation is deleted.
 * @param a         pointer to an initialized `sinxos_anim_t` variable
 * @param deleted_cb  a function call when the animation is deleted
 */
static inline void sinxos_anim_set_deleted_cb(sinxos_anim_t * a, sinxos_anim_deleted_cb_t deleted_cb)
{
    a->deleted_cb = deleted_cb;
}

/**
 * Make the animation to play back to when the forward direction is ready
 * @param a         pointer to an initialized `sinxos_anim_t` variable
 * @param time      the duration of the playback animation in milliseconds. 0: disable playback
 */
static inline void sinxos_anim_set_playback_duration(sinxos_anim_t * a, uint32_t duration)
{
    a->playback_duration = duration;
}

/**
 * Legacy `sinxos_anim_set_playback_time` API will be removed soon, use `sinxos_anim_set_playback_duration` instead.
 */
static inline void sinxos_anim_set_playback_time(sinxos_anim_t * a, uint32_t duration)
{
    sinxos_anim_set_playback_duration(a, duration);
}

/**
 * Make the animation to play back to when the forward direction is ready
 * @param a         pointer to an initialized `sinxos_anim_t` variable
 * @param delay     delay in milliseconds before starting the playback animation.
 */
static inline void sinxos_anim_set_playback_delay(sinxos_anim_t * a, uint32_t delay)
{
    a->playback_delay = delay;
}

/**
 * Make the animation repeat itself.
 * @param a         pointer to an initialized `sinxos_anim_t` variable
 * @param cnt       repeat count or `CONFIG_ANIM_REPEAT_INFINITE` for infinite repetition. 0: to disable repetition.
 */
static inline void sinxos_anim_set_repeat_count(sinxos_anim_t * a, uint16_t cnt)
{
    a->repeat_cnt = cnt;
}

/**
 * Set a delay before repeating the animation.
 * @param a         pointer to an initialized `sinxos_anim_t` variable
 * @param delay     delay in milliseconds before repeating the animation.
 */
static inline void sinxos_anim_set_repeat_delay(sinxos_anim_t * a, uint32_t delay)
{
    a->repeat_delay = delay;
}

/**
 * Set a whether the animation's should be applied immediately or only when the delay expired.
 * @param a         pointer to an initialized `sinxos_anim_t` variable
 * @param en        true: apply the start value immediately in `sinxos_anim_start`;
 *                  false: apply the start value only when `delay` ms is elapsed and the animations really starts
 */
static inline void sinxos_anim_set_early_apply(sinxos_anim_t * a, bool en)
{
    a->early_apply = en;
}

/**
 * Set the custom user data field of the animation.
 * @param a           pointer to an initialized `sinxos_anim_t` variable
 * @param user_data   pointer to the new user_data.
 */
static inline void sinxos_anim_set_user_data(sinxos_anim_t * a, void * user_data)
{
    a->user_data = user_data;
}

/**
 * Set parameter for cubic bezier path
 * @param a         pointer to an initialized `sinxos_anim_t` variable
 * @param x1        first control point
 * @param y1
 * @param y1        second control point
 */
static inline void sinxos_anim_set_bezier3_param(sinxos_anim_t * a, int16_t x1, int16_t y1, int16_t x2, int16_t y2)
{
    struct _sinxos_anim_bezier3_para_t * para = &a->parameter.bezier3;

    para->x1 = x1;
    para->x2 = x2;
    para->y1 = y1;
    para->y2 = y2;
}

/**
 * Create an animation
 * @param a         an initialized 'anim_t' variable. Not required after call.
 * @return          pointer to the created animation (different from the `a` parameter)
 */
sinxos_anim_t * sinxos_anim_start(const sinxos_anim_t * a);

/**
 * Get a delay before starting the animation
 * @param a pointer to an initialized `sinxos_anim_t` variable
 * @return delay before the animation in milliseconds
 */
static inline uint32_t sinxos_anim_get_delay(const sinxos_anim_t * a)
{
    return -a->act_time;
}

/**
 * Get the time used to play the animation.
 * @param a pointer to an animation.
 * @return the play time in milliseconds.
 */
uint32_t sinxos_anim_get_playtime(const sinxos_anim_t * a);

/**
 * Get the duration of an animation
 * @param a         pointer to an initialized `sinxos_anim_t` variable
 * @return the duration of the animation in milliseconds
 */
static inline uint32_t sinxos_anim_get_time(const sinxos_anim_t * a)
{
    return a->duration;
}

/**
 * Get the repeat count of the animation.
 * @param a         pointer to an initialized `sinxos_anim_t` variable
 * @return the repeat count or `CONFIG_ANIM_REPEAT_INFINITE` for infinite repetition. 0: disabled repetition.
 */
static inline uint16_t sinxos_anim_get_repeat_count(const sinxos_anim_t * a)
{
    return a->repeat_cnt;
}

/**
 * Get the user_data field of the animation
 * @param   a pointer to an initialized `sinxos_anim_t` variable
 * @return  the pointer to the custom user_data of the animation
 */
static inline void * sinxos_anim_get_user_data(const sinxos_anim_t * a)
{
    return a->user_data;
}

/**
 * Delete animation(s) of a variable with a given animator function
 * @param var       pointer to variable
 * @param exec_cb   a function pointer which is animating 'var',
 *                  or NULL to ignore it and delete all the animations of 'var
 * @return          true: at least 1 animation is deleted, false: no animation is deleted
 */
bool sinxos_anim_delete(void * var, sinxos_anim_exec_xcb_t exec_cb);

/**
 * Delete all the animations
 */
void sinxos_anim_delete_all(void);

/**
 * Get the animation of a variable and its `exec_cb`.
 * @param var       pointer to variable
 * @param exec_cb   a function pointer which is animating 'var', or NULL to return first matching 'var'
 * @return          pointer to the animation.
 */
sinxos_anim_t * sinxos_anim_get(void * var, sinxos_anim_exec_xcb_t exec_cb);

/**
 * Get global animation refresher timer.
 * @return pointer to the animation refresher timer.
 */
sinxos_timer_t * sinxos_anim_get_timer(void);

/**
 * Delete an animation by getting the animated variable from `a`.
 * Only animations with `exec_cb` will be deleted.
 * This function exists because it's logical that all anim. functions receives an
 * `sinxos_anim_t` as their first parameter. It's not practical in C but might make
 * the API more consequent and makes easier to generate bindings.
 * @param a         pointer to an animation.
 * @param exec_cb   a function pointer which is animating 'var',
 *                  or NULL to ignore it and delete all the animations of 'var
 * @return          true: at least 1 animation is deleted, false: no animation is deleted
 */
static inline bool sinxos_anim_custom_delete(sinxos_anim_t * a, sinxos_anim_custom_exec_cb_t exec_cb)
{
    return sinxos_anim_delete(a ? a->var : NULL, (sinxos_anim_exec_xcb_t)exec_cb);
}

/**
 * Get the animation of a variable and its `exec_cb`.
 * This function exists because it's logical that all anim. functions receives an
 * `sinxos_anim_t` as their first parameter. It's not practical in C but might make
 * the API more consequent and makes easier to generate bindings.
 * @param a         pointer to an animation.
 * @param exec_cb   a function pointer which is animating 'var', or NULL to return first matching 'var'
 * @return          pointer to the animation.
 */
static inline sinxos_anim_t * sinxos_anim_custom_get(sinxos_anim_t * a, sinxos_anim_custom_exec_cb_t exec_cb)
{
    return sinxos_anim_get(a ? a->var : NULL, (sinxos_anim_exec_xcb_t)exec_cb);
}

/**
 * Get the number of currently running animations
 * @return      the number of running animations
 */
uint16_t sinxos_anim_count_running(void);

/**
 * Store the speed as a special value which can be used as time in animations.
 * It will be converted to time internally based on the start and end values
 * @param speed         the speed of the animation in with unit / sec resolution in 0..10k range
 * @return              a special value which can be used as an animation time
 */
uint32_t sinxos_anim_speed(uint32_t speed);

/**
 * Store the speed as a special value which can be used as time in animations.
 * It will be converted to time internally based on the start and end values
 * @param speed         the speed of the animation in as unit / sec resolution in 0..10k range
 * @param min_time      the minimum time in 0..10k range
 * @param max_time      the maximum time in 0..10k range
 * @return              a special value in where all three values are stored and can be used as an animation time
 * @note                internally speed is stored as 10 unit/sec
 * @note                internally min/max_time are stored with 10 ms unit
 *
 */
uint32_t sinxos_anim_speed_clamped(uint32_t speed, uint32_t min_time, uint32_t max_time);

/**
 * Manually refresh the state of the animations.
 * Useful to make the animations running in a blocking process where
 * `sinxos_timer_handler` can't run for a while.
 * Shouldn't be used directly because it is called in `sinxos_refr_now()`.
 */
void sinxos_anim_refr_now(void);

/**
 * Calculate the current value of an animation applying linear characteristic
 * @param a     pointer to an animation
 * @return      the current value to set
 */
int32_t sinxos_anim_path_linear(const sinxos_anim_t * a);

/**
 * Calculate the current value of an animation slowing down the start phase
 * @param a     pointer to an animation
 * @return      the current value to set
 */
int32_t sinxos_anim_path_ease_in(const sinxos_anim_t * a);

/**
 * Calculate the current value of an animation slowing down the end phase
 * @param a     pointer to an animation
 * @return      the current value to set
 */
int32_t sinxos_anim_path_ease_out(const sinxos_anim_t * a);

/**
 * Calculate the current value of an animation applying an "S" characteristic (cosine)
 * @param a     pointer to an animation
 * @return      the current value to set
 */
int32_t sinxos_anim_path_ease_in_out(const sinxos_anim_t * a);

/**
 * Calculate the current value of an animation with overshoot at the end
 * @param a     pointer to an animation
 * @return      the current value to set
 */
int32_t sinxos_anim_path_overshoot(const sinxos_anim_t * a);

/**
 * Calculate the current value of an animation with 3 bounces
 * @param a     pointer to an animation
 * @return      the current value to set
 */
int32_t sinxos_anim_path_bounce(const sinxos_anim_t * a);

/**
 * Calculate the current value of an animation applying step characteristic.
 * (Set end value on the end of the animation)
 * @param a     pointer to an animation
 * @return      the current value to set
 */
int32_t sinxos_anim_path_step(const sinxos_anim_t * a);

/**
 * A custom cubic bezier animation path, need to specify cubic-parameters in a->parameter.bezier3
 * @param a     pointer to an animation
 * @return      the current value to set
 */
int32_t sinxos_anim_path_custom_bezier3(const sinxos_anim_t * a);


#ifdef __cplusplus
} /*extern "C"*/
#endif
