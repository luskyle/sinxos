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

#include "sinxos/gui/controls/sinxos-layout.h"
#include "sinxos/gui/sinxos-gui-global.h"
#include "sinxos/assert.h"

#ifdef CONFIG_USE_LAYOUT

#define layout_cnt SINXOS_GLOBAL_DEFAULT()->layout_count
#define layout_list_def SINXOS_GLOBAL_DEFAULT()->layout_list


void _sinxos_layout_init(void)
{
    /*Malloc a list for the built in layouts*/
    layout_list_def = malloc(layout_cnt * sizeof(sinxos_layout_dsc_t));

#ifdef CONFIG_USE_FLEX
    sinxos_flex_init();
#endif

#ifdef CONFIG_USE_GRID
    sinxos_grid_init();
#endif
}

void _sinxos_layout_deinit(void)
{
    free(layout_list_def);
}

uint32_t sinxos_layout_register(sinxos_layout_update_cb_t cb, void * user_data)
{
    layout_list_def = realloc(layout_list_def, (layout_cnt + 1) * sizeof(sinxos_layout_dsc_t));
    assert(layout_list_def);

    layout_list_def[layout_cnt].cb = cb;
    layout_list_def[layout_cnt].user_data = user_data;
    return layout_cnt++;
}

void _sinxos_layout_apply(sinxos_obj_t * obj)
{
    sinxos_layout_t layout_id = sinxos_obj_get_style_layout(obj, SINXOS_PART_MAIN);
    if(layout_id > 0 && layout_id <= layout_cnt) {
        void  * user_data = layout_list_def[layout_id].user_data;
        layout_list_def[layout_id].cb(obj, user_data);
    }
}

#endif /*CONFIG_USE_LAYOUT*/
