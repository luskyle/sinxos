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
#include "sinxos/gui/core/misc/sinxos-gui-types.h"


typedef void (*sinxos_layout_update_cb_t)(sinxos_obj_t *, void * user_data);
typedef struct {
    sinxos_layout_update_cb_t cb;
    void * user_data;
} sinxos_layout_dsc_t;

typedef enum {
    SINXOS_LAYOUT_NONE = 0,

#ifdef CONFIG_USE_FLEX
    SINXOS_LAYOUT_FLEX,
#endif

#ifdef CONFIG_USE_GRID
    SINXOS_LAYOUT_GRID,
#endif

    _SINXOS_LAYOUT_LAST
} sinxos_layout_t;

void _sinxos_layout_init(void);

void _sinxos_layout_deinit(void);

/**
 * Register a new layout
 * @param cb        the layout update callback
 * @param user_data custom data that will be passed to `cb`
 * @return          the ID of the new layout
 */
uint32_t sinxos_layout_register(sinxos_layout_update_cb_t cb, void * user_data);

/**
 * Update the layout of a widget
 * @param obj   pointer to a widget
 */
void _sinxos_layout_apply(sinxos_obj_t * obj);


#ifdef CONFIG_USE_FLEX
#include "sinxos-flex.h"
#endif /* CONFIG_USE_FLEX */

#ifdef CONFIG_USE_GRID
#include "sinxos-grid.h"
#endif /* CONFIG_USE_GRID */

#ifdef __cplusplus
} /*extern "C"*/
#endif
