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
#include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/gui/controls/sinxos-text.h"


#define SINXOS_TABLE_CELL_NONE 0XFFFF
SINXOS_EXPORT_CONST_INT(SINXOS_TABLE_CELL_NONE);


enum _sinxos_table_cell_ctrl_t {
    SINXOS_TABLE_CELL_CTRL_MERGE_RIGHT = 1 << 0,
    SINXOS_TABLE_CELL_CTRL_TEXT_CROP   = 1 << 1,
    SINXOS_TABLE_CELL_CTRL_CUSTOM_1    = 1 << 4,
    SINXOS_TABLE_CELL_CTRL_CUSTOM_2    = 1 << 5,
    SINXOS_TABLE_CELL_CTRL_CUSTOM_3    = 1 << 6,
    SINXOS_TABLE_CELL_CTRL_CUSTOM_4    = 1 << 7,
};

typedef uint32_t sinxos_table_cell_ctrl_t;

/*Data of cell*/
typedef struct {
    sinxos_table_cell_ctrl_t ctrl;
    void * user_data; /**< Custom user data*/
    char txt[];
} sinxos_table_cell_t;

/*Data of table*/
typedef struct {
    sinxos_obj_t obj;
    uint32_t col_cnt;
    uint32_t row_cnt;
    sinxos_table_cell_t ** cell_data;
    int32_t * row_h;
    int32_t * col_w;
    uint32_t col_act;
    uint32_t row_act;
} sinxos_table_t;

 extern const sinxos_obj_class_t sinxos_table_class;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create a table object
 * @param parent        pointer to an object, it will be the parent of the new table
 * @return              pointer to the created table
 */
sinxos_obj_t * sinxos_table_create(sinxos_obj_t * parent);

/*=====================
 * Setter functions
 *====================*/

/**
 * Set the value of a cell.
 * @param obj           pointer to a Table object
 * @param row           id of the row [0 .. row_cnt -1]
 * @param col           id of the column [0 .. col_cnt -1]
 * @param txt           text to display in the cell. It will be copied and saved so this variable is not required after this function call.
 * @note                New roes/columns are added automatically if required
 */
void sinxos_table_set_cell_value(sinxos_obj_t * obj, uint32_t row, uint32_t col, const char * txt);

/**
 * Set the value of a cell.  Memory will be allocated to store the text by the table.
 * @param obj           pointer to a Table object
 * @param row           id of the row [0 .. row_cnt -1]
 * @param col           id of the column [0 .. col_cnt -1]
 * @param fmt           `printf`-like format
 * @note                New roes/columns are added automatically if required
 */
void sinxos_table_set_cell_value_fmt(sinxos_obj_t * obj, uint32_t row, uint32_t col, const char * fmt, ...) SINXOS_FORMAT_ATTRIBUTE(4, 5);

/**
 * Set the number of rows
 * @param obj           table pointer to a Table object
 * @param row_cnt       number of rows
 */
void sinxos_table_set_row_count(sinxos_obj_t * obj, uint32_t row_cnt);

/**
 * Set the number of columns
 * @param obj       table pointer to a Table object
 * @param col_cnt   number of columns.
 */
void sinxos_table_set_column_count(sinxos_obj_t * obj, uint32_t col_cnt);

/**
 * Set the width of a column
 * @param obj       table pointer to a Table object
 * @param col_id    id of the column [0 .. SINXOS_TABLE_COL_MAX -1]
 * @param w         width of the column
 */
void sinxos_table_set_column_width(sinxos_obj_t * obj, uint32_t col_id, int32_t w);

/**
 * Add control bits to the cell.
 * @param obj       pointer to a Table object
 * @param row       id of the row [0 .. row_cnt -1]
 * @param col       id of the column [0 .. col_cnt -1]
 * @param ctrl      OR-ed values from ::sinxos_table_cell_ctrl_t
 */
void sinxos_table_add_cell_ctrl(sinxos_obj_t * obj, uint32_t row, uint32_t col, sinxos_table_cell_ctrl_t ctrl);

/**
 * Clear control bits of the cell.
 * @param obj       pointer to a Table object
 * @param row       id of the row [0 .. row_cnt -1]
 * @param col       id of the column [0 .. col_cnt -1]
 * @param ctrl      OR-ed values from ::sinxos_table_cell_ctrl_t
 */
void sinxos_table_clear_cell_ctrl(sinxos_obj_t * obj, uint32_t row, uint32_t col, sinxos_table_cell_ctrl_t ctrl);

/**
 * Add custom user data to the cell.
 * @param obj       pointer to a Table object
 * @param row       id of the row [0 .. row_cnt -1]
 * @param col       id of the column [0 .. col_cnt -1]
 * @param user_data pointer to the new user_data.
 *                  Should be allocated by `malloc`,
 *                  and it will be freed automatically when the table is deleted or
 *                  when the cell is dropped due to lower row or column count.
 */
void sinxos_table_set_cell_user_data(sinxos_obj_t * obj, uint16_t row, uint16_t col, void * user_data);

/*=====================
 * Getter functions
 *====================*/

/**
 * Get the value of a cell.
 * @param obj       pointer to a Table object
 * @param row       id of the row [0 .. row_cnt -1]
 * @param col       id of the column [0 .. col_cnt -1]
 * @return          text in the cell
 */
const char * sinxos_table_get_cell_value(sinxos_obj_t * obj, uint32_t row, uint32_t col);

/**
 * Get the number of rows.
 * @param obj       table pointer to a Table object
 * @return          number of rows.
 */
uint32_t sinxos_table_get_row_count(sinxos_obj_t * obj);

/**
 * Get the number of columns.
 * @param obj       table pointer to a Table object
 * @return          number of columns.
 */
uint32_t sinxos_table_get_column_count(sinxos_obj_t * obj);

/**
 * Get the width of a column
 * @param obj       table pointer to a Table object
 * @param col       id of the column [0 .. SINXOS_TABLE_COL_MAX -1]
 * @return          width of the column
 */
int32_t sinxos_table_get_column_width(sinxos_obj_t * obj, uint32_t col);

/**
 * Get whether a cell has the control bits
 * @param obj       pointer to a Table object
 * @param row       id of the row [0 .. row_cnt -1]
 * @param col       id of the column [0 .. col_cnt -1]
 * @param ctrl      OR-ed values from ::sinxos_table_cell_ctrl_t
 * @return          true: all control bits are set; false: not all control bits are set
 */
bool sinxos_table_has_cell_ctrl(sinxos_obj_t * obj, uint32_t row, uint32_t col, sinxos_table_cell_ctrl_t ctrl);

/**
 * Get the selected cell (pressed and or focused)
 * @param obj       pointer to a table object
 * @param row       pointer to variable to store the selected row (SINXOS_TABLE_CELL_NONE: if no cell selected)
 * @param col       pointer to variable to store the selected column  (SINXOS_TABLE_CELL_NONE: if no cell selected)
 */
void sinxos_table_get_selected_cell(sinxos_obj_t * obj, uint32_t * row, uint32_t * col);

/**
 * Get custom user data to the cell.
 * @param obj       pointer to a Table object
 * @param row       id of the row [0 .. row_cnt -1]
 * @param col       id of the column [0 .. col_cnt -1]
 */
void * sinxos_table_get_cell_user_data(sinxos_obj_t * obj, uint16_t row, uint16_t col);

#ifdef __cplusplus
} /*extern "C"*/
#endif
