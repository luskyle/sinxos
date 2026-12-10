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

#include "sinxos/gui/core/misc/sinxos-anim-timeline.h"
#include "sinxos/assert.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/math/math.h"


/*Data of anim_timeline_dsc*/
typedef struct {
    sinxos_anim_t anim;
    uint32_t start_time;
} sinxos_anim_timeline_dsc_t;

/*Data of anim_timeline*/
struct _sinxos_anim_timeline_t {
    sinxos_anim_timeline_dsc_t * anim_dsc;  /**< Dynamically allocated anim dsc array*/
    uint32_t anim_dsc_cnt;              /**< The length of anim dsc array*/
    uint32_t act_time;                  /**< Current time of the animation*/
    bool reverse;                       /**< Reverse playback*/
};

/**********************
 *  STATIC PROTOTYPES
 **********************/
static void anim_timeline_exec_cb(void * var, int32_t v);
static void anim_timeline_set_act_time(sinxos_anim_timeline_t * at, uint32_t act_time);
static int32_t anim_timeline_path_cb(const sinxos_anim_t * a);

/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

sinxos_anim_timeline_t * sinxos_anim_timeline_create(void)
{
    sinxos_anim_timeline_t * at = calloc(1, sizeof(sinxos_anim_timeline_t));
    assert(at);
    return at;
}

void sinxos_anim_timeline_delete(sinxos_anim_timeline_t * at)
{
    assert(at);

    sinxos_anim_timeline_pause(at);

    free(at->anim_dsc);
    free(at);
}

void sinxos_anim_timeline_add(sinxos_anim_timeline_t * at, uint32_t start_time, const sinxos_anim_t * a)
{
    assert(at);

    at->anim_dsc_cnt++;
    at->anim_dsc = realloc(at->anim_dsc, at->anim_dsc_cnt * sizeof(sinxos_anim_timeline_dsc_t));

    assert(at->anim_dsc);

    at->anim_dsc[at->anim_dsc_cnt - 1].anim = *a;
    at->anim_dsc[at->anim_dsc_cnt - 1].start_time = start_time;
}

uint32_t sinxos_anim_timeline_start(sinxos_anim_timeline_t * at)
{
    assert(at);

    uint32_t playtime = sinxos_anim_timeline_get_playtime(at);
    uint32_t start = at->act_time;
    uint32_t end = at->reverse ? 0 : playtime;
    uint32_t duration = end > start ? end - start : start - end;

    sinxos_anim_t a;
    sinxos_anim_init(&a);
    sinxos_anim_set_var(&a, at);
    sinxos_anim_set_exec_cb(&a, anim_timeline_exec_cb);
    sinxos_anim_set_values(&a, start, end);
    sinxos_anim_set_time(&a, duration);
    sinxos_anim_set_path_cb(&a, anim_timeline_path_cb);
    sinxos_anim_start(&a);
    return playtime;
}

void sinxos_anim_timeline_pause(sinxos_anim_timeline_t * at)
{
    assert(at);

    sinxos_anim_delete(at, anim_timeline_exec_cb);
}

void sinxos_anim_timeline_set_reverse(sinxos_anim_timeline_t * at, bool reverse)
{
    assert(at);
    at->reverse = reverse;
}

void sinxos_anim_timeline_set_progress(sinxos_anim_timeline_t * at, uint16_t progress)
{
    assert(at);

    uint32_t playtime = sinxos_anim_timeline_get_playtime(at);
    uint32_t act_time = sinxos_map(progress, 0, CONFIG_ANIM_TIMELINE_PROGRESS_MAX, 0, playtime);
    anim_timeline_set_act_time(at, act_time);
}

uint32_t sinxos_anim_timeline_get_playtime(sinxos_anim_timeline_t * at)
{
    assert(at);

    uint32_t playtime = 0;
    for(uint32_t i = 0; i < at->anim_dsc_cnt; i++) {
        uint32_t end = sinxos_anim_get_playtime(&at->anim_dsc[i].anim);
        if(end == CONFIG_ANIM_PLAYTIME_INFINITE)
            return end;
        end += at->anim_dsc[i].start_time;
        if(end > playtime) {
            playtime = end;
        }
    }

    return playtime;
}

bool sinxos_anim_timeline_get_reverse(sinxos_anim_timeline_t * at)
{
    assert(at);
    return at->reverse;
}

uint16_t sinxos_anim_timeline_get_progress(sinxos_anim_timeline_t * at)
{
    assert(at);
    uint32_t playtime = sinxos_anim_timeline_get_playtime(at);
    return sinxos_map(at->act_time, 0, playtime, 0, CONFIG_ANIM_TIMELINE_PROGRESS_MAX);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void anim_timeline_set_act_time(sinxos_anim_timeline_t * at, uint32_t act_time)
{
    at->act_time = act_time;
    for(uint32_t i = 0; i < at->anim_dsc_cnt; i++) {
        sinxos_anim_t * a = &(at->anim_dsc[i].anim);

        if(a->exec_cb == NULL && a->custom_exec_cb == NULL) {
            continue;
        }

        uint32_t start_time = at->anim_dsc[i].start_time;
        int32_t value = 0;
        if(act_time < start_time && a->early_apply) {
            value = a->start_value;
            if(a->exec_cb) a->exec_cb(a->var, value);
            if(a->custom_exec_cb) a->custom_exec_cb(a, value);
        }
        else if(act_time >= start_time && act_time <= (start_time + a->duration)) {
            a->act_time = act_time - start_time;
            value = a->path_cb(a);
            if(a->exec_cb) a->exec_cb(a->var, value);
            if(a->custom_exec_cb) a->custom_exec_cb(a, value);
        }
        else if(act_time > start_time + a->duration) {
            value = a->end_value;
            if(a->exec_cb) a->exec_cb(a->var, value);
            if(a->custom_exec_cb) a->custom_exec_cb(a, value);
        }
    }
}

static int32_t anim_timeline_path_cb(const sinxos_anim_t * a)
{
    /* Directly map original timestamps to avoid loss of accuracy */
    return sinxos_map(a->act_time, 0, a->duration, a->start_value, a->end_value);
}

static void anim_timeline_exec_cb(void * var, int32_t v)
{
    sinxos_anim_timeline_t * at = var;
    anim_timeline_set_act_time(at, v);
}
