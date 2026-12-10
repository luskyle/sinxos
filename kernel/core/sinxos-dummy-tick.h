#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#include "sinxos/stdint.h"
#include "sinxos/stdbool.h"


// CPU clock freqency (unit: MHz)
#define sinxos_CPU_FREQUENCY     200

#define sinxos_MHZ_TO_HZ(mhz)       (mhz * 1000 * 1000)

#define sinxos_MS_TO_HZ(ms)        (ms * sinxos_CPU_FREQUENCY * 1000)

#define sinxos_US_TO_HZ(us)        (us * sinxos_CPU_FREQUENCY)

#define sinxos_CLOCK_PERIOD_US     (1 / sinxos_CPU_FREQUENCY)

#define sinxos_CLOCK_TICK_US(tick)     (tick * sinxos_CLOCK_PERIOD_US)



typedef uint32_t (*sinxos_tick_get_cb_t)(void);

typedef void (*sinxos_delay_cb_t)(uint32_t ms);

typedef struct {
    uint32_t sys_time;
    volatile uint8_t sys_irq_flag;
    sinxos_tick_get_cb_t tick_get_cb;
    sinxos_delay_cb_t delay_cb;
} sinxos_tick_state_t;



/**
 * You have to call this function periodically
 * @param tick_period   the call period of this function in milliseconds
 */
void sinxos_tick_inc(uint32_t tick_period);

/**
 * Get the elapsed milliseconds since start up
 * @return          the elapsed milliseconds
 */
uint32_t sinxos_tick_get(void);

/**
 * Get the elapsed milliseconds since a previous time stamp
 * @param prev_tick     a previous time stamp (return value of sinxos_tick_get() )
 * @return              the elapsed milliseconds since 'prev_tick'
 */
uint32_t sinxos_tick_elaps(uint32_t prev_tick);

/**
 * Delay for the given milliseconds.
 * By default it's a blocking delay, but with `sinxos_delay_set_cb()`
 * a custom delay function can be set too
 * @param ms        the number of milliseconds to delay
 */
void sinxos_delay_ms(uint32_t ms);

/**
 * Set the custom callback for 'sinxos_tick_get'
 * @param cb        call this callback on 'sinxos_tick_get'
 */
void sinxos_tick_set_cb(sinxos_tick_get_cb_t cb);

/**
 * Set a custom callback for 'sinxos_dalay_ms'
 * @param cb        call this callback in 'sinxos_dalay_ms'
 */
void sinxos_delay_set_cb(sinxos_delay_cb_t cb);



#ifdef __cplusplus
} /*extern "C"*/
#endif

