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

#include "sinxos/string.h"
#include "sinxos/math/math.h"
#include "sinxos/gui/core/misc/sinxos-misc-text.h"
#include "sinxos/gui/core/draw/sinxos-draw.h"
#include "sinxos/gui/controls/sinxos-table.h"

#ifdef CONFIG_USE_TABLE

#define MY_CLASS &sinxos_table_class

static void sinxos_table_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_table_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_table_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);
static void draw_main(sinxos_event_t * e);
static int32_t get_row_height(sinxos_obj_t * obj, uint32_t row_id, const sinxos_font_t * font,
                                int32_t letter_space, int32_t line_space,
                                int32_t cell_left, int32_t cell_right, int32_t cell_top, int32_t cell_bottom);
static void refr_size_form_row(sinxos_obj_t * obj, uint32_t start_row);
static void refr_cell_size(sinxos_obj_t * obj, uint32_t row, uint32_t col);
static bool get_pressed_cell(sinxos_obj_t * obj, uint32_t * row, uint32_t * col);
static size_t get_cell_txt_len(const char * txt);
static void copy_cell_txt(sinxos_table_cell_t * dst, const char * txt);
static void get_cell_area(sinxos_obj_t * obj, uint32_t row, uint32_t col, sinxos_area_t * area);
static void scroll_to_selected_cell(sinxos_obj_t * obj);

static inline bool is_cell_empty(void * cell)
{
    return cell == NULL;
}

/**********************
 *  STATIC VARIABLES
 **********************/
const sinxos_obj_class_t sinxos_table_class  = {
    .constructor_cb = sinxos_table_constructor,
    .destructor_cb = sinxos_table_destructor,
    .event_cb = sinxos_table_event,
    .width_def = SINXOS_SIZE_CONTENT,
    .height_def = SINXOS_SIZE_CONTENT,
    .base_class = &sinxos_obj_class,
    .editable = SINXOS_OBJ_CLASS_EDITABLE_TRUE,
    .group_def = SINXOS_OBJ_CLASS_GROUP_DEF_TRUE,
    .instance_size = sizeof(sinxos_table_t),
    .name = "table",
};
/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

sinxos_obj_t * sinxos_table_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void sinxos_table_set_cell_value(sinxos_obj_t * obj, uint32_t row, uint32_t col, const char * txt)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(txt);

    sinxos_table_t * table = (sinxos_table_t *)obj;

    /*Auto expand*/
    if(col >= table->col_cnt) sinxos_table_set_column_count(obj, col + 1);
    if(row >= table->row_cnt) sinxos_table_set_row_count(obj, row + 1);

    uint32_t cell = row * table->col_cnt + col;
    sinxos_table_cell_ctrl_t ctrl = 0;

    /*Save the control byte*/
    if(table->cell_data[cell]) ctrl = table->cell_data[cell]->ctrl;

    void * user_data = NULL;

    /*Save the user data*/
    if(table->cell_data[cell]) user_data = table->cell_data[cell]->user_data;

    size_t to_allocate = get_cell_txt_len(txt);

    table->cell_data[cell] = realloc(table->cell_data[cell], to_allocate);
    assert(table->cell_data[cell]);
    if(table->cell_data[cell] == NULL) return;

    copy_cell_txt(table->cell_data[cell], txt);

    table->cell_data[cell]->ctrl = ctrl;
    table->cell_data[cell]->user_data = user_data;
    refr_cell_size(obj, row, col);
}

void sinxos_table_set_cell_value_fmt(sinxos_obj_t * obj, uint32_t row, uint32_t col, const char * fmt, ...)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(fmt);

    sinxos_table_t * table = (sinxos_table_t *)obj;
    if(col >= table->col_cnt) {
        sinxos_table_set_column_count(obj, col + 1);
    }

    /*Auto expand*/
    if(row >= table->row_cnt) {
        sinxos_table_set_row_count(obj, row + 1);
    }

    uint32_t cell = row * table->col_cnt + col;
    sinxos_table_cell_ctrl_t ctrl = 0;

    /*Save the control byte*/
    if(table->cell_data[cell]) ctrl = table->cell_data[cell]->ctrl;

    void * user_data = NULL;

    /*Save the user_data*/
    if(table->cell_data[cell]) user_data = table->cell_data[cell]->user_data;

    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);

    /*Allocate space for the new text by using trick from C99 standard section 7.19.6.12*/
    uint32_t len = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);

#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    /*Put together the text according to the format string*/
    char * raw_txt = malloc(len + 1);
    assert(raw_txt);
    if(raw_txt == NULL) {
        va_end(ap2);
        return;
    }

    vsnprintf(raw_txt, len + 1, fmt, ap2);

    /*Get the size of the Arabic text and process it*/
    size_t len_ap = _sinxos_text_ap_calc_bytes_count(raw_txt);
    table->cell_data[cell] = realloc(table->cell_data[cell], sizeof(sinxos_table_cell_t) + len_ap + 1);
    assert(table->cell_data[cell]);
    if(table->cell_data[cell] == NULL) {
        va_end(ap2);
        return;
    }
    _sinxos_text_ap_proc(raw_txt, table->cell_data[cell]->txt);

    free(raw_txt);
#else
    table->cell_data[cell] = realloc(table->cell_data[cell],
                                        sizeof(sinxos_table_cell_t) + len + 1); /*+1: trailing '\0; */
    assert(table->cell_data[cell]);
    if(table->cell_data[cell] == NULL) {
        va_end(ap2);
        return;
    }

    table->cell_data[cell]->txt[len] = 0; /*Ensure NULL termination*/

    vsnprintf(table->cell_data[cell]->txt, len + 1, fmt, ap2);
#endif

    va_end(ap2);

    table->cell_data[cell]->ctrl = ctrl;
    table->cell_data[cell]->user_data = user_data;
    refr_cell_size(obj, row, col);
}

void sinxos_table_set_row_count(sinxos_obj_t * obj, uint32_t row_cnt)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_table_t * table = (sinxos_table_t *)obj;

    if(table->row_cnt == row_cnt) return;

    uint32_t old_row_cnt = table->row_cnt;
    table->row_cnt         = row_cnt;

    table->row_h = realloc(table->row_h, table->row_cnt * sizeof(table->row_h[0]));
    assert(table->row_h);
    if(table->row_h == NULL) return;

    /*Free the unused cells*/
    if(old_row_cnt > row_cnt) {
        uint32_t old_cell_cnt = old_row_cnt * table->col_cnt;
        uint32_t new_cell_cnt = table->col_cnt * table->row_cnt;
        uint32_t i;
        for(i = new_cell_cnt; i < old_cell_cnt; i++) {
            if(table->cell_data[i] && table->cell_data[i]->user_data) {
                free(table->cell_data[i]->user_data);
                table->cell_data[i]->user_data = NULL;
            }
            free(table->cell_data[i]);
        }
    }

    table->cell_data = realloc(table->cell_data, table->row_cnt * table->col_cnt * sizeof(sinxos_table_cell_t *));
    assert(table->cell_data);
    if(table->cell_data == NULL) return;

    /*Initialize the new fields*/
    if(old_row_cnt < row_cnt) {
        uint32_t old_cell_cnt = old_row_cnt * table->col_cnt;
        uint32_t new_cell_cnt = table->col_cnt * table->row_cnt;
        memset(&table->cell_data[old_cell_cnt], 0, (new_cell_cnt - old_cell_cnt) * sizeof(table->cell_data[0]));
    }

    refr_size_form_row(obj, 0);
}

void sinxos_table_set_column_count(sinxos_obj_t * obj, uint32_t col_cnt)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_table_t * table = (sinxos_table_t *)obj;

    if(table->col_cnt == col_cnt) return;

    uint32_t old_col_cnt = table->col_cnt;
    table->col_cnt         = col_cnt;

    sinxos_table_cell_t ** new_cell_data = malloc(table->row_cnt * table->col_cnt * sizeof(sinxos_table_cell_t *));
    assert(new_cell_data);
    if(new_cell_data == NULL) return;
    uint32_t new_cell_cnt = table->col_cnt * table->row_cnt;

    memset(new_cell_data, 0, new_cell_cnt * sizeof(table->cell_data[0]));

    /*The new column(s) messes up the mapping of `cell_data`*/
    uint32_t old_col_start;
    uint32_t new_col_start;
    uint32_t min_col_cnt = MIN2(old_col_cnt, col_cnt);
    uint32_t row;
    for(row = 0; row < table->row_cnt; row++) {
        old_col_start = row * old_col_cnt;
        new_col_start = row * col_cnt;

        memcpy(&new_cell_data[new_col_start], &table->cell_data[old_col_start],
                  sizeof(new_cell_data[0]) * min_col_cnt);

        /*Free the old cells (only if the table becomes smaller)*/
        int32_t i;
        for(i = 0; i < (int32_t)old_col_cnt - (int32_t)col_cnt; i++) {
            uint32_t idx = old_col_start + min_col_cnt + i;
            if(table->cell_data[idx]->user_data) {
                free(table->cell_data[idx]->user_data);
                table->cell_data[idx]->user_data = NULL;
            }
            free(table->cell_data[idx]);
            table->cell_data[idx] = NULL;
        }
    }

    free(table->cell_data);
    table->cell_data = new_cell_data;

    /*Initialize the new column widths if any*/
    table->col_w = realloc(table->col_w, col_cnt * sizeof(table->col_w[0]));
    assert(table->col_w);
    if(table->col_w == NULL) return;

    uint32_t col;
    for(col = old_col_cnt; col < col_cnt; col++) {
        table->col_w[col] = CONFIG_DPI;
    }

    refr_size_form_row(obj, 0) ;
}

void sinxos_table_set_column_width(sinxos_obj_t * obj, uint32_t col_id, int32_t w)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_table_t * table = (sinxos_table_t *)obj;

    /*Auto expand*/
    if(col_id >= table->col_cnt) sinxos_table_set_column_count(obj, col_id + 1);

    table->col_w[col_id] = w;
    refr_size_form_row(obj, 0);
}

void sinxos_table_add_cell_ctrl(sinxos_obj_t * obj, uint32_t row, uint32_t col, sinxos_table_cell_ctrl_t ctrl)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_table_t * table = (sinxos_table_t *)obj;

    /*Auto expand*/
    if(col >= table->col_cnt) sinxos_table_set_column_count(obj, col + 1);
    if(row >= table->row_cnt) sinxos_table_set_row_count(obj, row + 1);

    uint32_t cell = row * table->col_cnt + col;

    if(is_cell_empty(table->cell_data[cell])) {
        table->cell_data[cell]    = malloc(sizeof(sinxos_table_cell_t) + 1); /*+1: trailing '\0 */
        assert(table->cell_data[cell]);
        if(table->cell_data[cell] == NULL) return;

        table->cell_data[cell]->ctrl = 0;
        table->cell_data[cell]->user_data = NULL;
        table->cell_data[cell]->txt[0] = '\0';
    }

    table->cell_data[cell]->ctrl |= ctrl;
}

void sinxos_table_clear_cell_ctrl(sinxos_obj_t * obj, uint32_t row, uint32_t col, sinxos_table_cell_ctrl_t ctrl)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_table_t * table = (sinxos_table_t *)obj;

    /*Auto expand*/
    if(col >= table->col_cnt) sinxos_table_set_column_count(obj, col + 1);
    if(row >= table->row_cnt) sinxos_table_set_row_count(obj, row + 1);

    uint32_t cell = row * table->col_cnt + col;

    if(is_cell_empty(table->cell_data[cell])) {
        table->cell_data[cell]    = malloc(sizeof(sinxos_table_cell_t) + 1); /*+1: trailing '\0 */
        assert(table->cell_data[cell]);
        if(table->cell_data[cell] == NULL) return;

        table->cell_data[cell]->ctrl = 0;
        table->cell_data[cell]->user_data = NULL;
        table->cell_data[cell]->txt[0] = '\0';
    }

    table->cell_data[cell]->ctrl &= (~ctrl);
}

void sinxos_table_set_cell_user_data(sinxos_obj_t * obj, uint16_t row, uint16_t col, void * user_data)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_table_t * table = (sinxos_table_t *)obj;

    /*Auto expand*/
    if(col >= table->col_cnt) sinxos_table_set_column_count(obj, col + 1);
    if(row >= table->row_cnt) sinxos_table_set_row_count(obj, row + 1);

    uint32_t cell = row * table->col_cnt + col;

    if(is_cell_empty(table->cell_data[cell])) {
        table->cell_data[cell]    = malloc(sizeof(sinxos_table_cell_t) + 1); /*+1: trailing '\0 */
        assert(table->cell_data[cell]);
        if(table->cell_data[cell] == NULL) return;

        table->cell_data[cell]->ctrl = 0;
        table->cell_data[cell]->user_data = NULL;
        table->cell_data[cell]->txt[0] = '\0';
    }

    if(table->cell_data[cell]->user_data) {
        free(table->cell_data[cell]->user_data);
    }

    table->cell_data[cell]->user_data = user_data;
}

/*=====================
 * Getter functions
 *====================*/

const char * sinxos_table_get_cell_value(sinxos_obj_t * obj, uint32_t row, uint32_t col)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_table_t * table = (sinxos_table_t *)obj;
    if(row >= table->row_cnt || col >= table->col_cnt) {
        SINXOS_LOG_WARN("invalid row or column");
        return "";
    }
    uint32_t cell = row * table->col_cnt + col;

    if(is_cell_empty(table->cell_data[cell])) return "";

    return table->cell_data[cell]->txt;
}

uint32_t sinxos_table_get_row_count(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_table_t * table = (sinxos_table_t *)obj;
    return table->row_cnt;
}

uint32_t sinxos_table_get_column_count(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_table_t * table = (sinxos_table_t *)obj;
    return table->col_cnt;
}

int32_t sinxos_table_get_column_width(sinxos_obj_t * obj, uint32_t col)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_table_t * table = (sinxos_table_t *)obj;

    if(col >= table->col_cnt) {
        SINXOS_LOG_WARN("too big 'col_id'. Must be < SINXOS_TABLE_COL_MAX.");
        return 0;
    }

    return table->col_w[col];
}

bool sinxos_table_has_cell_ctrl(sinxos_obj_t * obj, uint32_t row, uint32_t col, sinxos_table_cell_ctrl_t ctrl)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_table_t * table = (sinxos_table_t *)obj;
    if(row >= table->row_cnt || col >= table->col_cnt) {
        SINXOS_LOG_WARN("invalid row or column");
        return false;
    }
    uint32_t cell = row * table->col_cnt + col;

    if(is_cell_empty(table->cell_data[cell])) return false;
    else return (table->cell_data[cell]->ctrl & ctrl) == ctrl;
}

void sinxos_table_get_selected_cell(sinxos_obj_t * obj, uint32_t * row, uint32_t * col)
{
    sinxos_table_t * table = (sinxos_table_t *)obj;
    *row = table->row_act;
    *col = table->col_act;
}

void * sinxos_table_get_cell_user_data(sinxos_obj_t * obj, uint16_t row, uint16_t col)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_table_t * table = (sinxos_table_t *)obj;
    if(row >= table->row_cnt || col >= table->col_cnt) {
        SINXOS_LOG_WARN("invalid row or column");
        return NULL;
    }
    uint32_t cell = row * table->col_cnt + col;

    if(is_cell_empty(table->cell_data[cell])) return NULL;

    return table->cell_data[cell]->user_data;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_table_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_table_t * table = (sinxos_table_t *)obj;

    table->col_cnt = 1;
    table->row_cnt = 1;
    table->col_w = malloc(table->col_cnt * sizeof(table->col_w[0]));
    table->row_h = malloc(table->row_cnt * sizeof(table->row_h[0]));
    table->col_w[0] = CONFIG_DPI;
    table->row_h[0] = CONFIG_DPI;
    table->cell_data = realloc(table->cell_data, table->row_cnt * table->col_cnt * sizeof(sinxos_table_cell_t *));
    table->cell_data[0] = NULL;

    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void sinxos_table_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_table_t * table = (sinxos_table_t *)obj;
    /*Free the cell texts*/
    uint32_t i;
    for(i = 0; i < table->col_cnt * table->row_cnt; i++) {
        if(table->cell_data[i]) {
            if(table->cell_data[i]->user_data) {
                free(table->cell_data[i]->user_data);
                table->cell_data[i]->user_data = NULL;
            }
            free(table->cell_data[i]);
            table->cell_data[i] = NULL;
        }
    }

    if(table->cell_data) free(table->cell_data);
    if(table->row_h) free(table->row_h);
    if(table->col_w) free(table->col_w);
}

static void sinxos_table_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    bool res;

    /*Call the ancestor's event handler*/
    res = sinxos_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_table_t * table = (sinxos_table_t *)obj;

    if(code == GUI_EVENT_STYLE_CHANGED) {
        refr_size_form_row(obj, 0);
    }
    else if(code == GUI_EVENT_GET_SELF_SIZE) {
        sinxos_point_t * p = sinxos_event_get_param(e);
        uint32_t i;
        int32_t w = 0;
        for(i = 0; i < table->col_cnt; i++) w += table->col_w[i];

        int32_t h = 0;
        for(i = 0; i < table->row_cnt; i++) h += table->row_h[i];

        p->x = w - 1;
        p->y = h - 1;
    }
    else if(code == GUI_EVENT_PRESSED || code == GUI_EVENT_PRESSING) {
        uint32_t col;
        uint32_t row;
        bool pr_res = get_pressed_cell(obj, &row, &col);

        if(pr_res == true && (table->col_act != col || table->row_act != row)) {
            table->col_act = col;
            table->row_act = row;
            sinxos_obj_invalidate(obj);
        }
    }
    else if(code == GUI_EVENT_RELEASED) {
        sinxos_obj_invalidate(obj);
        sinxos_indev_t * indev = sinxos_indev_active();
        sinxos_obj_t * scroll_obj = sinxos_indev_get_scroll_obj(indev);
        if(table->col_act != SINXOS_TABLE_CELL_NONE && table->row_act != SINXOS_TABLE_CELL_NONE && scroll_obj == NULL) {
            res = sinxos_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
            if(res != true) return;
        }

        sinxos_indev_type_t indev_type = sinxos_indev_get_type(sinxos_indev_active());
        if(indev_type == SINXOS_INDEV_TYPE_POINTER || indev_type == SINXOS_INDEV_TYPE_BUTTON) {
            table->col_act = SINXOS_TABLE_CELL_NONE;
            table->row_act = SINXOS_TABLE_CELL_NONE;
        }
    }
    else if(code == GUI_EVENT_FOCUSED) {
        sinxos_obj_invalidate(obj);
    }
    else if(code == GUI_EVENT_KEY) {
        int32_t c = *((int32_t *)sinxos_event_get_param(e));
        int32_t col = table->col_act;
        int32_t row = table->row_act;
        if(col == SINXOS_TABLE_CELL_NONE || row == SINXOS_TABLE_CELL_NONE) {
            table->col_act = 0;
            table->row_act = 0;
            scroll_to_selected_cell(obj);
            sinxos_obj_invalidate(obj);
            return;
        }

        if(col >= (int32_t)table->col_cnt) col = 0;
        if(row >= (int32_t)table->row_cnt) row = 0;

        if(c == SINXOS_KEY_LEFT) col--;
        else if(c == SINXOS_KEY_RIGHT) col++;
        else if(c == SINXOS_KEY_UP) row--;
        else if(c == SINXOS_KEY_DOWN) row++;
        else return;

        if(col >= (int32_t)table->col_cnt) {
            if(row < (int32_t)table->row_cnt - 1) {
                col = 0;
                row++;
            }
            else {
                col = table->col_cnt - 1;
            }
        }
        else if(col < 0) {
            if(row != 0) {
                col = table->col_cnt - 1;
                row--;
            }
            else {
                col = 0;
            }
        }

        if(row >= (int32_t)table->row_cnt) {
            row = table->row_cnt - 1;
        }
        else if(row < 0) {
            row = 0;
        }

        if((int32_t)table->col_act != col || (int32_t)table->row_act != row) {
            table->col_act = col;
            table->row_act = row;
            sinxos_obj_invalidate(obj);

            scroll_to_selected_cell(obj);
            res = sinxos_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);

            if(res != true) return;
        }
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        draw_main(e);
    }
}

static void draw_main(sinxos_event_t * e)
{
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_table_t * table = (sinxos_table_t *)obj;
    sinxos_layer_t * layer = sinxos_event_get_layer(e);
    sinxos_area_t clip_area;
    if(!_sinxos_area_intersect(&clip_area, &obj->coords, &layer->_clip_area)) return;

    const sinxos_area_t clip_area_ori = layer->_clip_area;
    layer->_clip_area = clip_area;

    sinxos_point_t txt_size;
    sinxos_area_t cell_area;

    int32_t border_width = sinxos_obj_get_style_border_width(obj, SINXOS_PART_MAIN);
    int32_t bg_top = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_MAIN);
    int32_t bg_bottom = sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_MAIN);
    int32_t bg_left = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN);
    int32_t bg_right = sinxos_obj_get_style_pad_right(obj, SINXOS_PART_MAIN);

    sinxos_state_t state_ori = obj->state;
    obj->state = SINXOS_STATE_DEFAULT;
    obj->skip_trans = 1;
    sinxos_draw_rect_dsc_t rect_dsc_def;
    sinxos_draw_rect_dsc_t rect_dsc_act; /*Passed to the event to modify it*/
    sinxos_draw_rect_dsc_init(&rect_dsc_def);
    sinxos_obj_init_draw_rect_dsc(obj, SINXOS_PART_ITEMS, &rect_dsc_def);

    sinxos_draw_label_dsc_t label_dsc_def;
    sinxos_draw_label_dsc_t label_dsc_act;  /*Passed to the event to modify it*/
    sinxos_draw_label_dsc_init(&label_dsc_def);
    sinxos_obj_init_draw_label_dsc(obj, SINXOS_PART_ITEMS, &label_dsc_def);
    obj->state = state_ori;
    obj->skip_trans = 0;

    uint32_t col;
    uint32_t row;
    uint32_t cell = 0;

    cell_area.y2 = obj->coords.y1 + bg_top - 1 - sinxos_obj_get_scroll_y(obj) + border_width;
    cell_area.x1 = 0;
    cell_area.x2 = 0;
    int32_t scroll_x = sinxos_obj_get_scroll_x(obj) ;
    bool rtl = sinxos_obj_get_style_base_dir(obj, SINXOS_PART_MAIN) == SINXOS_BASE_DIR_RTL;

    /*Handle custom drawer*/
    for(row = 0; row < table->row_cnt; row++) {
        int32_t h_row = table->row_h[row];

        cell_area.y1 = cell_area.y2 + 1;
        cell_area.y2 = cell_area.y1 + h_row - 1;

        if(cell_area.y1 > clip_area.y2) break;

        if(rtl) cell_area.x1 = obj->coords.x2 - bg_right - 1 - scroll_x - border_width;
        else cell_area.x2 = obj->coords.x1 + bg_left - 1 - scroll_x + border_width;

        for(col = 0; col < table->col_cnt; col++) {
            sinxos_table_cell_ctrl_t ctrl = 0;
            if(table->cell_data[cell]) ctrl = table->cell_data[cell]->ctrl;

            if(rtl) {
                cell_area.x2 = cell_area.x1 - 1;
                cell_area.x1 = cell_area.x2 - table->col_w[col] + 1;
            }
            else {
                cell_area.x1 = cell_area.x2 + 1;
                cell_area.x2 = cell_area.x1 + table->col_w[col] - 1;
            }

            uint32_t col_merge = 0;
            for(col_merge = 0; col_merge + col < table->col_cnt - 1; col_merge++) {
                sinxos_table_cell_t * next_cell_data = table->cell_data[cell + col_merge];

                if(is_cell_empty(next_cell_data)) break;

                sinxos_table_cell_ctrl_t merge_ctrl = (sinxos_table_cell_ctrl_t) next_cell_data->ctrl;
                if(merge_ctrl & SINXOS_TABLE_CELL_CTRL_MERGE_RIGHT) {
                    int32_t offset = table->col_w[col + col_merge + 1];

                    if(rtl) cell_area.x1 -= offset;
                    else cell_area.x2 += offset;
                }
                else {
                    break;
                }
            }

            if(cell_area.y2 < clip_area.y1) {
                cell += col_merge + 1;
                col += col_merge;
                continue;
            }

            /*Expand the cell area with a half border to avoid drawing 2 borders next to each other*/
            sinxos_area_t cell_area_border;
            sinxos_area_copy(&cell_area_border, &cell_area);
            if((rect_dsc_def.border_side & SINXOS_BORDER_SIDE_LEFT) && cell_area_border.x1 > obj->coords.x1 + bg_left) {
                cell_area_border.x1 -= rect_dsc_def.border_width / 2;
            }
            if((rect_dsc_def.border_side & SINXOS_BORDER_SIDE_TOP) && cell_area_border.y1 > obj->coords.y1 + bg_top) {
                cell_area_border.y1 -= rect_dsc_def.border_width / 2;
            }
            if((rect_dsc_def.border_side & SINXOS_BORDER_SIDE_RIGHT) && cell_area_border.x2 < obj->coords.x2 - bg_right - 1) {
                cell_area_border.x2 += rect_dsc_def.border_width / 2 + (rect_dsc_def.border_width & 0x1);
            }
            if((rect_dsc_def.border_side & SINXOS_BORDER_SIDE_BOTTOM) &&
               cell_area_border.y2 < obj->coords.y2 - bg_bottom - 1) {
                cell_area_border.y2 += rect_dsc_def.border_width / 2 + (rect_dsc_def.border_width & 0x1);
            }

            sinxos_state_t cell_state = SINXOS_STATE_DEFAULT;
            if(row == table->row_act && col == table->col_act) {
                if(!(obj->state & SINXOS_STATE_SCROLLED) && (obj->state & SINXOS_STATE_PRESSED)) cell_state |= SINXOS_STATE_PRESSED;
                if(obj->state & SINXOS_STATE_FOCUSED) cell_state |= SINXOS_STATE_FOCUSED;
                if(obj->state & SINXOS_STATE_FOCUS_KEY) cell_state |= SINXOS_STATE_FOCUS_KEY;
                if(obj->state & SINXOS_STATE_EDITED) cell_state |= SINXOS_STATE_EDITED;
            }

            /*Set up the draw descriptors*/
            if(cell_state == SINXOS_STATE_DEFAULT) {
                memcpy(&rect_dsc_act, &rect_dsc_def, sizeof(sinxos_draw_rect_dsc_t));
                memcpy(&label_dsc_act, &label_dsc_def, sizeof(sinxos_draw_label_dsc_t));
            }
            /*In other cases get the styles directly without caching them*/
            else {
                obj->state = cell_state;
                obj->skip_trans = 1;
                sinxos_draw_rect_dsc_init(&rect_dsc_act);
                sinxos_draw_label_dsc_init(&label_dsc_act);
                sinxos_obj_init_draw_rect_dsc(obj, SINXOS_PART_ITEMS, &rect_dsc_act);
                sinxos_obj_init_draw_label_dsc(obj, SINXOS_PART_ITEMS, &label_dsc_act);
                obj->state = state_ori;
                obj->skip_trans = 0;
            }

            rect_dsc_act.base.id1 = row;
            rect_dsc_act.base.id2 = col;
            label_dsc_act.base.id1 = row;
            label_dsc_act.base.id2 = col;

            sinxos_draw_rect(layer, &rect_dsc_act, &cell_area_border);

            if(table->cell_data[cell]) {
                const int32_t cell_left = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_ITEMS);
                const int32_t cell_right = sinxos_obj_get_style_pad_right(obj, SINXOS_PART_ITEMS);
                const int32_t cell_top = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_ITEMS);
                const int32_t cell_bottom = sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_ITEMS);
                sinxos_text_flag_t txt_flags = SINXOS_TEXT_FLAG_NONE;
                sinxos_area_t txt_area;

                txt_area.x1 = cell_area.x1 + cell_left;
                txt_area.x2 = cell_area.x2 - cell_right;
                txt_area.y1 = cell_area.y1 + cell_top;
                txt_area.y2 = cell_area.y2 - cell_bottom;

                /*Align the content to the middle if not cropped*/
                bool crop = ctrl & SINXOS_TABLE_CELL_CTRL_TEXT_CROP;
                if(crop) txt_flags = SINXOS_TEXT_FLAG_EXPAND;

                sinxos_text_get_size(&txt_size, table->cell_data[cell]->txt, label_dsc_def.font,
                                 label_dsc_act.letter_space, label_dsc_act.line_space,
                                 sinxos_area_get_width(&txt_area), txt_flags);

                /*Align the content to the middle if not cropped*/
                if(!crop) {
                    txt_area.y1 = cell_area.y1 + h_row / 2 - txt_size.y / 2;
                    txt_area.y2 = cell_area.y1 + h_row / 2 + txt_size.y / 2;
                }

                sinxos_area_t label_clip_area;
                bool label_mask_ok;
                label_mask_ok = _sinxos_area_intersect(&label_clip_area, &clip_area, &cell_area);
                if(label_mask_ok) {
                    layer->_clip_area = label_clip_area;
                    label_dsc_act.text = table->cell_data[cell]->txt;
                    sinxos_draw_label(layer, &label_dsc_act, &txt_area);
                    layer->_clip_area = clip_area;
                }
            }

            cell += col_merge + 1;
            col += col_merge;
        }
    }

    layer->_clip_area = clip_area_ori;
}

/* Refreshes size of the table starting from @start_row row */
static void refr_size_form_row(sinxos_obj_t * obj, uint32_t start_row)
{
    const int32_t cell_pad_left = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_ITEMS);
    const int32_t cell_pad_right = sinxos_obj_get_style_pad_right(obj, SINXOS_PART_ITEMS);
    const int32_t cell_pad_top = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_ITEMS);
    const int32_t cell_pad_bottom = sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_ITEMS);

    int32_t letter_space = sinxos_obj_get_style_text_letter_space(obj, SINXOS_PART_ITEMS);
    int32_t line_space = sinxos_obj_get_style_text_line_space(obj, SINXOS_PART_ITEMS);
    const sinxos_font_t * font = sinxos_obj_get_style_text_font(obj, SINXOS_PART_ITEMS);

    const int32_t minh = sinxos_obj_get_style_min_height(obj, SINXOS_PART_ITEMS);
    const int32_t maxh = sinxos_obj_get_style_max_height(obj, SINXOS_PART_ITEMS);

    sinxos_table_t * table = (sinxos_table_t *)obj;
    uint32_t i;
    for(i = start_row; i < table->row_cnt; i++) {
        int32_t calculated_height = get_row_height(obj, i, font, letter_space, line_space,
                                                   cell_pad_left, cell_pad_right, cell_pad_top, cell_pad_bottom);
        table->row_h[i] = CLAMP(minh, calculated_height, maxh);
    }

    sinxos_obj_refresh_self_size(obj);
    sinxos_obj_invalidate(obj);
}

static void refr_cell_size(sinxos_obj_t * obj, uint32_t row, uint32_t col)
{
    const int32_t cell_pad_left = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_ITEMS);
    const int32_t cell_pad_right = sinxos_obj_get_style_pad_right(obj, SINXOS_PART_ITEMS);
    const int32_t cell_pad_top = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_ITEMS);
    const int32_t cell_pad_bottom = sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_ITEMS);

    int32_t letter_space = sinxos_obj_get_style_text_letter_space(obj, SINXOS_PART_ITEMS);
    int32_t line_space = sinxos_obj_get_style_text_line_space(obj, SINXOS_PART_ITEMS);
    const sinxos_font_t * font = sinxos_obj_get_style_text_font(obj, SINXOS_PART_ITEMS);

    const int32_t minh = sinxos_obj_get_style_min_height(obj, SINXOS_PART_ITEMS);
    const int32_t maxh = sinxos_obj_get_style_max_height(obj, SINXOS_PART_ITEMS);

    sinxos_table_t * table = (sinxos_table_t *)obj;
    int32_t calculated_height = get_row_height(obj, row, font, letter_space, line_space,
                                               cell_pad_left, cell_pad_right, cell_pad_top, cell_pad_bottom);

    int32_t prev_row_size = table->row_h[row];
    table->row_h[row] = CLAMP(minh, calculated_height, maxh);

    /*If the row height haven't changed invalidate only this cell*/
    if(prev_row_size == table->row_h[row]) {
        sinxos_area_t cell_area;
        get_cell_area(obj, row, col, &cell_area);
        sinxos_area_move(&cell_area, obj->coords.x1, obj->coords.y1);
        sinxos_obj_invalidate_area(obj, &cell_area);
    }
    else {
        sinxos_obj_refresh_self_size(obj);
        sinxos_obj_invalidate(obj);
    }
}

static int32_t get_row_height(sinxos_obj_t * obj, uint32_t row_id, const sinxos_font_t * font,
                              int32_t letter_space, int32_t line_space,
                              int32_t cell_left, int32_t cell_right, int32_t cell_top, int32_t cell_bottom)
{
    sinxos_table_t * table = (sinxos_table_t *)obj;

    int32_t h_max = sinxos_font_get_line_height(font) + cell_top + cell_bottom;
    /* Calculate the cell_data index where to start */
    uint32_t row_start = row_id * table->col_cnt;

    /* Traverse the cells in the row_id row */
    uint32_t cell;
    uint32_t col;
    for(cell = row_start, col = 0; cell < row_start + table->col_cnt; cell++, col++) {
        sinxos_table_cell_t * cell_data = table->cell_data[cell];

        if(is_cell_empty(cell_data)) {
            continue;
        }

        int32_t txt_w = table->col_w[col];

        /* Traverse the current row from the first until the penultimate column.
         * Increment the text width if the cell has the SINXOS_TABLE_CELL_CTRL_MERGE_RIGHT control,
         * exit the traversal when the current cell control is not SINXOS_TABLE_CELL_CTRL_MERGE_RIGHT */
        uint32_t col_merge = 0;
        for(col_merge = 0; col_merge + col < table->col_cnt - 1; col_merge++) {
            sinxos_table_cell_t * next_cell_data = table->cell_data[cell + col_merge];

            if(is_cell_empty(next_cell_data)) break;

            sinxos_table_cell_ctrl_t ctrl = (sinxos_table_cell_ctrl_t) next_cell_data->ctrl;
            if(ctrl & SINXOS_TABLE_CELL_CTRL_MERGE_RIGHT) {
                txt_w += table->col_w[col + col_merge + 1];
            }
            else {
                break;
            }
        }

        sinxos_table_cell_ctrl_t ctrl = (sinxos_table_cell_ctrl_t) cell_data->ctrl;

        /*When cropping the text we can assume the row height is equal to the line height*/
        if(ctrl & SINXOS_TABLE_CELL_CTRL_TEXT_CROP) {
            h_max = MAX2(sinxos_font_get_line_height(font) + cell_top + cell_bottom,
                           h_max);
        }
        /*Else we have to calculate the height of the cell text*/
        else {
            sinxos_point_t txt_size;
            txt_w -= cell_left + cell_right;

            sinxos_text_get_size(&txt_size, table->cell_data[cell]->txt, font,
                             letter_space, line_space, txt_w, SINXOS_TEXT_FLAG_NONE);

            h_max = MAX2(txt_size.y + cell_top + cell_bottom, h_max);
            /*Skip until one element after the last merged column*/
            cell += col_merge;
            col += col_merge;
        }
    }

    return h_max;
}

static bool get_pressed_cell(sinxos_obj_t * obj, uint32_t * row, uint32_t * col)
{
    sinxos_table_t * table = (sinxos_table_t *)obj;

    sinxos_indev_type_t type = sinxos_indev_get_type(sinxos_indev_active());
    if(type != SINXOS_INDEV_TYPE_POINTER && type != SINXOS_INDEV_TYPE_BUTTON) {
        if(col) *col = SINXOS_TABLE_CELL_NONE;
        if(row) *row = SINXOS_TABLE_CELL_NONE;
        return false;
    }

    sinxos_point_t p;
    sinxos_indev_get_point(sinxos_indev_active(), &p);

    int32_t tmp;
    if(col) {
        int32_t x = p.x + sinxos_obj_get_scroll_x(obj);

        if(sinxos_obj_get_style_base_dir(obj, SINXOS_PART_MAIN) == SINXOS_BASE_DIR_RTL) {
            x = obj->coords.x2 - sinxos_obj_get_style_pad_right(obj, SINXOS_PART_MAIN) - x;
        }
        else {
            x -= obj->coords.x1;
            x -= sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN);
        }

        *col = 0;
        tmp = 0;
        for(*col = 0; *col < table->col_cnt; (*col)++) {
            tmp += table->col_w[*col];
            if(x < tmp) break;
        }
    }

    if(row) {
        int32_t y = p.y + sinxos_obj_get_scroll_y(obj);;
        y -= obj->coords.y1;
        y -= sinxos_obj_get_style_pad_top(obj, SINXOS_PART_MAIN);

        *row = 0;
        tmp = 0;

        for(*row = 0; *row < table->row_cnt; (*row)++) {
            tmp += table->row_h[*row];
            if(y < tmp) break;
        }
    }

    return true;
}

/* Returns number of bytes to allocate based on chars configuration */
static size_t get_cell_txt_len(const char * txt)
{
    size_t retval = 0;

#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    retval = sizeof(sinxos_table_cell_t) + _sinxos_text_ap_calc_bytes_count(txt) + 1;
#else
    retval = sizeof(sinxos_table_cell_t) + strlen(txt) + 1;
#endif

    return retval;
}

/* Copy txt into dst skipping the format byte */
static void copy_cell_txt(sinxos_table_cell_t * dst, const char * txt)
{
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    _sinxos_text_ap_proc(txt, dst->txt);
#else
    strcpy(dst->txt, txt);
#endif
}

static void get_cell_area(sinxos_obj_t * obj, uint32_t row, uint32_t col, sinxos_area_t * area)
{
    sinxos_table_t * table = (sinxos_table_t *)obj;

    uint32_t c;
    area->x1 = 0;
    for(c = 0; c < col; c++) {
        area->x1 += table->col_w[c];
    }

    bool rtl = sinxos_obj_get_style_base_dir(obj, SINXOS_PART_MAIN) == SINXOS_BASE_DIR_RTL;
    if(rtl) {
        area->x1 += sinxos_obj_get_scroll_x(obj);
        int32_t w = sinxos_obj_get_width(obj);
        area->x2 = w - area->x1 - sinxos_obj_get_style_pad_right(obj, 0);
        area->x1 = area->x2 - table->col_w[col];
    }
    else {
        area->x1 -= sinxos_obj_get_scroll_x(obj);
        area->x1 += sinxos_obj_get_style_pad_left(obj, 0);
        area->x2 = area->x1 + table->col_w[col] - 1;
    }

    uint32_t r;
    area->y1 = 0;
    for(r = 0; r < row; r++) {
        area->y1 += table->row_h[r];
    }

    area->y1 += sinxos_obj_get_style_pad_top(obj, 0);
    area->y1 -= sinxos_obj_get_scroll_y(obj);
    area->y2 = area->y1 + table->row_h[row] - 1;

}

static void scroll_to_selected_cell(sinxos_obj_t * obj)
{
    sinxos_table_t * table = (sinxos_table_t *)obj;

    sinxos_area_t a;
    get_cell_area(obj, table->row_act, table->col_act, &a);
    if(a.x1 < 0) {
        sinxos_obj_scroll_by_bounded(obj, -a.x1, 0, SINXOS_ANIM_ON);
    }
    else if(a.x2 > sinxos_obj_get_width(obj)) {
        sinxos_obj_scroll_by_bounded(obj, sinxos_obj_get_width(obj) - a.x2, 0, SINXOS_ANIM_ON);
    }

    if(a.y1 < 0) {
        sinxos_obj_scroll_by_bounded(obj, 0, -a.y1, SINXOS_ANIM_ON);
    }
    else if(a.y2 > sinxos_obj_get_height(obj)) {
        sinxos_obj_scroll_by_bounded(obj, 0, sinxos_obj_get_height(obj) - a.y2, SINXOS_ANIM_ON);
    }

}
#endif
