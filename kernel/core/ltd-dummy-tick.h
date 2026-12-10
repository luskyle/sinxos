#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#include "sinxos/stdint.h"
#include "sinxos/stdbool.h"


// CPU clock freqency (unit: MHz)
#define ltd_CPU_FREQUENCY     200

#define ltd_MHZ_TO_HZ(mhz)       (mhz * 1000 * 1000)

#define ltd_MS_TO_HZ(ms)        (ms * ltd_CPU_FREQUENCY * 1000)

#define ltd_US_TO_HZ(us)        (us * ltd_CPU_FREQUENCY)

#define ltd_CLOCK_PERIOD_US     (1 / ltd_CPU_FREQUENCY)

#define ltd_CLOCK_TICK_US(tick)     (tick * ltd_CLOCK_PERIOD_US)



typedef uint32_t (*ltd_tick_get_cb_t)(void);

typedef void (*ltd_delay_cb_t)(uint32_t ms);

typedef struct {
    uint32_t sys_time;
    volatile uint8_t sys_irq_flag;
    ltd_tick_get_cb_t tick_get_cb;
    ltd_delay_cb_t delay_cb;
} ltd_tick_state_t;



/**
 * You have to call this function periodically
 * @param tick_period   the call period of this function in milliseconds
 */
void ltd_tick_inc(uint32_t tick_period);

/**
 * Get the elapsed milliseconds since start up
 * @return          the elapsed milliseconds
 */
uint32_t ltd_tick_get(void);

/**
 * Get the elapsed milliseconds since a previous time stamp
 * @param prev_tick     a previous time stamp (return value of ltd_tick_get() )
 * @return              the elapsed milliseconds since 'prev_tick'
 */
uint32_t ltd_tick_elaps(uint32_t prev_tick);

/**
 * Delay for the given milliseconds.
 * By default it's a blocking delay, but with `ltd_delay_set_cb()`
 * a custom delay function can be set too
 * @param ms        the number of milliseconds to delay
 */
void ltd_delay_ms(uint32_t ms);

/**
 * Set the custom callback for 'ltd_tick_get'
 * @param cb        call this callback on 'ltd_tick_get'
 */
void ltd_tick_set_cb(ltd_tick_get_cb_t cb);

/**
 * Set a custom callback for 'ltd_dalay_ms'
 * @param cb        call this callback in 'ltd_dalay_ms'
 */
void ltd_delay_set_cb(ltd_delay_cb_t cb);



#ifdef __cplusplus
} /*extern "C"*/
#endif

