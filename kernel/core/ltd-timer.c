
#include "ltd-timer.h"
#include "basic/ltd-mm.h"
#include "ltd-dummy-tick.h"
#include "sinxos-conf.h"
#include "sinxos/stdio.h"


#define IDLE_MEAS_PERIOD 500 /*[ms]*/
#define DEF_PERIOD 500


static ltd_timer_state_t state;

#define timer_ll_p &(state.timer_ll)


static bool ltd_timer_exec(ltd_timer_t * timer);
static uint32_t ltd_timer_time_remaining(ltd_timer_t * timer);
static void ltd_timer_handler_resume(void);



void ltd_timer_core_init(void)
{
    ltd_ll_init(timer_ll_p, sizeof(ltd_timer_t));

    /*Initially enable the ltd_timer handling*/
    ltd_timer_enable(true);
}

uint32_t ltd_timer_handler(void)
{
    printf("begin");

    ltd_timer_state_t * state_p = &state;
    /*Avoid concurrent running of the timer handler*/
    if(state_p->mutex_lock) {
        printf("already running, concurrent calls are not allow, returning");
        return 1;
    }
    state_p->mutex_lock = true;

    if(state_p->ltd_timer_run == false) {
        state_p->mutex_lock = false; /*Release mutex*/
        return 1;
    }

    // ;
    uint32_t handler_start = ltd_tick_get();

    if(handler_start == 0) {
        state.run_cnt++;
        if(state.run_cnt > 100) {
            state.run_cnt = 0;
            printf("It seems ltd_tick_inc() is not called.");
        }
    }

    /*Run all timer from the list*/
    ltd_timer_t * next;
    ltd_timer_t * timer_active;
    ltd_ll_t * timer_head = timer_ll_p;
    do {
        state_p->timer_deleted             = false;
        state_p->timer_created             = false;

        timer_active = ltd_ll_get_head(timer_head);
        while(timer_active) {
            /*The timer might be deleted if it runs only once ('repeat_count = 1')
             *So get next element until the current is surely valid*/
            next = ltd_ll_get_next(timer_head, timer_active);

            if(ltd_timer_exec(timer_active)) {
                /*If a timer was created or deleted then this or the next item might be corrupted*/
                if(state_p->timer_created || state_p->timer_deleted) {
                    printf("Start from the first timer again because a timer was created or deleted");
                    break;
                }
            }

            timer_active = next; /*Load the next timer*/
        }
    } while(timer_active);

    uint32_t time_until_next = ltd_NO_TIMER_READY;
    next = ltd_ll_get_head(timer_head);
    while(next) {
        if(!next->paused) {
            uint32_t delay = ltd_timer_time_remaining(next);
            if(delay < time_until_next)
                time_until_next = delay;
        }

        next = ltd_ll_get_next(timer_head, next); /*Find the next timer*/
    }

    state_p->busy_time += ltd_tick_elaps(handler_start);
    uint32_t idle_period_time = ltd_tick_elaps(state_p->idle_period_start);
    if(idle_period_time >= IDLE_MEAS_PERIOD) {
        state_p->idle_last         = (state_p->busy_time * 100) / idle_period_time;  /*Calculate the busy percentage*/
        state_p->idle_last         = state_p->idle_last > 100 ? 0 : 100 - state_p->idle_last; /*But we need idle time*/
        state_p->busy_time         = 0;
        state_p->idle_period_start = ltd_tick_get();
    }

    state_p->timer_time_until_next = time_until_next;
    state_p->mutex_lock = false; /*Release the mutex*/

    // ;
    return time_until_next;
}

void ltd_timer_periodic_handler(void)
{
    ltd_timer_state_t * state_p = &state;
    if(ltd_tick_elaps(state_p->periodic_last_tick) >= state_p->timer_time_until_next) {
        printf("calling ltd_timer_handler()");
        ltd_timer_handler();
        state_p->periodic_last_tick = ltd_tick_get();
    }
}

ltd_timer_t * ltd_timer_create_basic(void)
{
    return ltd_timer_create(NULL, DEF_PERIOD, NULL);
}

ltd_timer_t * ltd_timer_create(ltd_timer_cb_t timer_xcb, uint32_t period, void * user_data)
{
    ltd_timer_t * new_timer = NULL;

    new_timer = ltd_ll_ins_head(timer_ll_p);
    assert(new_timer);
    if(new_timer == NULL) return NULL;

    new_timer->period = period;
    new_timer->timer_cb = timer_xcb;
    new_timer->repeat_count = -1;
    new_timer->paused = 0;
    new_timer->last_run = ltd_tick_get();
    new_timer->user_data = user_data;
    new_timer->auto_delete = true;

    state.timer_created = true;

    ltd_timer_handler_resume();

    return new_timer;
}

void ltd_timer_set_cb(ltd_timer_t * timer, ltd_timer_cb_t timer_cb)
{
    assert(timer);
    timer->timer_cb = timer_cb;
}

void ltd_timer_delete(ltd_timer_t * timer)
{
    ltd_ll_remove(timer_ll_p, timer);
    state.timer_deleted = true;

    free(timer);
}

void ltd_timer_pause(ltd_timer_t * timer)
{
    assert(timer);
    timer->paused = true;
}

void ltd_timer_resume(ltd_timer_t * timer)
{
    assert(timer);
    timer->paused = false;
    ltd_timer_handler_resume();
}

void ltd_timer_set_period(ltd_timer_t * timer, uint32_t period)
{
    assert(timer);
    timer->period = period;
}

void ltd_timer_ready(ltd_timer_t * timer)
{
    assert(timer);
    timer->last_run = ltd_tick_get() - timer->period - 1;
}

void ltd_timer_set_repeat_count(ltd_timer_t * timer, int32_t repeat_count)
{
    assert(timer);
    timer->repeat_count = repeat_count;
}

void ltd_timer_set_auto_delete(ltd_timer_t * timer, bool auto_delete)
{
    assert(timer);
    timer->auto_delete = auto_delete;
}

void ltd_timer_set_user_data(ltd_timer_t * timer, void * user_data)
{
    assert(timer);
    timer->user_data = user_data;
}

void ltd_timer_reset(ltd_timer_t * timer)
{
    assert(timer);
    timer->last_run = ltd_tick_get();
    ltd_timer_handler_resume();
}

void ltd_timer_enable(bool en)
{
    state.ltd_timer_run = en;
    if(en) ltd_timer_handler_resume();
}

void ltd_timer_core_deinit(void)
{
    ltd_timer_enable(false);

    ltd_ll_clear(timer_ll_p);
}

uint32_t ltd_timer_get_idle(void)
{
    return state.idle_last;
}

uint32_t ltd_timer_get_time_until_next(void)
{
    return state.timer_time_until_next;
}

ltd_timer_t * ltd_timer_get_next(ltd_timer_t * timer)
{
    if(timer == NULL) return ltd_ll_get_head(timer_ll_p);
    else return ltd_ll_get_next(timer_ll_p, timer);
}

/**
 * Execute timer if its remaining time is zero
 * @param timer pointer to ltd_timer
 * @return true: execute, false: not executed
 */
static bool ltd_timer_exec(ltd_timer_t * timer)
{
    if(timer->paused) return false;

    bool exec = false;
    if(ltd_timer_time_remaining(timer) == 0) {
        /* Decrement the repeat count before executing the timer_cb.
         * If any timer is deleted `if(timer->repeat_count == 0)` is not executed below
         * but at least the repeat count is zero and the timer can be deleted in the next round*/
        int32_t original_repeat_count = timer->repeat_count;
        if(timer->repeat_count > 0) timer->repeat_count--;
        timer->last_run = ltd_tick_get();
        printf("calling timer callback: %p", *((void **)&timer->timer_cb));

        if(timer->timer_cb && original_repeat_count != 0) timer->timer_cb(timer);

        if(!state.timer_deleted) {
            printf("timer callback %p finished", *((void **)&timer->timer_cb));
        }
        else {
            printf("timer callback finished");
        }

        exec = true;
    }

    if(state.timer_deleted == false) { /*The timer might be deleted by itself as well*/
        if(timer->repeat_count == 0) { /*The repeat count is over, delete the timer*/
            if(timer->auto_delete) {
                printf("deleting timer with %p callback because the repeat count is over", *((void **)&timer->timer_cb));
                ltd_timer_delete(timer);
            }
            else {
                printf("pausing timer with %p callback because the repeat count is over", *((void **)&timer->timer_cb));
                ltd_timer_pause(timer);
            }
        }
    }

    return exec;
}

/**
 * Find out how much time remains before a timer must be run.
 * @param timer pointer to ltd_timer
 * @return the time remaining, or 0 if it needs to be run again
 */
static uint32_t ltd_timer_time_remaining(ltd_timer_t * timer)
{
    /*Check if at least 'period' time elapsed*/
    uint32_t elp = ltd_tick_elaps(timer->last_run);
    if(elp >= timer->period)
        return 0;
    return timer->period - elp;
}

/**
 * Call the ready ltd_timer
 */
static void ltd_timer_handler_resume(void)
{
    /*If there is a timer which is ready to run then resume the timer loop*/
    state.timer_time_until_next = 0;
    if(state.resume_cb) {
        state.resume_cb(state.resume_data);
    }
}

void ltd_timer_handler_set_resume_cb(ltd_timer_handler_resume_cb_t cb, void * data)
{
    state.resume_cb = cb;
    state.resume_data = data;
}
