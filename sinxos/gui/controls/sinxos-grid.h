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
#include "sinxos/gui/core/misc/sinxos-area.h"

/**
 * Can be used track size to make the track fill the free space.
 * @param x how much space to take proportionally to other FR tracks
 * @return a special track size
 */
#define SINXOS_GRID_FR(x)          (SINXOS_COORD_MAX - 100 + x)

#define SINXOS_GRID_CONTENT        (SINXOS_COORD_MAX - 101)
SINXOS_EXPORT_CONST_INT(SINXOS_GRID_CONTENT);

#define SINXOS_GRID_TEMPLATE_LAST  (SINXOS_COORD_MAX)
SINXOS_EXPORT_CONST_INT(SINXOS_GRID_TEMPLATE_LAST);

/**********************
 *      TYPEDEFS
 **********************/

/*Can't include lv_obj.h because it includes this header file*/

typedef enum {
    SINXOS_GRID_ALIGN_START,
    SINXOS_GRID_ALIGN_CENTER,
    SINXOS_GRID_ALIGN_END,
    SINXOS_GRID_ALIGN_STRETCH,
    SINXOS_GRID_ALIGN_SPACE_EVENLY,
    SINXOS_GRID_ALIGN_SPACE_AROUND,
    SINXOS_GRID_ALIGN_SPACE_BETWEEN,
} sinxos_grid_align_t;

/**********************
 * GLOBAL VARIABLES
 **********************/

/**********************
 * GLOBAL PROTOTYPES
 **********************/

void sinxos_grid_init(void);

void sinxos_obj_set_grid_dsc_array(sinxos_obj_t * obj, const int32_t col_dsc[], const int32_t row_dsc[]);

void sinxos_obj_set_grid_align(sinxos_obj_t * obj, sinxos_grid_align_t column_align, sinxos_grid_align_t row_align);

/**
 * Set the cell of an object. The object's parent needs to have grid layout, else nothing will happen
 * @param obj pointer to an object
 * @param column_align the vertical alignment in the cell. `LV_GRID_START/END/CENTER/STRETCH`
 * @param col_pos column ID
 * @param col_span number of columns to take (>= 1)
 * @param row_align the horizontal alignment in the cell. `LV_GRID_START/END/CENTER/STRETCH`
 * @param row_pos row ID
 * @param row_span number of rows to take (>= 1)
 */
void sinxos_obj_set_grid_cell(sinxos_obj_t * obj, sinxos_grid_align_t column_align, int32_t col_pos, int32_t col_span, sinxos_grid_align_t row_align, int32_t row_pos, int32_t row_span);

/**
 * Just a wrapper to `SINXOS_GRID_FR` for bindings.
 */
static inline int32_t sinxos_grid_fr(uint8_t x)
{
    return SINXOS_GRID_FR(x);
}

#ifdef __cplusplus
} /*extern "C"*/
#endif
