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
#include "sinxos/gui/controls/sinxos-layout.h"
#include "sinxos/gui/sinxos-gui-global.h"

#ifdef CONFIG_USE_GRID

#define layout_list_def SINXOS_GLOBAL_DEFAULT()->layout_list

/**
 * Some helper defines
 */
#define IS_FR(x)       (x >= SINXOS_COORD_MAX - 100)
#define IS_CONTENT(x)  (x == SINXOS_COORD_MAX - 101)
#define GET_FR(x)      (x - (SINXOS_COORD_MAX - 100))

/**********************
 *      TYPEDEFS
 **********************/
typedef struct {
    uint32_t col;
    uint32_t row;
    sinxos_point_t grid_abs;
} item_repos_hint_t;

typedef struct {
    int32_t * x;
    int32_t * y;
    int32_t * w;
    int32_t * h;
    uint32_t col_num;
    uint32_t row_num;
    int32_t grid_w;
    int32_t grid_h;
} _sinxos_grid_calc_t;

/**********************
 *  GLOBAL PROTOTYPES
 **********************/

/**********************
 *  STATIC PROTOTYPES
 **********************/
static void grid_update(sinxos_obj_t * cont, void * user_data);
static void calc(sinxos_obj_t * obj, _sinxos_grid_calc_t * calc);
static void calc_free(_sinxos_grid_calc_t * calc);
static void calc_cols(sinxos_obj_t * cont, _sinxos_grid_calc_t * c);
static void calc_rows(sinxos_obj_t * cont, _sinxos_grid_calc_t * c);
static void item_repos(sinxos_obj_t * item, _sinxos_grid_calc_t * c, item_repos_hint_t * hint);
static int32_t grid_align(int32_t cont_size, bool auto_size, sinxos_grid_align_t align, int32_t gap,
                          uint32_t track_num,
                          int32_t * size_array, int32_t * pos_array, bool reverse);
static uint32_t count_tracks(const int32_t * templ);

static inline const int32_t * get_col_dsc(sinxos_obj_t * obj)
{
    return sinxos_obj_get_style_grid_column_dsc_array(obj, 0);
}
static inline const int32_t * get_row_dsc(sinxos_obj_t * obj)
{
    return sinxos_obj_get_style_grid_row_dsc_array(obj, 0);
}
static inline int32_t get_col_pos(sinxos_obj_t * obj)
{
    return sinxos_obj_get_style_grid_cell_column_pos(obj, 0);
}
static inline int32_t get_row_pos(sinxos_obj_t * obj)
{
    return sinxos_obj_get_style_grid_cell_row_pos(obj, 0);
}
static inline int32_t get_col_span(sinxos_obj_t * obj)
{
    return sinxos_obj_get_style_grid_cell_column_span(obj, 0);
}
static inline int32_t get_row_span(sinxos_obj_t * obj)
{
    return sinxos_obj_get_style_grid_cell_row_span(obj, 0);
}
static inline sinxos_grid_align_t get_cell_col_align(sinxos_obj_t * obj)
{
    return sinxos_obj_get_style_grid_cell_x_align(obj, 0);
}
static inline sinxos_grid_align_t get_cell_row_align(sinxos_obj_t * obj)
{
    return sinxos_obj_get_style_grid_cell_y_align(obj, 0);
}
static inline sinxos_grid_align_t get_grid_col_align(sinxos_obj_t * obj)
{
    return sinxos_obj_get_style_grid_column_align(obj, 0);
}
static inline sinxos_grid_align_t get_grid_row_align(sinxos_obj_t * obj)
{
    return sinxos_obj_get_style_grid_row_align(obj, 0);
}
static inline int32_t get_margin_hor(sinxos_obj_t * obj)
{
    return sinxos_obj_get_style_margin_left(obj, SINXOS_PART_MAIN)
           + sinxos_obj_get_style_margin_right(obj, SINXOS_PART_MAIN);
}
static inline int32_t get_margin_ver(sinxos_obj_t * obj)
{
    return sinxos_obj_get_style_margin_top(obj, SINXOS_PART_MAIN)
           + sinxos_obj_get_style_margin_bottom(obj, SINXOS_PART_MAIN);
}

/**********************
 *  GLOBAL VARIABLES
 **********************/

/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/
#ifdef CONFIG_USE_LOG
    #define SINXOS_TRACE_LAYOUT(...) SINXOS_LOG_TRACE(__VA_ARGS__)
#else
    #define SINXOS_TRACE_LAYOUT(...)
#endif

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

void sinxos_grid_init(void)
{
    layout_list_def[SINXOS_LAYOUT_GRID].cb = grid_update;
    layout_list_def[SINXOS_LAYOUT_GRID].user_data = NULL;
}

void sinxos_obj_set_grid_dsc_array(sinxos_obj_t * obj, const int32_t col_dsc[], const int32_t row_dsc[])
{
    sinxos_obj_set_style_grid_column_dsc_array(obj, col_dsc, 0);
    sinxos_obj_set_style_grid_row_dsc_array(obj, row_dsc, 0);
    sinxos_obj_set_style_layout(obj, SINXOS_LAYOUT_GRID, 0);
}

void sinxos_obj_set_grid_align(sinxos_obj_t * obj, sinxos_grid_align_t column_align, sinxos_grid_align_t row_align)
{
    sinxos_obj_set_style_grid_column_align(obj, column_align, 0);
    sinxos_obj_set_style_grid_row_align(obj, row_align, 0);

}

void sinxos_obj_set_grid_cell(sinxos_obj_t * obj, sinxos_grid_align_t x_align, int32_t col_pos, int32_t col_span,
                          sinxos_grid_align_t y_align, int32_t row_pos, int32_t row_span)

{
    sinxos_obj_set_style_grid_cell_column_pos(obj, col_pos, 0);
    sinxos_obj_set_style_grid_cell_row_pos(obj, row_pos, 0);
    sinxos_obj_set_style_grid_cell_x_align(obj, x_align, 0);
    sinxos_obj_set_style_grid_cell_column_span(obj, col_span, 0);
    sinxos_obj_set_style_grid_cell_row_span(obj, row_span, 0);
    sinxos_obj_set_style_grid_cell_y_align(obj, y_align, 0);

    sinxos_obj_mark_layout_as_dirty(sinxos_obj_get_parent(obj));
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void grid_update(sinxos_obj_t * cont, void * user_data)
{
    SINXOS_LOG_INFO("update %p container", (void *)cont);

    //    const int32_t * col_templ = get_col_dsc(cont);
    //    const int32_t * row_templ = get_row_dsc(cont);
    //    if(col_templ == NULL || row_templ == NULL) return;

    _sinxos_grid_calc_t c;
    calc(cont, &c);

    item_repos_hint_t hint;
    memset(&hint, 0, sizeof(hint));

    /*Calculate the grids absolute x and y coordinates.
     *It will be used as helper during item repositioning to avoid calculating this value for every children*/
    int32_t pad_left = sinxos_obj_get_style_space_left(cont, SINXOS_PART_MAIN);
    int32_t pad_top = sinxos_obj_get_style_space_top(cont, SINXOS_PART_MAIN);
    hint.grid_abs.x = pad_left + cont->coords.x1 - sinxos_obj_get_scroll_x(cont);
    hint.grid_abs.y = pad_top + cont->coords.y1 - sinxos_obj_get_scroll_y(cont);

    uint32_t i;
    for(i = 0; i < cont->spec_attr->child_cnt; i++) {
        sinxos_obj_t * item = cont->spec_attr->children[i];
        item_repos(item, &c, &hint);
    }
    calc_free(&c);

    int32_t w_set = sinxos_obj_get_style_width(cont, SINXOS_PART_MAIN);
    int32_t h_set = sinxos_obj_get_style_height(cont, SINXOS_PART_MAIN);
    if(w_set == SINXOS_SIZE_CONTENT || h_set == SINXOS_SIZE_CONTENT) {
        sinxos_obj_refr_size(cont);
    }

    sinxos_obj_send_event(cont, GUI_EVENT_LAYOUT_CHANGED, NULL);

    SINXOS_TRACE_LAYOUT("finished");
}

/**
 * Calculate the grid cells coordinates
 * @param cont an object that has a grid
 * @param calc store the calculated cells sizes here
 * @note `_sinxos_grid_calc_free(calc_out)` needs to be called when `calc_out` is not needed anymore
 */
static void calc(sinxos_obj_t * cont, _sinxos_grid_calc_t * calc_out)
{
    if(sinxos_obj_get_child(cont, 0) == NULL) {
        memset(calc_out, 0, sizeof(_sinxos_grid_calc_t));
        return;
    }

    calc_rows(cont, calc_out);
    calc_cols(cont, calc_out);

    int32_t col_gap = sinxos_obj_get_style_pad_column(cont, SINXOS_PART_MAIN);
    int32_t row_gap = sinxos_obj_get_style_pad_row(cont, SINXOS_PART_MAIN);

    bool rev = sinxos_obj_get_style_base_dir(cont, SINXOS_PART_MAIN) == SINXOS_BASE_DIR_RTL;

    int32_t w_set = sinxos_obj_get_style_width(cont, SINXOS_PART_MAIN);
    int32_t h_set = sinxos_obj_get_style_height(cont, SINXOS_PART_MAIN);
    bool auto_w = w_set == SINXOS_SIZE_CONTENT && !cont->w_layout;
    int32_t cont_w = sinxos_obj_get_content_width(cont);
    calc_out->grid_w = grid_align(cont_w, auto_w, get_grid_col_align(cont), col_gap, calc_out->col_num, calc_out->w,
                                  calc_out->x, rev);

    bool auto_h = h_set == SINXOS_SIZE_CONTENT && !cont->h_layout;
    int32_t cont_h = sinxos_obj_get_content_height(cont);
    calc_out->grid_h = grid_align(cont_h, auto_h, get_grid_row_align(cont), row_gap, calc_out->row_num, calc_out->h,
                                  calc_out->y, false);
}

/**
 * Free the a grid calculation's data
 * @param calc pointer to the calculated grid cell coordinates
 */
static void calc_free(_sinxos_grid_calc_t * calc)
{
    free(calc->x);
    free(calc->y);
    free(calc->w);
    free(calc->h);
}

static void calc_cols(sinxos_obj_t * cont, _sinxos_grid_calc_t * c)
{

    const int32_t * col_templ;
    col_templ = get_col_dsc(cont);
    bool subgrid = false;
    if(col_templ == NULL) {
        sinxos_obj_t * parent = sinxos_obj_get_parent(cont);
        col_templ = get_col_dsc(parent);
        if(col_templ == NULL) {
            SINXOS_LOG_WARN("No col descriptor found even on the parent");
            return;
        }

        int32_t pos = get_col_pos(cont);
        int32_t span = get_col_span(cont);

        int32_t * col_templ_sub = malloc(sizeof(int32_t) * (span + 1));
        memcpy(col_templ_sub, &col_templ[pos], sizeof(int32_t) * span);
        col_templ_sub[span] = SINXOS_GRID_TEMPLATE_LAST;
        col_templ = col_templ_sub;
        subgrid = true;
    }

    int32_t cont_w = sinxos_obj_get_content_width(cont);

    c->col_num = count_tracks(col_templ);
    c->x = malloc(sizeof(int32_t) * c->col_num);
    c->w = malloc(sizeof(int32_t) * c->col_num);

    /*Set sizes for CONTENT cells*/
    uint32_t i;
    for(i = 0; i < c->col_num; i++) {
        int32_t size = SINXOS_COORD_MIN;
        if(IS_CONTENT(col_templ[i])) {
            /*Check the size of children of this cell*/
            uint32_t ci;
            for(ci = 0; ci < sinxos_obj_get_child_count(cont); ci++) {
                sinxos_obj_t * item = sinxos_obj_get_child(cont, ci);
                if(sinxos_obj_has_flag_any(item, SINXOS_OBJ_FLAG_IGNORE_LAYOUT | SINXOS_OBJ_FLAG_HIDDEN | SINXOS_OBJ_FLAG_FLOATING)) continue;
                uint32_t col_span = get_col_span(item);
                if(col_span != 1) continue;

                uint32_t col_pos = get_col_pos(item);
                if(col_pos != i) continue;

                size = MAX2(size, sinxos_obj_get_width(item));
            }
            if(size >= 0) c->w[i] = size;
            else c->w[i] = 0;
        }
    }

    uint32_t col_fr_cnt = 0;
    int32_t grid_w = 0;

    for(i = 0; i < c->col_num; i++) {
        int32_t x = col_templ[i];
        if(IS_FR(x)) {
            col_fr_cnt += GET_FR(x);
        }
        else if(IS_CONTENT(x)) {
            grid_w += c->w[i];
        }
        else {
            c->w[i] = x;
            grid_w += x;
        }
    }

    int32_t col_gap = sinxos_obj_get_style_pad_column(cont, SINXOS_PART_MAIN);
    cont_w -= col_gap * (c->col_num - 1);
    int32_t free_w = cont_w - grid_w;
    if(free_w < 0) free_w = 0;

    int32_t last_fr_i = -1;
    int32_t last_fr_x = 0;
    for(i = 0; i < c->col_num; i++) {
        int32_t x = col_templ[i];
        if(IS_FR(x)) {
            int32_t f = GET_FR(x);
            c->w[i] = (free_w * f) / col_fr_cnt;
            last_fr_i = i;
            last_fr_x = f;
        }
    }

    /*To avoid rounding errors set the last FR track to the remaining size */
    if(last_fr_i >= 0) {
        c->w[last_fr_i] = free_w - ((free_w * (col_fr_cnt - last_fr_x)) / col_fr_cnt);
    }

    if(subgrid) {
        free((void *)col_templ);
    }
}

static void calc_rows(sinxos_obj_t * cont, _sinxos_grid_calc_t * c)
{
    const int32_t * row_templ;
    row_templ = get_row_dsc(cont);
    bool subgrid = false;
    if(row_templ == NULL) {
        sinxos_obj_t * parent = sinxos_obj_get_parent(cont);
        row_templ = get_row_dsc(parent);
        if(row_templ == NULL) {
            SINXOS_LOG_WARN("No row descriptor found even on the parent");
            return;
        }

        int32_t pos = get_row_pos(cont);
        int32_t span = get_row_span(cont);

        int32_t * row_templ_sub = malloc(sizeof(int32_t) * (span + 1));
        memcpy(row_templ_sub, &row_templ[pos], sizeof(int32_t) * span);
        row_templ_sub[span] = SINXOS_GRID_TEMPLATE_LAST;
        row_templ = row_templ_sub;
        subgrid = true;
    }

    c->row_num = count_tracks(row_templ);
    c->y = malloc(sizeof(int32_t) * c->row_num);
    c->h = malloc(sizeof(int32_t) * c->row_num);
    /*Set sizes for CONTENT cells*/
    uint32_t i;
    for(i = 0; i < c->row_num; i++) {
        int32_t size = SINXOS_COORD_MIN;
        if(IS_CONTENT(row_templ[i])) {
            /*Check the size of children of this cell*/
            uint32_t ci;
            for(ci = 0; ci < sinxos_obj_get_child_count(cont); ci++) {
                sinxos_obj_t * item = sinxos_obj_get_child(cont, ci);
                if(sinxos_obj_has_flag_any(item, SINXOS_OBJ_FLAG_IGNORE_LAYOUT | SINXOS_OBJ_FLAG_HIDDEN | SINXOS_OBJ_FLAG_FLOATING)) continue;
                uint32_t row_span = get_row_span(item);
                if(row_span != 1) continue;

                uint32_t row_pos = get_row_pos(item);
                if(row_pos != i) continue;

                size = MAX2(size, sinxos_obj_get_height(item));
            }
            if(size >= 0) c->h[i] = size;
            else c->h[i] = 0;
        }
    }

    uint32_t row_fr_cnt = 0;
    int32_t grid_h = 0;

    for(i = 0; i < c->row_num; i++) {
        int32_t x = row_templ[i];
        if(IS_FR(x)) {
            row_fr_cnt += GET_FR(x);
        }
        else if(IS_CONTENT(x)) {
            grid_h += c->h[i];
        }
        else {
            c->h[i] = x;
            grid_h += x;
        }
    }

    int32_t row_gap = sinxos_obj_get_style_pad_row(cont, SINXOS_PART_MAIN);
    int32_t cont_h = sinxos_obj_get_content_height(cont) - row_gap * (c->row_num - 1);
    int32_t free_h = cont_h - grid_h;
    if(free_h < 0) free_h = 0;

    int32_t last_fr_i = -1;
    int32_t last_fr_x = 0;
    for(i = 0; i < c->row_num; i++) {
        int32_t x = row_templ[i];
        if(IS_FR(x)) {
            int32_t f = GET_FR(x);
            c->h[i] = (free_h * f) / row_fr_cnt;
            last_fr_i = i;
            last_fr_x = f;
        }
    }

    /*To avoid rounding errors set the last FR track to the remaining size */
    if(last_fr_i >= 0) {
        c->h[last_fr_i] = free_h - ((free_h * (row_fr_cnt - last_fr_x)) / row_fr_cnt);
    }

    if(subgrid) {
        free((void *)row_templ);
    }
}

/**
 * Reposition a grid item in its cell
 * @param item a grid item to reposition
 * @param calc the calculated grid of `cont`
 * @param child_id_ext helper value if the ID of the child is know (order from the oldest) else -1
 * @param grid_abs helper value, the absolute position of the grid, NULL if unknown
 */
static void item_repos(sinxos_obj_t * item, _sinxos_grid_calc_t * c, item_repos_hint_t * hint)
{
    if(sinxos_obj_has_flag_any(item, SINXOS_OBJ_FLAG_IGNORE_LAYOUT | SINXOS_OBJ_FLAG_HIDDEN | SINXOS_OBJ_FLAG_FLOATING)) return;
    uint32_t col_span = get_col_span(item);
    uint32_t row_span = get_row_span(item);
    if(row_span == 0 || col_span == 0) return;

    uint32_t col_pos = get_col_pos(item);
    uint32_t row_pos = get_row_pos(item);
    sinxos_grid_align_t col_align = get_cell_col_align(item);
    sinxos_grid_align_t row_align = get_cell_row_align(item);

    int32_t col_x1 = c->x[col_pos];
    int32_t col_x2 = c->x[col_pos + col_span - 1] + c->w[col_pos + col_span - 1];
    int32_t col_w = col_x2 - col_x1;

    int32_t row_y1 = c->y[row_pos];
    int32_t row_y2 = c->y[row_pos + row_span - 1] + c->h[row_pos + row_span - 1];
    int32_t row_h = row_y2 - row_y1;

    /*If the item has RTL base dir switch start and end*/
    if(sinxos_obj_get_style_base_dir(item, SINXOS_PART_MAIN) == SINXOS_BASE_DIR_RTL) {
        if(col_align == SINXOS_GRID_ALIGN_START) col_align = SINXOS_GRID_ALIGN_END;
        else if(col_align == SINXOS_GRID_ALIGN_END) col_align = SINXOS_GRID_ALIGN_START;
    }

    int32_t x;
    int32_t y;
    int32_t item_w = sinxos_area_get_width(&item->coords);
    int32_t item_h = sinxos_area_get_height(&item->coords);

    switch(col_align) {
        default:
        case SINXOS_GRID_ALIGN_START:
            x = c->x[col_pos] + sinxos_obj_get_style_margin_left(item, SINXOS_PART_MAIN);
            item->w_layout = 0;
            break;
        case SINXOS_GRID_ALIGN_STRETCH:
            x = c->x[col_pos] + sinxos_obj_get_style_margin_left(item, SINXOS_PART_MAIN);
            item_w = col_w - get_margin_hor(item);
            item->w_layout = 1;
            break;
        case SINXOS_GRID_ALIGN_CENTER:
            x = c->x[col_pos] + (col_w - item_w) / 2 + (sinxos_obj_get_style_margin_left(item, SINXOS_PART_MAIN) -
                                                        sinxos_obj_get_style_margin_right(item, SINXOS_PART_MAIN)) / 2;
            item->w_layout = 0;
            break;
        case SINXOS_GRID_ALIGN_END:
            x = c->x[col_pos] + col_w - sinxos_obj_get_width(item) - sinxos_obj_get_style_margin_right(item, SINXOS_PART_MAIN);
            item->w_layout = 0;
            break;
    }

    switch(row_align) {
        default:
        case SINXOS_GRID_ALIGN_START:
            y = c->y[row_pos] + sinxos_obj_get_style_margin_top(item, SINXOS_PART_MAIN);
            item->h_layout = 0;
            break;
        case SINXOS_GRID_ALIGN_STRETCH:
            y = c->y[row_pos] + sinxos_obj_get_style_margin_top(item, SINXOS_PART_MAIN);
            item_h = row_h - get_margin_ver(item);
            item->h_layout = 1;
            break;
        case SINXOS_GRID_ALIGN_CENTER:
            y = c->y[row_pos] + (row_h - item_h) / 2 + (sinxos_obj_get_style_margin_top(item, SINXOS_PART_MAIN) -
                                                        sinxos_obj_get_style_margin_bottom(item, SINXOS_PART_MAIN)) / 2;
            item->h_layout = 0;
            break;
        case SINXOS_GRID_ALIGN_END:
            y = c->y[row_pos] + row_h - sinxos_obj_get_height(item) - sinxos_obj_get_style_margin_bottom(item, SINXOS_PART_MAIN);
            item->h_layout = 0;
            break;
    }

    /*Set a new size if required*/
    if(sinxos_obj_get_width(item) != item_w || sinxos_obj_get_height(item) != item_h) {
        sinxos_area_t old_coords;
        sinxos_area_copy(&old_coords, &item->coords);
        sinxos_obj_invalidate(item);
        sinxos_area_set_width(&item->coords, item_w);
        sinxos_area_set_height(&item->coords, item_h);
        sinxos_obj_invalidate(item);
        sinxos_obj_send_event(item, GUI_EVENT_SIZE_CHANGED, &old_coords);
        sinxos_obj_send_event(sinxos_obj_get_parent(item), GUI_EVENT_CHILD_CHANGED, item);

    }

    /*Handle percentage value of translate*/
    int32_t tr_x = sinxos_obj_get_style_translate_x(item, SINXOS_PART_MAIN);
    int32_t tr_y = sinxos_obj_get_style_translate_y(item, SINXOS_PART_MAIN);
    int32_t w = sinxos_obj_get_width(item);
    int32_t h = sinxos_obj_get_height(item);
    if(SINXOS_COORD_IS_PCT(tr_x)) tr_x = (w * SINXOS_COORD_GET_PCT(tr_x)) / 100;
    if(SINXOS_COORD_IS_PCT(tr_y)) tr_y = (h * SINXOS_COORD_GET_PCT(tr_y)) / 100;

    x += tr_x;
    y += tr_y;

    int32_t diff_x = hint->grid_abs.x + x - item->coords.x1;
    int32_t diff_y = hint->grid_abs.y + y - item->coords.y1;
    if(diff_x || diff_y) {
        sinxos_obj_invalidate(item);
        item->coords.x1 += diff_x;
        item->coords.x2 += diff_x;
        item->coords.y1 += diff_y;
        item->coords.y2 += diff_y;
        sinxos_obj_invalidate(item);
        sinxos_obj_move_children_by(item, diff_x, diff_y, false);
    }
}

/**
 * Place the grid track according to align methods. It keeps the track sizes but sets their position.
 * It can process both columns or rows according to the passed parameters.
 * @param cont_size size of the containers content area (width/height)
 * @param auto_size true: the container has auto size in the current direction
 * @param align align method
 * @param gap grid gap
 * @param track_num number of tracks
 * @param size_array array with the track sizes
 * @param pos_array write the positions of the tracks here
 * @return the total size of the grid
 */
static int32_t grid_align(int32_t cont_size,  bool auto_size, sinxos_grid_align_t align, int32_t gap,
                          uint32_t track_num,
                          int32_t * size_array, int32_t * pos_array, bool reverse)
{
    int32_t grid_size = 0;
    uint32_t i;

    if(auto_size) {
        pos_array[0] = 0;
    }
    else {
        /*With spaced alignment gap will be calculated from the remaining space*/
        if(align == SINXOS_GRID_ALIGN_SPACE_AROUND || align == SINXOS_GRID_ALIGN_SPACE_BETWEEN || align == SINXOS_GRID_ALIGN_SPACE_EVENLY) {
            gap = 0;
            if(track_num == 1) align = SINXOS_GRID_ALIGN_CENTER;
        }

        /*Get the full grid size with gap*/
        for(i = 0; i < track_num; i++) {
            grid_size += size_array[i] + gap;
        }
        grid_size -= gap;

        /*Calculate the position of the first item and set gap is necessary*/
        switch(align) {
            case SINXOS_GRID_ALIGN_START:
                pos_array[0] = 0;
                break;
            case SINXOS_GRID_ALIGN_CENTER:
                pos_array[0] = (cont_size - grid_size) / 2;
                break;
            case SINXOS_GRID_ALIGN_END:
                pos_array[0] = cont_size - grid_size;
                break;
            case SINXOS_GRID_ALIGN_SPACE_BETWEEN:
                pos_array[0] = 0;
                gap = (int32_t)(cont_size - grid_size) / (int32_t)(track_num - 1);
                break;
            case SINXOS_GRID_ALIGN_SPACE_AROUND:
                gap = (int32_t)(cont_size - grid_size) / (int32_t)(track_num);
                pos_array[0] = gap / 2;
                break;
            case SINXOS_GRID_ALIGN_SPACE_EVENLY:
                gap = (int32_t)(cont_size - grid_size) / (int32_t)(track_num + 1);
                pos_array[0] = gap;
                break;
            default:
                break;
        }
    }

    /*Set the position of all tracks from the start position, gaps and track sizes*/
    for(i = 0; i < track_num - 1; i++) {
        pos_array[i + 1] = pos_array[i] + size_array[i] + gap;
    }

    int32_t total_gird_size = pos_array[track_num - 1] + size_array[track_num - 1] - pos_array[0];

    if(reverse) {
        for(i = 0; i < track_num; i++) {
            pos_array[i] = cont_size - pos_array[i] - size_array[i];
        }

    }

    /*Return the full size of the grid*/
    return total_gird_size;
}

static uint32_t count_tracks(const int32_t * templ)
{
    uint32_t i;
    for(i = 0; templ[i] != SINXOS_GRID_TEMPLATE_LAST; i++);

    return i;
}

#endif /*CONFIG_USE_GRID*/
