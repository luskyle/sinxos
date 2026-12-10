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

#include "sinxos/gui/ltd-gui.h"
#include "sinxos/gui/core/misc/ltd-gui-types.h"


#define _LTD_FLEX_COLUMN        (1 << 0)
#define _LTD_FLEX_WRAP       (1 << 2)
#define _LTD_FLEX_REVERSE    (1 << 3)

/**********************
 *      TYPEDEFS
 **********************/

/*Can't include lv_obj.h because it includes this header file*/

typedef enum {
    LTD_FLEX_ALIGN_START,
    LTD_FLEX_ALIGN_END,
    LTD_FLEX_ALIGN_CENTER,
    LTD_FLEX_ALIGN_SPACE_EVENLY,
    LTD_FLEX_ALIGN_SPACE_AROUND,
    LTD_FLEX_ALIGN_SPACE_BETWEEN,
} ltd_flex_align_t;

typedef enum {
    LTD_FLEX_FLOW_ROW                 = 0x00,
    LTD_FLEX_FLOW_COLUMN              = _LTD_FLEX_COLUMN,
    LTD_FLEX_FLOW_ROW_WRAP            = LTD_FLEX_FLOW_ROW | _LTD_FLEX_WRAP,
    LTD_FLEX_FLOW_ROW_REVERSE         = LTD_FLEX_FLOW_ROW | _LTD_FLEX_REVERSE,
    LTD_FLEX_FLOW_ROW_WRAP_REVERSE    = LTD_FLEX_FLOW_ROW | _LTD_FLEX_WRAP | _LTD_FLEX_REVERSE,
    LTD_FLEX_FLOW_COLUMN_WRAP         = LTD_FLEX_FLOW_COLUMN | _LTD_FLEX_WRAP,
    LTD_FLEX_FLOW_COLUMN_REVERSE      = LTD_FLEX_FLOW_COLUMN | _LTD_FLEX_REVERSE,
    LTD_FLEX_FLOW_COLUMN_WRAP_REVERSE = LTD_FLEX_FLOW_COLUMN | _LTD_FLEX_WRAP | _LTD_FLEX_REVERSE,
} ltd_flex_flow_t;


/**
 * Initialize a flex layout the default values
 * @param flex pointer to a flex layout descriptor
 */
void ltd_flex_init(void);

/**
 * Set how the item should flow
 * @param obj pointer to an object. The parent must have flex layout else nothing will happen.
 * @param flow an element of `ltd_flex_flow_t`.
 */
void ltd_obj_set_flex_flow(ltd_obj_t * obj, ltd_flex_flow_t flow);

/**
 * Set how to place (where to align) the items and tracks
 * @param obj pointer to an object. The parent must have flex layout else nothing will happen.
 * @param main_place where to place the items on main axis (in their track). Any value of `ltd_flex_align_t`.
 * @param cross_place where to place the item in their track on the cross axis. `LTD_FLEX_ALIGN_START/END/CENTER`
 * @param track_cross_place where to place the tracks in the cross direction. Any value of `ltd_flex_align_t`.
 */
void ltd_obj_set_flex_align(ltd_obj_t * obj, ltd_flex_align_t main_place, ltd_flex_align_t cross_place, ltd_flex_align_t track_cross_place);

/**
 * Sets the width or height (on main axis) to grow the object in order fill the free space
 * @param obj pointer to an object. The parent must have flex layout else nothing will happen.
 * @param grow a value to set how much free space to take proportionally to other growing items.
 */
void ltd_obj_set_flex_grow(ltd_obj_t * obj, uint8_t grow);

#ifdef __cplusplus
} /*extern "C"*/
#endif
