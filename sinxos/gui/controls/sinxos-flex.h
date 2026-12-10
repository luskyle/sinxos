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


#define _SINXOS_FLEX_COLUMN        (1 << 0)
#define _SINXOS_FLEX_WRAP       (1 << 2)
#define _SINXOS_FLEX_REVERSE    (1 << 3)

/**********************
 *      TYPEDEFS
 **********************/

/*Can't include lv_obj.h because it includes this header file*/

typedef enum {
    SINXOS_FLEX_ALIGN_START,
    SINXOS_FLEX_ALIGN_END,
    SINXOS_FLEX_ALIGN_CENTER,
    SINXOS_FLEX_ALIGN_SPACE_EVENLY,
    SINXOS_FLEX_ALIGN_SPACE_AROUND,
    SINXOS_FLEX_ALIGN_SPACE_BETWEEN,
} sinxos_flex_align_t;

typedef enum {
    SINXOS_FLEX_FLOW_ROW                 = 0x00,
    SINXOS_FLEX_FLOW_COLUMN              = _SINXOS_FLEX_COLUMN,
    SINXOS_FLEX_FLOW_ROW_WRAP            = SINXOS_FLEX_FLOW_ROW | _SINXOS_FLEX_WRAP,
    SINXOS_FLEX_FLOW_ROW_REVERSE         = SINXOS_FLEX_FLOW_ROW | _SINXOS_FLEX_REVERSE,
    SINXOS_FLEX_FLOW_ROW_WRAP_REVERSE    = SINXOS_FLEX_FLOW_ROW | _SINXOS_FLEX_WRAP | _SINXOS_FLEX_REVERSE,
    SINXOS_FLEX_FLOW_COLUMN_WRAP         = SINXOS_FLEX_FLOW_COLUMN | _SINXOS_FLEX_WRAP,
    SINXOS_FLEX_FLOW_COLUMN_REVERSE      = SINXOS_FLEX_FLOW_COLUMN | _SINXOS_FLEX_REVERSE,
    SINXOS_FLEX_FLOW_COLUMN_WRAP_REVERSE = SINXOS_FLEX_FLOW_COLUMN | _SINXOS_FLEX_WRAP | _SINXOS_FLEX_REVERSE,
} sinxos_flex_flow_t;


/**
 * Initialize a flex layout the default values
 * @param flex pointer to a flex layout descriptor
 */
void sinxos_flex_init(void);

/**
 * Set how the item should flow
 * @param obj pointer to an object. The parent must have flex layout else nothing will happen.
 * @param flow an element of `sinxos_flex_flow_t`.
 */
void sinxos_obj_set_flex_flow(sinxos_obj_t * obj, sinxos_flex_flow_t flow);

/**
 * Set how to place (where to align) the items and tracks
 * @param obj pointer to an object. The parent must have flex layout else nothing will happen.
 * @param main_place where to place the items on main axis (in their track). Any value of `sinxos_flex_align_t`.
 * @param cross_place where to place the item in their track on the cross axis. `SINXOS_FLEX_ALIGN_START/END/CENTER`
 * @param track_cross_place where to place the tracks in the cross direction. Any value of `sinxos_flex_align_t`.
 */
void sinxos_obj_set_flex_align(sinxos_obj_t * obj, sinxos_flex_align_t main_place, sinxos_flex_align_t cross_place, sinxos_flex_align_t track_cross_place);

/**
 * Sets the width or height (on main axis) to grow the object in order fill the free space
 * @param obj pointer to an object. The parent must have flex layout else nothing will happen.
 * @param grow a value to set how much free space to take proportionally to other growing items.
 */
void sinxos_obj_set_flex_grow(sinxos_obj_t * obj, uint8_t grow);

#ifdef __cplusplus
} /*extern "C"*/
#endif
