#include "sinxos-dummy-tick.h"
#include "sinxos/stddef.h"

static sinxos_tick_state_t state;

static bool inc_locked = false;
static uint32_t last_tick_inc = 0;


static void sinxos_tick_inc(uint32_t period)
{
    if(inc_locked)
    {
        return;
    }

    inc_locked = true;

    uint32_t curr_tick = sinxos_tick_get();

    if ((curr_tick - last_tick_inc) >= period)
    {
        last_tick_inc = curr_tick;

        sinxos_tick_state_t * state_p = &state;
        state_p->sys_irq_flag = 0;
        state_p->sys_time += period;
    }

    inc_locked = false;
}

uint32_t sinxos_tick_get(void)
{
    sinxos_tick_state_t * state_p = &state;

    if(state_p->tick_get_cb)
        return state_p->tick_get_cb();

    /*If `sinxos_tick_inc` is called from an interrupt while `sys_time` is read
     *the result might be corrupted.
     *This loop detects if `sinxos_tick_inc` was called while reading `sys_time`.
     *If `tick_irq_flag` was cleared in `sinxos_tick_inc` try to read again
     *until `tick_irq_flag` remains `1`.*/
    uint32_t result;
    do {
        state_p->sys_irq_flag = 1;
        result        = state_p->sys_time;
    } while(!state_p->sys_irq_flag); /*Continue until see a non interrupted cycle*/

    return result;
}

uint32_t sinxos_tick_elaps(uint32_t prev_tick)
{
    uint32_t act_time = sinxos_tick_get();

    /*If there is no overflow in sys_time simple subtract*/
    if(act_time >= prev_tick) {
        prev_tick = act_time - prev_tick;
    }
    else {
        prev_tick = UINT32_MAX - prev_tick + 1;
        prev_tick += act_time;
    }

    return prev_tick;
}

void sinxos_delay_ms(uint32_t ms)
{
    if(state.delay_cb) {
        state.delay_cb(ms);
    }
    else {
        uint32_t t = sinxos_tick_get();
        while(sinxos_tick_elaps(t) < ms) {
            /*Do something to no call `sinxos_tick_elaps` too often as it might interfere with interrupts*/
            volatile uint32_t i;
            volatile uint32_t x = ms;
            for(i = 0; i < 100; i++) {
                x = x * 3;
            }
        }
    }
}

void sinxos_tick_set_cb(sinxos_tick_get_cb_t cb)
{
    state.tick_get_cb = cb;
}

void sinxos_delay_set_cb(sinxos_delay_cb_t cb)
{
    state.delay_cb = cb;
}
