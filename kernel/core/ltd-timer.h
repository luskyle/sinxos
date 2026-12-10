#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#include "ltd-dummy-tick.h"
#include "sinxos/ltd-ll.h"
#include "sinxos/stdint.h"
#include "sinxos/stdbool.h"


#define ltd_NO_TIMER_READY 0xFFFFFFFF


struct _ltd_timer_t;
typedef struct _ltd_timer_t ltd_timer_t;

/**
 * Timers execute this type of functions.
 */
typedef void (*ltd_timer_cb_t)(ltd_timer_t *);

/**
 * Timer handler resume this type of function.
 */
typedef void (*ltd_timer_handler_resume_cb_t)(void * data);

/**
 * Descriptor of a ltd_timer
 */
struct _ltd_timer_t {
    uint32_t period; /**< How often the timer should run*/
    uint32_t last_run; /**< Last time the timer ran*/
    ltd_timer_cb_t timer_cb; /**< Timer function*/
    void * user_data; /**< Custom user data*/
    int32_t repeat_count; /**< 1: One time;  -1 : infinity;  n>0: residual times*/
    uint32_t paused : 1;
    uint32_t auto_delete : 1;
};

typedef struct {
    ltd_ll_t timer_ll; /*Linked list to store the ltd_timers*/

    bool ltd_timer_run;
    uint8_t idle_last;
    bool timer_deleted;
    bool timer_created;
    uint32_t timer_time_until_next;

    bool mutex_lock;
    uint32_t periodic_last_tick;
    uint32_t busy_time;
    uint32_t idle_period_start;
    uint32_t run_cnt;

    ltd_timer_handler_resume_cb_t resume_cb;
    void * resume_data;
} ltd_timer_state_t;



/**
 * Init the ltd_timer module
 */
void _ltd_timer_core_init(void);

/**
 * Deinit the ltd_timer module
 */
void _ltd_timer_core_deinit(void);


/**
 * Call it periodically to handle ltd_timers.
 * @return time till it needs to be run next (in ms)
 */
uint32_t ltd_timer_handler(void);


/**
 * Call it in the super-loop of main() or threads. It will run ltd_timer_handler()
 * with a given period in ms. You can use it with sleep or delay in OS environment.
 * This function is used to simplify the porting.
 * @param period the period for running ltd_timer_handler()
 * @return the time after which it must be called again
 */
static inline uint32_t ltd_timer_handler_run_in_period(uint32_t period)
{
    static uint32_t last_tick = 0;

    if(ltd_tick_elaps(last_tick) >= period) {
        last_tick = ltd_tick_get();
        return ltd_timer_handler();
    }
    return 1;
}

/**
 * Call it in the super-loop of main() or threads. It will automatically call ltd_timer_handler() at the right time.
 * This function is used to simplify the porting.
 */
void ltd_timer_periodic_handler(void);

/**
 * Set the resume callback to the timer handler
 * @param cb the function to call when timer handler is resumed
 * @param data pointer to a resume data
 */
void ltd_timer_handler_set_resume_cb(ltd_timer_handler_resume_cb_t cb, void * data);

/**
 * Create an "empty" timer. It needs to be initialized with at least
 * `ltd_timer_set_cb` and `ltd_timer_set_period`
 * @return pointer to the created timer
 */
ltd_timer_t * ltd_timer_create_basic(void);

/**
 * Create a new ltd_timer
 * @param timer_xcb a callback to call periodically.
 *                 (the 'x' in the argument name indicates that it's not a fully generic function because it not follows
 *                  the `func_name(object, callback, ...)` convention)
 * @param period call period in ms unit
 * @param user_data custom parameter
 * @return pointer to the new timer
 */
ltd_timer_t * ltd_timer_create(ltd_timer_cb_t timer_xcb, uint32_t period, void * user_data);

/**
 * Delete a ltd_timer
 * @param timer pointer to an ltd_timer
 */
void ltd_timer_delete(ltd_timer_t * timer);

/**
 * Pause a timer.
 * @param timer pointer to an ltd_timer
 */
void ltd_timer_pause(ltd_timer_t * timer);

/**
 * Resume a timer.
 * @param timer pointer to an ltd_timer
 */
void ltd_timer_resume(ltd_timer_t * timer);

/**
 * Set the callback to the timer (the function to call periodically)
 * @param timer pointer to a timer
 * @param timer_cb the function to call periodically
 */
void ltd_timer_set_cb(ltd_timer_t * timer, ltd_timer_cb_t timer_cb);

/**
 * Set new period for a ltd_timer
 * @param timer pointer to a ltd_timer
 * @param period the new period
 */
void ltd_timer_set_period(ltd_timer_t * timer, uint32_t period);

/**
 * Make a ltd_timer ready. It will not wait its period.
 * @param timer pointer to a ltd_timer.
 */
void ltd_timer_ready(ltd_timer_t * timer);

/**
 * Set the number of times a timer will repeat.
 * @param timer pointer to a ltd_timer.
 * @param repeat_count -1 : infinity;  0 : stop ;  n>0: residual times
 */
void ltd_timer_set_repeat_count(ltd_timer_t * timer, int32_t repeat_count);

/**
 * Set whether a ltd_timer will be deleted automatically when it is called `repeat_count` times.
 * @param timer pointer to a ltd_timer.
 * @param auto_delete true: auto delete; false: timer will be paused when it is called `repeat_count` times.
 */
void ltd_timer_set_auto_delete(ltd_timer_t * timer, bool auto_delete);

/**
 * Set custom parameter to the ltd_timer.
 * @param timer pointer to a ltd_timer.
 * @param user_data custom parameter
 */
void ltd_timer_set_user_data(ltd_timer_t * timer, void * user_data);

/**
 * Reset a ltd_timer.
 * It will be called the previously set period milliseconds later.
 * @param timer pointer to a ltd_timer.
 */
void ltd_timer_reset(ltd_timer_t * timer);

/**
 * Enable or disable the whole ltd_timer handling
 * @param en true: ltd_timer handling is running, false: ltd_timer handling is suspended
 */
void ltd_timer_enable(bool en);

/**
 * Get idle percentage
 * @return the ltd_timer idle in percentage
 */
uint32_t ltd_timer_get_idle(void);

/**
 * Get the time remaining until the next timer will run
 * @return the time remaining in ms
 */
uint32_t ltd_timer_get_time_until_next(void);

/**
 * Iterate through the timers
 * @param timer NULL to start iteration or the previous return value to get the next timer
 * @return the next timer or NULL if there is no more timer
 */
ltd_timer_t * ltd_timer_get_next(ltd_timer_t * timer);

/**
 * Get the user_data passed when the timer was created
 * @param timer pointer to the ltd_timer
 * @return pointer to the user_data
 */
static inline void * ltd_timer_get_user_data(ltd_timer_t * timer)
{
    return timer->user_data;
}

/**
 * Get the pause state of a timer
 * @param timer pointer to a ltd_timer
 * @return true: timer is paused; false: timer is running
 */
static inline bool ltd_timer_get_paused(ltd_timer_t * timer)
{
    return timer->paused;
}



#ifdef __cplusplus
} /*extern "C"*/
#endif
