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

#include "sinxos/gui/core/misc/sinxos-profiler.h"
#include "sinxos/gui/sinxos-gui-global.h"


#ifdef CONFIG_USE_PROFILER

#define profiler_ctx SINXOS_GLOBAL_DEFAULT()->profiler_context

#define SINXOS_PROFILER_STR_MAX_LEN 128
#define SINXOS_PROFILER_TICK_PER_SEC_MAX 1000000


static void default_flush_cb(const char * buf);


void sinxos_profiler_builtin_config_init(sinxos_profiler_builtin_config_t * config)
{
    assert(config);
    memset(config, 0, sizeof(sinxos_profiler_builtin_config_t));
    config->buf_size = CONFIG_PROFILER_BUILTIN_BUF_SIZE;
    config->tick_per_sec = 1000;
    config->tick_get_cb = sinxos_tick_get;
    config->flush_cb = default_flush_cb;
}

void sinxos_profiler_builtin_init(const sinxos_profiler_builtin_config_t * config)
{
    assert(config);
    assert(config->tick_get_cb);

    uint32_t num = config->buf_size / sizeof(sinxos_profiler_builtin_item_t);
    if(num == 0) {
        SINXOS_LOG_WARN("buf_size must > %d", (int)sizeof(sinxos_profiler_builtin_item_t));
        return;
    }

    if(config->tick_per_sec == 0 || config->tick_per_sec > SINXOS_PROFILER_TICK_PER_SEC_MAX) {
        SINXOS_LOG_WARN("tick_per_sec range must be between 1~%d", SINXOS_PROFILER_TICK_PER_SEC_MAX);
        return;
    }

    /*Free the old item_arr memory*/
    if(profiler_ctx.item_arr != NULL) {
        sinxos_profiler_builtin_uninit();
    }

    memset(&profiler_ctx, 0, sizeof(profiler_ctx));
    profiler_ctx.item_arr = malloc(num * sizeof(sinxos_profiler_builtin_item_t));
    assert(profiler_ctx.item_arr);

    if(profiler_ctx.item_arr == NULL) {
        SINXOS_LOG_ERROR("malloc failed for item_arr");
        return;
    }

    profiler_ctx.item_num = num;
    profiler_ctx.config = *config;

    if(profiler_ctx.config.flush_cb) {
        /* add profiler header for perfetto */
        profiler_ctx.config.flush_cb("# tracer: nop\n");
        profiler_ctx.config.flush_cb("#\n");
    }

    sinxos_profiler_builtin_set_enable(true);

    SINXOS_LOG_INFO("init OK, item_num = %d", (int)num);
}

void sinxos_profiler_builtin_uninit(void)
{
    assert(profiler_ctx.item_arr);
    free(profiler_ctx.item_arr);
    memset(&profiler_ctx, 0, sizeof(profiler_ctx));
}

void sinxos_profiler_builtin_set_enable(bool enable)
{
    profiler_ctx.enable = enable;
}

void sinxos_profiler_builtin_flush(void)
{
    assert(profiler_ctx.item_arr);
    if(!profiler_ctx.config.flush_cb) {
        SINXOS_LOG_WARN("flush_cb is not registered");
        return;
    }

    uint32_t cur = 0;
    char buf[SINXOS_PROFILER_STR_MAX_LEN];
    uint32_t tick_per_sec = profiler_ctx.config.tick_per_sec;
    while(cur < profiler_ctx.cur_index) {
        sinxos_profiler_builtin_item_t * item = &profiler_ctx.item_arr[cur++];
        uint32_t sec = item->tick / tick_per_sec;
        uint32_t usec = (item->tick % tick_per_sec) * (SINXOS_PROFILER_TICK_PER_SEC_MAX / tick_per_sec);
        snprintf(buf, sizeof(buf),
                    "   sinxos-1 [0] %" PRIu32 ".%06" PRIu32 ": tracing_mark_write: %c|1|%s\n",
                    sec,
                    usec,
                    item->tag,
                    item->func);
        profiler_ctx.config.flush_cb(buf);
    }
}

void sinxos_profiler_builtin_write(const char * func, char tag)
{
    assert(profiler_ctx.item_arr);
    assert(func);

    if(!profiler_ctx.enable) {
        return;
    }

    if(profiler_ctx.cur_index >= profiler_ctx.item_num) {
        sinxos_profiler_builtin_flush();
        profiler_ctx.cur_index = 0;
    }

    sinxos_profiler_builtin_item_t * item = &profiler_ctx.item_arr[profiler_ctx.cur_index];
    item->func = func;
    item->tag = tag;
    item->tick = profiler_ctx.config.tick_get_cb();
    profiler_ctx.cur_index++;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void default_flush_cb(const char * buf)
{
    SINXOS_LOG("%s", buf);
}

#endif
