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

#include "sinxos/gui/controls/sinxos-chart.h"
#include "sinxos/math/math.h"
#include "sinxos/sinxos-ll.h"

#ifdef CONFIG_USE_CHART

#define MY_CLASS &sinxos_chart_class

#define SINXOS_CHART_HDIV_DEF 3
#define SINXOS_CHART_VDIV_DEF 5
#define SINXOS_CHART_POINT_CNT_DEF 10
#define SINXOS_CHART_LABEL_MAX_TEXT_LENGTH 16


static void sinxos_chart_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_chart_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_chart_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);

static void draw_div_lines(sinxos_obj_t * obj, sinxos_layer_t * layer);
static void draw_series_line(sinxos_obj_t * obj, sinxos_layer_t * layer);
static void draw_series_bar(sinxos_obj_t * obj, sinxos_layer_t * layer);
static void draw_series_scatter(sinxos_obj_t * obj, sinxos_layer_t * layer);
static void draw_cursors(sinxos_obj_t * obj, sinxos_layer_t * layer);
static uint32_t get_index_from_x(sinxos_obj_t * obj, int32_t x);
static void invalidate_point(sinxos_obj_t * obj, uint32_t i);
static void new_points_alloc(sinxos_obj_t * obj, sinxos_chart_series_t * ser, uint32_t cnt, int32_t ** a);

/**********************
 *  STATIC VARIABLES
 **********************/

const sinxos_obj_class_t sinxos_chart_class = {
    .constructor_cb = sinxos_chart_constructor,
    .destructor_cb = sinxos_chart_destructor,
    .event_cb = sinxos_chart_event,
    .width_def = SINXOS_PCT(100),
    .height_def = CONFIG_DPI * 2,
    .instance_size = sizeof(sinxos_chart_t),
    .base_class = &sinxos_obj_class,
    .name = "chart",
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

sinxos_obj_t * sinxos_chart_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

void sinxos_chart_set_type(sinxos_obj_t * obj, sinxos_chart_type_t type)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    if(chart->type == type) return;

    if(chart->type == SINXOS_CHART_TYPE_SCATTER) {
        sinxos_chart_series_t * ser;
        SINXOS_LL_READ_BACK(&chart->series_ll, ser) {
            free(ser->x_points);
            ser->x_points = NULL;
        }
    }

    if(type == SINXOS_CHART_TYPE_SCATTER) {
        sinxos_chart_series_t * ser;
        SINXOS_LL_READ_BACK(&chart->series_ll, ser) {
            ser->x_points = malloc(sizeof(sinxos_point_t) * chart->point_cnt);
            assert(ser->x_points);
            if(ser->x_points == NULL) return;
        }
    }

    chart->type = type;

    sinxos_chart_refresh(obj);
}

void sinxos_chart_set_point_count(sinxos_obj_t * obj, uint32_t cnt)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    if(chart->point_cnt == cnt) return;

    sinxos_chart_series_t * ser;

    if(cnt < 1) cnt = 1;

    SINXOS_LL_READ_BACK(&chart->series_ll, ser) {
        if(chart->type == SINXOS_CHART_TYPE_SCATTER) {
            if(!ser->x_ext_buf_assigned) new_points_alloc(obj, ser, cnt, &ser->x_points);
        }
        if(!ser->y_ext_buf_assigned) new_points_alloc(obj, ser, cnt, &ser->y_points);
        ser->start_point = 0;
    }

    chart->point_cnt = cnt;

    sinxos_chart_refresh(obj);
}

void sinxos_chart_set_range(sinxos_obj_t * obj, sinxos_chart_axis_t axis, int32_t min, int32_t max)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    max = max == min ? max + 1 : max;

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    switch(axis) {
        case SINXOS_CHART_AXIS_PRIMARY_Y:
            chart->ymin[0] = min;
            chart->ymax[0] = max;
            break;
        case SINXOS_CHART_AXIS_SECONDARY_Y:
            chart->ymin[1] = min;
            chart->ymax[1] = max;
            break;
        case SINXOS_CHART_AXIS_PRIMARY_X:
            chart->xmin[0] = min;
            chart->xmax[0] = max;
            break;
        case SINXOS_CHART_AXIS_SECONDARY_X:
            chart->xmin[1] = min;
            chart->xmax[1] = max;
            break;
        default:
            SINXOS_LOG_WARN("Invalid axis: %d", axis);
            return;
    }

    sinxos_chart_refresh(obj);
}

void sinxos_chart_set_update_mode(sinxos_obj_t * obj, sinxos_chart_update_mode_t update_mode)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    if(chart->update_mode == update_mode) return;

    chart->update_mode = update_mode;
    sinxos_obj_invalidate(obj);
}

void sinxos_chart_set_div_line_count(sinxos_obj_t * obj, uint8_t hdiv, uint8_t vdiv)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    if(chart->hdiv_cnt == hdiv && chart->vdiv_cnt == vdiv) return;

    chart->hdiv_cnt = hdiv;
    chart->vdiv_cnt = vdiv;

    sinxos_obj_invalidate(obj);
}

sinxos_chart_type_t sinxos_chart_get_type(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    return chart->type;
}

uint32_t sinxos_chart_get_point_count(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    return chart->point_cnt;
}

uint32_t sinxos_chart_get_x_start_point(const sinxos_obj_t * obj, sinxos_chart_series_t * ser)
{
    assert(ser);

    return ser->start_point;
}

void sinxos_chart_get_point_pos_by_id(sinxos_obj_t * obj, sinxos_chart_series_t * ser, uint32_t id, sinxos_point_t * p_out)
{
    assert(obj);
    assert(ser);
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    if(id >= chart->point_cnt) {
        SINXOS_LOG_WARN("Invalid index: %"PRIu32, id);
        p_out->x = 0;
        p_out->y = 0;
        return;
    }

    int32_t w = sinxos_obj_get_content_width(obj);
    int32_t h = sinxos_obj_get_content_height(obj);

    if(chart->type == SINXOS_CHART_TYPE_LINE) {
        p_out->x = (w * id) / (chart->point_cnt - 1);
    }
    else if(chart->type == SINXOS_CHART_TYPE_SCATTER) {
        p_out->x = sinxos_map(ser->x_points[id], chart->xmin[ser->x_axis_sec], chart->xmax[ser->x_axis_sec], 0, w);
    }
    else if(chart->type == SINXOS_CHART_TYPE_BAR) {
        uint32_t ser_cnt = sinxos_ll_get_len(&chart->series_ll);
        int32_t ser_gap = sinxos_obj_get_style_pad_column(obj, SINXOS_PART_ITEMS);

        /*Gap between the columns on adjacent X ticks*/
        int32_t block_gap = sinxos_obj_get_style_pad_column(obj, SINXOS_PART_MAIN);

        int32_t block_w = (w - ((chart->point_cnt - 1) * block_gap)) / chart->point_cnt;

        p_out->x = (int32_t)((int32_t)(w - block_w) * id) / (chart->point_cnt - 1);
        sinxos_chart_series_t * ser_i = NULL;
        uint32_t ser_idx = 0;
        SINXOS_LL_READ_BACK(&chart->series_ll, ser_i) {
            if(ser_i == ser) break;
            ser_idx++;
        }

        p_out->x = (int32_t)((int32_t)(w + block_gap) * id) / chart->point_cnt;
        p_out->x += block_w * ser_idx / ser_cnt;

        int32_t col_w = (block_w - (ser_gap * (ser_cnt - 1))) / ser_cnt;
        p_out->x += col_w / 2;
    }

    int32_t border_width = sinxos_obj_get_style_border_width(obj, SINXOS_PART_MAIN);
    p_out->x += sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN) + border_width;
    p_out->x -= sinxos_obj_get_scroll_left(obj);

    uint32_t start_point = chart->update_mode == SINXOS_CHART_UPDATE_MODE_SHIFT ? ser->start_point : 0;
    id = ((int32_t)start_point + id) % chart->point_cnt;
    int32_t temp_y = 0;
    temp_y = (int32_t)((int32_t)ser->y_points[id] - chart->ymin[ser->y_axis_sec]) * h;
    temp_y = temp_y / (chart->ymax[ser->y_axis_sec] - chart->ymin[ser->y_axis_sec]);
    p_out->y = h - temp_y;
    p_out->y += sinxos_obj_get_style_pad_top(obj, SINXOS_PART_MAIN) + border_width;
    p_out->y -= sinxos_obj_get_scroll_top(obj);
}

void sinxos_chart_refresh(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_obj_invalidate(obj);
}

/*======================
 * Series
 *=====================*/

sinxos_chart_series_t * sinxos_chart_add_series(sinxos_obj_t * obj, sinxos_color_t color, sinxos_chart_axis_t axis)
{
    SINXOS_LOG_INFO("begin");

    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_chart_t * chart    = (sinxos_chart_t *)obj;

    /* Allocate space for a new series and add it to the chart series linked list */
    sinxos_chart_series_t * ser = sinxos_ll_ins_tail(&chart->series_ll);
    assert(ser);
    if(ser == NULL) return NULL;

    /* Allocate memory for point_cnt points, handle failure below */
    ser->y_points = malloc(sizeof(int32_t) * chart->point_cnt);
    assert(ser->y_points);

    if(chart->type == SINXOS_CHART_TYPE_SCATTER) {
        ser->x_points = malloc(sizeof(int32_t) * chart->point_cnt);
        assert(ser->x_points);
        if(NULL == ser->x_points) {
            free(ser->y_points);
            sinxos_ll_remove(&chart->series_ll, ser);
            free(ser);
            return NULL;
        }
    }
    else {
        ser->x_points = NULL;
    }

    if(ser->y_points == NULL) {
        sinxos_ll_remove(&chart->series_ll, ser);
        free(ser);
        return NULL;
    }

    /* Set series properties on successful allocation */
    ser->color = color;
    ser->start_point = 0;
    ser->y_ext_buf_assigned = false;
    ser->hidden = 0;
    ser->x_axis_sec = axis & SINXOS_CHART_AXIS_SECONDARY_X ? 1 : 0;
    ser->y_axis_sec = axis & SINXOS_CHART_AXIS_SECONDARY_Y ? 1 : 0;

    uint32_t i;
    const int32_t def = SINXOS_CHART_POINT_NONE;
    int32_t * p_tmp = ser->y_points;
    for(i = 0; i < chart->point_cnt; i++) {
        *p_tmp = def;
        p_tmp++;
    }

    return ser;
}

void sinxos_chart_remove_series(sinxos_obj_t * obj, sinxos_chart_series_t * series)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(series);

    sinxos_chart_t * chart    = (sinxos_chart_t *)obj;
    if(!series->y_ext_buf_assigned && series->y_points) free(series->y_points);
    if(!series->x_ext_buf_assigned && series->x_points) free(series->x_points);

    sinxos_ll_remove(&chart->series_ll, series);
    free(series);

    return;
}

void sinxos_chart_hide_series(sinxos_obj_t * chart, sinxos_chart_series_t * series, bool hide)
{
    SINXOS_ASSERT_OBJ(chart, MY_CLASS);
    assert(series);

    series->hidden = hide ? 1 : 0;
    sinxos_chart_refresh(chart);
}

void sinxos_chart_set_series_color(sinxos_obj_t * chart, sinxos_chart_series_t * series, sinxos_color_t color)
{
    SINXOS_ASSERT_OBJ(chart, MY_CLASS);
    assert(series);

    series->color = color;
    sinxos_chart_refresh(chart);
}

void sinxos_chart_set_x_start_point(sinxos_obj_t * obj, sinxos_chart_series_t * ser, uint32_t id)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    if(id >= chart->point_cnt) return;
    ser->start_point = id;
}

sinxos_chart_series_t * sinxos_chart_get_series_next(const sinxos_obj_t * obj, const sinxos_chart_series_t * ser)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    if(ser == NULL) return sinxos_ll_get_head(&chart->series_ll);
    else return sinxos_ll_get_next(&chart->series_ll, ser);
}

/*=====================
 * Cursor
 *====================*/

sinxos_chart_cursor_t  * sinxos_chart_add_cursor(sinxos_obj_t * obj, sinxos_color_t color, sinxos_dir_t dir)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    sinxos_chart_cursor_t * cursor = sinxos_ll_ins_head(&chart->cursor_ll);
    assert(cursor);
    if(cursor == NULL) return NULL;

    sinxos_point_set(&cursor->pos, SINXOS_CHART_POINT_NONE, SINXOS_CHART_POINT_NONE);
    cursor->point_id = SINXOS_CHART_POINT_NONE;
    cursor->pos_set = 0;
    cursor->color = color;
    cursor->dir = dir;

    return cursor;
}

void sinxos_chart_set_cursor_pos(sinxos_obj_t * chart, sinxos_chart_cursor_t * cursor, sinxos_point_t * pos)
{
    assert(cursor);

    cursor->pos = *pos;
    cursor->pos_set = 1;
    sinxos_chart_refresh(chart);
}

void sinxos_chart_set_cursor_point(sinxos_obj_t * chart, sinxos_chart_cursor_t * cursor, sinxos_chart_series_t * ser, uint32_t point_id)
{
    assert(cursor);

    cursor->point_id = point_id;
    cursor->pos_set = 0;
    if(ser == NULL) ser = sinxos_chart_get_series_next(chart, NULL);
    cursor->ser = ser;
    sinxos_chart_refresh(chart);
}

sinxos_point_t sinxos_chart_get_cursor_point(sinxos_obj_t * chart, sinxos_chart_cursor_t * cursor)
{
    assert(cursor);

    return cursor->pos;
}

/*=====================
 * Set/Get value(s)
 *====================*/

void sinxos_chart_set_all_value(sinxos_obj_t * obj, sinxos_chart_series_t * ser, int32_t value)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    uint32_t i;
    for(i = 0; i < chart->point_cnt; i++) {
        ser->y_points[i] = value;
    }
    ser->start_point = 0;
    sinxos_chart_refresh(obj);
}

void sinxos_chart_set_next_value(sinxos_obj_t * obj, sinxos_chart_series_t * ser, int32_t value)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    ser->y_points[ser->start_point] = value;
    invalidate_point(obj, ser->start_point);
    ser->start_point = (ser->start_point + 1) % chart->point_cnt;
    invalidate_point(obj, ser->start_point);
}

void sinxos_chart_set_next_value2(sinxos_obj_t * obj, sinxos_chart_series_t * ser, int32_t x_value, int32_t y_value)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;

    if(chart->type != SINXOS_CHART_TYPE_SCATTER) {
        SINXOS_LOG_WARN("Type must be SINXOS_CHART_TYPE_SCATTER");
        return;
    }

    ser->x_points[ser->start_point] = x_value;
    ser->y_points[ser->start_point] = y_value;
    ser->start_point = (ser->start_point + 1) % chart->point_cnt;
    invalidate_point(obj, ser->start_point);
}

void sinxos_chart_set_value_by_id(sinxos_obj_t * obj, sinxos_chart_series_t * ser, uint32_t id, int32_t value)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);
    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;

    if(id >= chart->point_cnt) return;
    ser->y_points[id] = value;
    invalidate_point(obj, id);
}

void sinxos_chart_set_value_by_id2(sinxos_obj_t * obj, sinxos_chart_series_t * ser, uint32_t id, int32_t x_value,
                               int32_t y_value)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);
    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;

    if(chart->type != SINXOS_CHART_TYPE_SCATTER) {
        SINXOS_LOG_WARN("Type must be SINXOS_CHART_TYPE_SCATTER");
        return;
    }

    if(id >= chart->point_cnt) return;
    ser->x_points[id] = x_value;
    ser->y_points[id] = y_value;
    invalidate_point(obj, id);
}

void sinxos_chart_set_ext_y_array(sinxos_obj_t * obj, sinxos_chart_series_t * ser, int32_t array[])
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);

    if(!ser->y_ext_buf_assigned && ser->y_points) free(ser->y_points);
    ser->y_ext_buf_assigned = true;
    ser->y_points = array;
    sinxos_obj_invalidate(obj);
}

void sinxos_chart_set_ext_x_array(sinxos_obj_t * obj, sinxos_chart_series_t * ser, int32_t array[])
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);

    if(!ser->x_ext_buf_assigned && ser->x_points) free(ser->x_points);
    ser->x_ext_buf_assigned = true;
    ser->x_points = array;
    sinxos_obj_invalidate(obj);
}

int32_t * sinxos_chart_get_y_array(const sinxos_obj_t * obj, sinxos_chart_series_t * ser)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);
    return ser->y_points;
}

int32_t * sinxos_chart_get_x_array(const sinxos_obj_t * obj, sinxos_chart_series_t * ser)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);
    return ser->x_points;
}

uint32_t sinxos_chart_get_pressed_point(const sinxos_obj_t * obj)
{
    sinxos_chart_t * chart = (sinxos_chart_t *)obj;
    return chart->pressed_point_id;
}

int32_t sinxos_chart_get_first_point_center_offset(sinxos_obj_t * obj)
{
    sinxos_chart_t * chart = (sinxos_chart_t *)obj;

    int32_t x_ofs = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN);
    if(chart->type == SINXOS_CHART_TYPE_BAR) {
        sinxos_obj_update_layout(obj);
        /*Gap between the columns on ~adjacent X*/
        int32_t block_gap = sinxos_obj_get_style_pad_column(obj, SINXOS_PART_MAIN);
        int32_t w = sinxos_obj_get_content_width(obj);
        int32_t block_w = (w + block_gap) / (chart->point_cnt);

        x_ofs += (block_w - block_gap) / 2;
    }

    return x_ofs;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_chart_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_chart_t * chart = (sinxos_chart_t *)obj;

    sinxos_ll_init(&chart->series_ll, sizeof(sinxos_chart_series_t));
    sinxos_ll_init(&chart->cursor_ll, sizeof(sinxos_chart_cursor_t));

    chart->ymin[0] = 0;
    chart->xmin[0] = 0;
    chart->ymin[1] = 0;
    chart->xmin[1] = 0;
    chart->ymax[0] = 100;
    chart->xmax[0] = 100;
    chart->ymax[1] = 100;
    chart->xmax[1] = 100;

    chart->hdiv_cnt    = SINXOS_CHART_HDIV_DEF;
    chart->vdiv_cnt    = SINXOS_CHART_VDIV_DEF;
    chart->point_cnt   = SINXOS_CHART_POINT_CNT_DEF;
    chart->pressed_point_id  = SINXOS_CHART_POINT_NONE;
    chart->type        = SINXOS_CHART_TYPE_LINE;
    chart->update_mode = SINXOS_CHART_UPDATE_MODE_SHIFT;

    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void sinxos_chart_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_chart_t * chart = (sinxos_chart_t *)obj;
    sinxos_chart_series_t * ser;
    while(chart->series_ll.head) {
        ser = sinxos_ll_get_head(&chart->series_ll);
        if(!ser) continue;

        if(!ser->y_ext_buf_assigned) free(ser->y_points);
        if(!ser->x_ext_buf_assigned) free(ser->x_points);

        sinxos_ll_remove(&chart->series_ll, ser);
        free(ser);
    }
    sinxos_ll_clear(&chart->series_ll);

    sinxos_chart_cursor_t * cur;
    while(chart->cursor_ll.head) {
        cur = sinxos_ll_get_head(&chart->cursor_ll);
        sinxos_ll_remove(&chart->cursor_ll, cur);
        free(cur);
    }
    sinxos_ll_clear(&chart->cursor_ll);

    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void sinxos_chart_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    /*Call the ancestor's event handler*/
    bool res;

    res = sinxos_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    if(code == GUI_EVENT_PRESSED) {
        sinxos_indev_t * indev = sinxos_indev_active();
        sinxos_point_t p;
        sinxos_indev_get_point(indev, &p);

        p.x -= obj->coords.x1;
        uint32_t id = get_index_from_x(obj, p.x + sinxos_obj_get_scroll_left(obj));
        if(id != (uint32_t)chart->pressed_point_id) {
            invalidate_point(obj, id);
            invalidate_point(obj, chart->pressed_point_id);
            chart->pressed_point_id = id;
            sinxos_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
        }
    }
    else if(code == GUI_EVENT_RELEASED) {
        invalidate_point(obj, chart->pressed_point_id);
        chart->pressed_point_id = SINXOS_CHART_POINT_NONE;
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        sinxos_layer_t * layer = sinxos_event_get_layer(e);
        draw_div_lines(obj, layer);

        if(sinxos_ll_is_empty(&chart->series_ll) == false) {
            if(chart->type == SINXOS_CHART_TYPE_LINE) draw_series_line(obj, layer);
            else if(chart->type == SINXOS_CHART_TYPE_BAR) draw_series_bar(obj, layer);
            else if(chart->type == SINXOS_CHART_TYPE_SCATTER) draw_series_scatter(obj, layer);
        }

        draw_cursors(obj, layer);
    }
}

static void draw_div_lines(sinxos_obj_t * obj, sinxos_layer_t * layer)
{
    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;

    sinxos_area_t series_clip_area;
    bool mask_ret = _sinxos_area_intersect(&series_clip_area, &obj->coords, &layer->_clip_area);
    if(mask_ret == false) return;

    const sinxos_area_t clip_area_ori = layer->_clip_area;
    layer->_clip_area = series_clip_area;

    int16_t i;
    int16_t i_start;
    int16_t i_end;
    int32_t border_width = sinxos_obj_get_style_border_width(obj, SINXOS_PART_MAIN);
    int32_t pad_left = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN) + border_width;
    int32_t pad_top = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_MAIN) + border_width;
    int32_t w = sinxos_obj_get_content_width(obj);
    int32_t h = sinxos_obj_get_content_height(obj);

    sinxos_draw_line_dsc_t line_dsc;
    sinxos_draw_line_dsc_init(&line_dsc);
    sinxos_obj_init_draw_line_dsc(obj, SINXOS_PART_MAIN, &line_dsc);

    sinxos_opa_t border_opa = sinxos_obj_get_style_border_opa(obj, SINXOS_PART_MAIN);
    int32_t border_w = sinxos_obj_get_style_border_width(obj, SINXOS_PART_MAIN);
    sinxos_border_side_t border_side = sinxos_obj_get_style_border_side(obj, SINXOS_PART_MAIN);

    int32_t scroll_left = sinxos_obj_get_scroll_left(obj);
    int32_t scroll_top = sinxos_obj_get_scroll_top(obj);
    if(chart->hdiv_cnt != 0) {
        int32_t y_ofs = obj->coords.y1 + pad_top - scroll_top;
        line_dsc.p1.x = obj->coords.x1;
        line_dsc.p2.x = obj->coords.x2;

        i_start = 0;
        i_end = chart->hdiv_cnt;
        if(border_opa > SINXOS_OPA_MIN && border_w > 0) {
            if((border_side & SINXOS_BORDER_SIDE_TOP) && (sinxos_obj_get_style_pad_top(obj, SINXOS_PART_MAIN) == 0)) i_start++;
            if((border_side & SINXOS_BORDER_SIDE_BOTTOM) && (sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_MAIN) == 0)) i_end--;
        }

        for(i = i_start; i < i_end; i++) {
            line_dsc.p1.y = (int32_t)((int32_t)h * i) / (chart->hdiv_cnt - 1);
            line_dsc.p1.y += y_ofs;
            line_dsc.p2.y = line_dsc.p1.y;
            line_dsc.base.id1 = i;

            sinxos_draw_line(layer, &line_dsc);
        }
    }

    if(chart->vdiv_cnt != 0) {
        int32_t x_ofs = obj->coords.x1 + pad_left - scroll_left;
        line_dsc.p1.y = obj->coords.y1;
        line_dsc.p2.y = obj->coords.y2;
        i_start = 0;
        i_end = chart->vdiv_cnt;
        if(border_opa > SINXOS_OPA_MIN && border_w > 0) {
            if((border_side & SINXOS_BORDER_SIDE_LEFT) && (sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN) == 0)) i_start++;
            if((border_side & SINXOS_BORDER_SIDE_RIGHT) && (sinxos_obj_get_style_pad_right(obj, SINXOS_PART_MAIN) == 0)) i_end--;
        }

        for(i = i_start; i < i_end; i++) {
            line_dsc.p1.x = (int32_t)((int32_t)w * i) / (chart->vdiv_cnt - 1);
            line_dsc.p1.x += x_ofs;
            line_dsc.p2.x = line_dsc.p1.x;
            line_dsc.base.id1 = i;

            sinxos_draw_line(layer, &line_dsc);
        }
    }

    layer->_clip_area = clip_area_ori;
}

static void draw_series_line(sinxos_obj_t * obj, sinxos_layer_t * layer)
{
    sinxos_area_t clip_area;
    if(_sinxos_area_intersect(&clip_area, &obj->coords, &layer->_clip_area) == false) return;

    const sinxos_area_t clip_area_ori = layer->_clip_area;
    layer->_clip_area = clip_area;

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    if(chart->point_cnt < 2) return;

    uint32_t i;
    int32_t border_width = sinxos_obj_get_style_border_width(obj, SINXOS_PART_MAIN);
    int32_t pad_left = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN) + border_width;
    int32_t pad_top = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_MAIN) + border_width;
    int32_t w     = sinxos_obj_get_content_width(obj);
    int32_t h     = sinxos_obj_get_content_height(obj);
    int32_t x_ofs = obj->coords.x1 + pad_left - sinxos_obj_get_scroll_left(obj);
    int32_t y_ofs = obj->coords.y1 + pad_top - sinxos_obj_get_scroll_top(obj);
    sinxos_chart_series_t * ser;

    sinxos_area_t series_clip_area;
    bool mask_ret = _sinxos_area_intersect(&series_clip_area, &obj->coords, &layer->_clip_area);
    if(mask_ret == false) return;

    sinxos_draw_line_dsc_t line_dsc;
    sinxos_draw_line_dsc_init(&line_dsc);
    sinxos_obj_init_draw_line_dsc(obj, SINXOS_PART_ITEMS, &line_dsc);

    sinxos_draw_rect_dsc_t point_dsc_default;
    sinxos_draw_rect_dsc_init(&point_dsc_default);
    sinxos_obj_init_draw_rect_dsc(obj, SINXOS_PART_INDICATOR, &point_dsc_default);

    int32_t point_w = sinxos_obj_get_style_width(obj, SINXOS_PART_INDICATOR) / 2;
    int32_t point_h = sinxos_obj_get_style_height(obj, SINXOS_PART_INDICATOR) / 2;

    /*Do not bother with line ending is the point will over it*/
    if(MIN2(point_w, point_h) > line_dsc.width / 2) line_dsc.raw_end = 1;
    if(line_dsc.width == 1) line_dsc.raw_end = 1;

    /*If there are at least as many points as pixels then draw only vertical lines*/
    bool crowded_mode = (int32_t)chart->point_cnt >= w;

    /*Go through all data lines*/
    SINXOS_LL_READ_BACK(&chart->series_ll, ser) {
        if(ser->hidden) continue;
        line_dsc.color = ser->color;
        point_dsc_default.bg_color = ser->color;
        line_dsc.base.id2 = 0;
        point_dsc_default.base.id2 = 0;

        int32_t start_point = chart->update_mode == SINXOS_CHART_UPDATE_MODE_SHIFT ? ser->start_point : 0;

        line_dsc.p1.x = x_ofs;
        line_dsc.p2.x = x_ofs;

        int32_t p_act = start_point;
        int32_t p_prev = start_point;
        int32_t y_tmp = (int32_t)((int32_t)ser->y_points[p_prev] - chart->ymin[ser->y_axis_sec]) * h;
        y_tmp  = y_tmp / (chart->ymax[ser->y_axis_sec] - chart->ymin[ser->y_axis_sec]);
        line_dsc.p2.y   = h - y_tmp + y_ofs;

        sinxos_value_precise_t y_min = line_dsc.p2.y;
        sinxos_value_precise_t y_max = line_dsc.p2.y;

        for(i = 0; i < chart->point_cnt; i++) {
            line_dsc.p1.x = line_dsc.p2.x;
            line_dsc.p1.y = line_dsc.p2.y;

            if(line_dsc.p1.x > clip_area_ori.x2 + point_w + 1) break;
            line_dsc.p2.x = (sinxos_value_precise_t)((w * i) / (chart->point_cnt - 1)) + x_ofs;

            p_act = (start_point + i) % chart->point_cnt;

            y_tmp = (int32_t)((int32_t)ser->y_points[p_act] - chart->ymin[ser->y_axis_sec]) * h;
            y_tmp = y_tmp / (chart->ymax[ser->y_axis_sec] - chart->ymin[ser->y_axis_sec]);
            line_dsc.p2.y  = h - y_tmp + y_ofs;

            if(line_dsc.p2.x < clip_area_ori.x1 - point_w - 1) {
                p_prev = p_act;
                continue;
            }

            /*Don't draw the first point. A second point is also required to draw the line*/
            if(i != 0) {
                if(crowded_mode) {
                    if(ser->y_points[p_prev] != SINXOS_CHART_POINT_NONE && ser->y_points[p_act] != SINXOS_CHART_POINT_NONE) {
                        /*Draw only one vertical line between the min and max y-values on the same x-value*/
                        y_max = MAX2(y_max, line_dsc.p2.y);
                        y_min = MIN2(y_min, line_dsc.p2.y);
                        if(line_dsc.p1.x != line_dsc.p2.x) {
                            sinxos_value_precise_t y_cur = line_dsc.p2.y;
                            line_dsc.p2.x--;         /*It's already on the next x value*/
                            line_dsc.p1.x = line_dsc.p2.x;
                            line_dsc.p1.y = y_min;
                            line_dsc.p2.y = y_max;
                            if(line_dsc.p1.y == line_dsc.p2.y) line_dsc.p2.y++;    /*If they are the same no line will be drawn*/
                            sinxos_draw_line(layer, &line_dsc);
                            line_dsc.p2.x++;         /*Compensate the previous x--*/
                            y_min = y_cur;  /*Start the line of the next x from the current last y*/
                            y_max = y_cur;
                        }
                    }
                }
                else {
                    sinxos_area_t point_area;
                    point_area.x1 = (int32_t)line_dsc.p1.x - point_w;
                    point_area.x2 = (int32_t)line_dsc.p1.x + point_w;
                    point_area.y1 = (int32_t)line_dsc.p1.y - point_h;
                    point_area.y2 = (int32_t)line_dsc.p1.y + point_h;

                    if(ser->y_points[p_prev] != SINXOS_CHART_POINT_NONE && ser->y_points[p_act] != SINXOS_CHART_POINT_NONE) {
                        line_dsc.base.id2 = i;
                        sinxos_draw_line(layer, &line_dsc);
                    }

                    if(point_w && point_h && ser->y_points[p_prev] != SINXOS_CHART_POINT_NONE) {
                        point_dsc_default.base.id2 = i - 1;
                        sinxos_draw_rect(layer, &point_dsc_default, &point_area);
                    }
                }

            }
            p_prev = p_act;
        }

        /*Draw the last point*/
        if(!crowded_mode && i == chart->point_cnt) {

            if(ser->y_points[p_act] != SINXOS_CHART_POINT_NONE) {
                sinxos_area_t point_area;
                point_area.x1 = (int32_t)line_dsc.p2.x - point_w;
                point_area.x2 = (int32_t)line_dsc.p2.x + point_w;
                point_area.y1 = (int32_t)line_dsc.p2.y - point_h;
                point_area.y2 = (int32_t)line_dsc.p2.y + point_h;
                point_dsc_default.base.id2 = i - 1;
                sinxos_draw_rect(layer, &point_dsc_default, &point_area);
            }

            point_dsc_default.base.id1++;
            line_dsc.base.id1++;
        }
    }

    layer->_clip_area = clip_area_ori;
}

static void draw_series_scatter(sinxos_obj_t * obj, sinxos_layer_t * layer)
{

    sinxos_area_t clip_area;
    if(_sinxos_area_intersect(&clip_area, &obj->coords, &layer->_clip_area) == false) return;

    const sinxos_area_t clip_area_ori = layer->_clip_area;
    layer->_clip_area = clip_area;

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;

    uint32_t i;
    int32_t border_width = sinxos_obj_get_style_border_width(obj, SINXOS_PART_MAIN);
    int32_t pad_left = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN);
    int32_t pad_top = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_MAIN);
    int32_t w     = sinxos_obj_get_content_width(obj);
    int32_t h     = sinxos_obj_get_content_height(obj);
    int32_t x_ofs = obj->coords.x1 + pad_left + border_width - sinxos_obj_get_scroll_left(obj);
    int32_t y_ofs = obj->coords.y1 + pad_top + border_width - sinxos_obj_get_scroll_top(obj);
    sinxos_chart_series_t * ser;

    sinxos_draw_line_dsc_t line_dsc;
    sinxos_draw_line_dsc_init(&line_dsc);
    sinxos_obj_init_draw_line_dsc(obj, SINXOS_PART_ITEMS, &line_dsc);

    sinxos_draw_rect_dsc_t point_dsc_default;
    sinxos_draw_rect_dsc_init(&point_dsc_default);
    sinxos_obj_init_draw_rect_dsc(obj, SINXOS_PART_INDICATOR, &point_dsc_default);

    int32_t point_w = sinxos_obj_get_style_width(obj, SINXOS_PART_INDICATOR) / 2;
    int32_t point_h = sinxos_obj_get_style_height(obj, SINXOS_PART_INDICATOR) / 2;

    /*Do not bother with line ending is the point will over it*/
    if(MIN2(point_w, point_h) > line_dsc.width / 2) line_dsc.raw_end = 1;
    if(line_dsc.width == 1) line_dsc.raw_end = 1;

    /*Go through all data lines*/
    SINXOS_LL_READ_BACK(&chart->series_ll, ser) {
        if(ser->hidden) continue;
        line_dsc.color = ser->color;
        point_dsc_default.bg_color = ser->color;

        int32_t start_point = chart->update_mode == SINXOS_CHART_UPDATE_MODE_SHIFT ? ser->start_point : 0;

        line_dsc.p1.x = x_ofs;
        line_dsc.p2.x = x_ofs;

        int32_t p_act = start_point;
        int32_t p_prev = start_point;
        if(ser->y_points[p_act] != SINXOS_CHART_POINT_CNT_DEF) {
            line_dsc.p2.x = sinxos_map(ser->x_points[p_act], chart->xmin[ser->x_axis_sec], chart->xmax[ser->x_axis_sec], 0, w);
            line_dsc.p2.x += x_ofs;

            line_dsc.p2.y = sinxos_map(ser->y_points[p_act], chart->ymin[ser->y_axis_sec], chart->ymax[ser->y_axis_sec], 0, h);
            line_dsc.p2.y = h - line_dsc.p2.y;
            line_dsc.p2.y += y_ofs;
        }
        else {
            line_dsc.p2.x = (sinxos_value_precise_t)SINXOS_COORD_MIN;
            line_dsc.p2.y = (sinxos_value_precise_t)SINXOS_COORD_MIN;
        }

        for(i = 0; i < chart->point_cnt; i++) {
            line_dsc.p1.x = line_dsc.p2.x;
            line_dsc.p1.y = line_dsc.p2.y;

            p_act = (start_point + i) % chart->point_cnt;
            if(ser->y_points[p_act] != SINXOS_CHART_POINT_NONE) {
                line_dsc.p2.y = sinxos_map(ser->y_points[p_act], chart->ymin[ser->y_axis_sec], chart->ymax[ser->y_axis_sec], 0, h);
                line_dsc.p2.y = h - line_dsc.p2.y;
                line_dsc.p2.y += y_ofs;

                line_dsc.p2.x = sinxos_map(ser->x_points[p_act], chart->xmin[ser->x_axis_sec], chart->xmax[ser->x_axis_sec], 0, w);
                line_dsc.p2.x += x_ofs;
            }
            else {
                p_prev = p_act;
                continue;
            }

            /*Don't draw the first point. A second point is also required to draw the line*/
            if(i != 0) {
                sinxos_area_t point_area;
                point_area.x1 = (int32_t)line_dsc.p1.x - point_w;
                point_area.x2 = (int32_t)line_dsc.p1.x + point_w;
                point_area.y1 = (int32_t)line_dsc.p1.y - point_h;
                point_area.y2 = (int32_t)line_dsc.p1.y + point_h;

                if(ser->y_points[p_prev] != SINXOS_CHART_POINT_NONE && ser->y_points[p_act] != SINXOS_CHART_POINT_NONE) {
                    line_dsc.base.id2 = i;
                    sinxos_draw_line(layer, &line_dsc);
                    if(point_w && point_h) {
                        point_dsc_default.base.id2 = i;
                        sinxos_draw_rect(layer, &point_dsc_default, &point_area);
                    }
                }

                p_prev = p_act;
            }

            /*Draw the last point*/
            if(i == chart->point_cnt) {

                if(ser->y_points[p_act] != SINXOS_CHART_POINT_NONE) {
                    sinxos_area_t point_area;
                    point_area.x1 = (int32_t)line_dsc.p2.x - point_w;
                    point_area.x2 = (int32_t)line_dsc.p2.x + point_w;
                    point_area.y1 = (int32_t)line_dsc.p2.y - point_h;
                    point_area.y2 = (int32_t)line_dsc.p2.y + point_h;

                    point_dsc_default.base.id2 = i;
                    sinxos_draw_rect(layer, &point_dsc_default, &point_area);
                }
            }
        }
        line_dsc.base.id1++;
        point_dsc_default.base.id1++;
        layer->_clip_area = clip_area_ori;
    }
}

static void draw_series_bar(sinxos_obj_t * obj, sinxos_layer_t * layer)
{
    sinxos_area_t clip_area;
    if(_sinxos_area_intersect(&clip_area, &obj->coords, &layer->_clip_area) == false) return;

    const sinxos_area_t clip_area_ori = layer->_clip_area;
    layer->_clip_area = clip_area;

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;

    uint32_t i;
    sinxos_area_t col_a;
    int32_t pad_left = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN);
    int32_t pad_top = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_MAIN);
    int32_t w = sinxos_obj_get_content_width(obj);
    int32_t h  = sinxos_obj_get_content_height(obj);
    int32_t y_tmp;
    sinxos_chart_series_t * ser;
    uint32_t ser_cnt = sinxos_ll_get_len(&chart->series_ll);
    int32_t block_gap = sinxos_obj_get_style_pad_column(obj, SINXOS_PART_MAIN);  /*Gap between the column on ~adjacent X*/
    int32_t block_w = (w - ((chart->point_cnt - 1) * block_gap)) / chart->point_cnt;
    int32_t ser_gap = sinxos_obj_get_style_pad_column(obj, SINXOS_PART_ITEMS); /*Gap between the columns on the ~same X*/
    int32_t col_w = (block_w - (ser_cnt - 1) * ser_gap) / ser_cnt;
    if(col_w < 1) col_w  = 1;

    int32_t border_w = sinxos_obj_get_style_border_width(obj, SINXOS_PART_MAIN);
    int32_t x_ofs = pad_left - sinxos_obj_get_scroll_left(obj) + border_w;
    int32_t y_ofs = pad_top - sinxos_obj_get_scroll_top(obj) + border_w;

    sinxos_draw_rect_dsc_t col_dsc;
    sinxos_draw_rect_dsc_init(&col_dsc);
    sinxos_obj_init_draw_rect_dsc(obj, SINXOS_PART_ITEMS, &col_dsc);
    col_dsc.bg_grad.dir = SINXOS_GRAD_DIR_NONE;
    col_dsc.bg_opa = SINXOS_OPA_COVER;

    /*Make the cols longer with `radius` to clip the rounding from the bottom*/
    col_a.y2 = obj->coords.y2 + col_dsc.radius;

    /*Go through all points*/
    for(i = 0; i < chart->point_cnt; i++) {
        int32_t x_act = (int32_t)((int32_t)(w - block_w) * i) / (chart->point_cnt - 1) + obj->coords.x1 + x_ofs;
        col_dsc.base.id2 = i;
        col_dsc.base.id1 = 0;

        /*Draw the current point of all data line*/
        SINXOS_LL_READ(&chart->series_ll, ser) {
            if(ser->hidden) continue;

            int32_t start_point = chart->update_mode == SINXOS_CHART_UPDATE_MODE_SHIFT ? ser->start_point : 0;

            col_a.x1 = x_act;
            col_a.x2 = col_a.x1 + col_w - 1;
            x_act += col_w + ser_gap;

            if(col_a.x2 < clip_area.x1) continue;
            if(col_a.x1 > clip_area.x2) break;

            col_dsc.bg_color = ser->color;

            int32_t p_act = (start_point + i) % chart->point_cnt;
            y_tmp            = (int32_t)((int32_t)ser->y_points[p_act] - chart->ymin[ser->y_axis_sec]) * h;
            y_tmp            = y_tmp / (chart->ymax[ser->y_axis_sec] - chart->ymin[ser->y_axis_sec]);
            col_a.y1         = h - y_tmp + obj->coords.y1 + y_ofs;

            if(ser->y_points[p_act] != SINXOS_CHART_POINT_NONE) {
                sinxos_draw_rect(layer, &col_dsc, &col_a);
            }
            col_dsc.base.id1++;
        }
    }
    layer->_clip_area = clip_area_ori;
}

static void draw_cursors(sinxos_obj_t * obj, sinxos_layer_t * layer)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    if(sinxos_ll_is_empty(&chart->cursor_ll)) return;

    sinxos_area_t clip_area;
    if(!_sinxos_area_intersect(&clip_area, &layer->_clip_area, &obj->coords)) return;

    const sinxos_area_t clip_area_ori = layer->_clip_area;
    layer->_clip_area = clip_area;

    sinxos_chart_cursor_t * cursor;

    sinxos_draw_line_dsc_t line_dsc_ori;
    sinxos_draw_line_dsc_init(&line_dsc_ori);
    sinxos_obj_init_draw_line_dsc(obj, SINXOS_PART_CURSOR, &line_dsc_ori);

    sinxos_draw_rect_dsc_t point_dsc_ori;
    sinxos_draw_rect_dsc_init(&point_dsc_ori);
    sinxos_obj_init_draw_rect_dsc(obj, SINXOS_PART_CURSOR, &point_dsc_ori);

    sinxos_draw_line_dsc_t line_dsc;
    sinxos_draw_rect_dsc_t point_dsc_tmp;

    int32_t point_w = sinxos_obj_get_style_width(obj, SINXOS_PART_CURSOR) / 2;
    int32_t point_h = sinxos_obj_get_style_width(obj, SINXOS_PART_CURSOR) / 2;

    /*Go through all cursor lines*/
    SINXOS_LL_READ_BACK(&chart->cursor_ll, cursor) {
        memcpy(&line_dsc, &line_dsc_ori, sizeof(sinxos_draw_line_dsc_t));
        memcpy(&point_dsc_tmp, &point_dsc_ori, sizeof(sinxos_draw_rect_dsc_t));
        line_dsc.color = cursor->color;
        point_dsc_tmp.bg_color = cursor->color;

        int32_t cx;
        int32_t cy;
        if(cursor->pos_set) {
            cx = cursor->pos.x;
            cy = cursor->pos.y;
        }
        else {
            if(cursor->point_id == SINXOS_CHART_POINT_NONE) continue;
            sinxos_point_t p;
            sinxos_chart_get_point_pos_by_id(obj, cursor->ser, cursor->point_id, &p);
            cx = p.x;
            cy = p.y;
        }

        cx += obj->coords.x1;
        cy += obj->coords.y1;

        sinxos_area_t point_area;
        bool draw_point = point_w && point_h;
        point_area.x1 = cx - point_w;
        point_area.x2 = cx + point_w;
        point_area.y1 = cy - point_h;
        point_area.y2 = cy + point_h;

        if(cursor->dir & SINXOS_DIR_HOR) {
            line_dsc.p1.x = cursor->dir & SINXOS_DIR_LEFT ? obj->coords.x1 : cx;
            line_dsc.p1.y = cy;
            line_dsc.p2.x = cursor->dir & SINXOS_DIR_RIGHT ? obj->coords.x2 : cx;
            line_dsc.p2.y = line_dsc.p1.y;

            line_dsc.base.id2 = 0;
            point_dsc_tmp.base.id2 = 0;

            sinxos_draw_line(layer, &line_dsc);

            if(draw_point) {
                sinxos_draw_rect(layer, &point_dsc_tmp, &point_area);
            }
        }

        if(cursor->dir & SINXOS_DIR_VER) {
            line_dsc.p1.x = cx;
            line_dsc.p1.y = cursor->dir & SINXOS_DIR_TOP ? obj->coords.y1 : cy;
            line_dsc.p2.x = line_dsc.p1.x;
            line_dsc.p2.y = cursor->dir & SINXOS_DIR_BOTTOM ? obj->coords.y2 : cy;

            line_dsc.base.id2 = 1;
            point_dsc_tmp.base.id2 = 1;

            sinxos_draw_line(layer, &line_dsc);

            if(draw_point) {
                sinxos_draw_rect(layer, &point_dsc_tmp, &point_area);
            }
        }
        line_dsc_ori.base.id1++;
        point_dsc_ori.base.id1++;
    }

    layer->_clip_area = clip_area_ori;
}

/**
 * Get the nearest index to an X coordinate
 * @param chart pointer to a chart object
 * @param coord the coordination of the point relative to the series area.
 * @return the found index
 */
static uint32_t get_index_from_x(sinxos_obj_t * obj, int32_t x)
{
    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    int32_t w = sinxos_obj_get_content_width(obj);
    int32_t pad_left = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN);
    x -= pad_left;

    if(x < 0) return 0;
    if(x > w) return chart->point_cnt - 1;
    if(chart->type == SINXOS_CHART_TYPE_LINE) return (x * (chart->point_cnt - 1) + w / 2) / w;
    if(chart->type == SINXOS_CHART_TYPE_BAR) return (x * chart->point_cnt) / w;

    return 0;
}

static void invalidate_point(sinxos_obj_t * obj, uint32_t i)
{
    sinxos_chart_t * chart  = (sinxos_chart_t *)obj;
    if(i >= chart->point_cnt) return;

    int32_t w  = sinxos_obj_get_content_width(obj);
    int32_t scroll_left = sinxos_obj_get_scroll_left(obj);

    /*In shift mode the whole chart changes so the whole object*/
    if(chart->update_mode == SINXOS_CHART_UPDATE_MODE_SHIFT) {
        sinxos_obj_invalidate(obj);
        return;
    }

    if(chart->type == SINXOS_CHART_TYPE_LINE) {
        int32_t bwidth = sinxos_obj_get_style_border_width(obj, SINXOS_PART_MAIN);
        int32_t pleft = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN);
        int32_t x_ofs = obj->coords.x1 + pleft + bwidth - scroll_left;
        int32_t line_width = sinxos_obj_get_style_line_width(obj, SINXOS_PART_ITEMS);
        int32_t point_w = sinxos_obj_get_style_width(obj, SINXOS_PART_INDICATOR);

        sinxos_area_t coords;
        sinxos_area_copy(&coords, &obj->coords);
        coords.y1 -= line_width + point_w;
        coords.y2 += line_width + point_w;

        if(i < chart->point_cnt - 1) {
            coords.x1 = ((w * i) / (chart->point_cnt - 1)) + x_ofs - line_width - point_w;
            coords.x2 = ((w * (i + 1)) / (chart->point_cnt - 1)) + x_ofs + line_width + point_w;
            sinxos_obj_invalidate_area(obj, &coords);
        }

        if(i > 0) {
            coords.x1 = ((w * (i - 1)) / (chart->point_cnt - 1)) + x_ofs - line_width - point_w;
            coords.x2 = ((w * i) / (chart->point_cnt - 1)) + x_ofs + line_width + point_w;
            sinxos_obj_invalidate_area(obj, &coords);
        }
    }
    else if(chart->type == SINXOS_CHART_TYPE_BAR) {
        sinxos_area_t col_a;
        /*Gap between the column on ~adjacent X*/
        int32_t block_gap = sinxos_obj_get_style_pad_column(obj, SINXOS_PART_MAIN);

        int32_t block_w = (w + block_gap) / chart->point_cnt;

        int32_t bwidth = sinxos_obj_get_style_border_width(obj, SINXOS_PART_MAIN);
        int32_t x_act;
        x_act = (int32_t)((int32_t)(block_w) * i) ;
        x_act += obj->coords.x1 + bwidth + sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN);

        sinxos_obj_get_coords(obj, &col_a);
        col_a.x1 = x_act - scroll_left;
        col_a.x2 = col_a.x1 + block_w;
        col_a.x1 -= block_gap;

        sinxos_obj_invalidate_area(obj, &col_a);
    }
    else {
        sinxos_obj_invalidate(obj);
    }
}

static void new_points_alloc(sinxos_obj_t * obj, sinxos_chart_series_t * ser, uint32_t cnt, int32_t ** a)
{
    if((*a) == NULL) return;

    sinxos_chart_t * chart = (sinxos_chart_t *) obj;
    uint32_t point_cnt_old = chart->point_cnt;
    uint32_t i;

    if(ser->start_point != 0) {
        int32_t * new_points = malloc(sizeof(int32_t) * cnt);
        assert(new_points);
        if(new_points == NULL) return;

        if(cnt >= point_cnt_old) {
            for(i = 0; i < point_cnt_old; i++) {
                new_points[i] =
                    (*a)[(i + ser->start_point) % point_cnt_old]; /*Copy old contents to new array*/
            }
            for(i = point_cnt_old; i < cnt; i++) {
                new_points[i] = SINXOS_CHART_POINT_NONE; /*Fill up the rest with default value*/
            }
        }
        else {
            for(i = 0; i < cnt; i++) {
                new_points[i] =
                    (*a)[(i + ser->start_point) % point_cnt_old]; /*Copy old contents to new array*/
            }
        }

        /*Switch over pointer from old to new*/
        free((*a));
        (*a) = new_points;
    }
    else {
        (*a) = realloc((*a), sizeof(int32_t) * cnt);
        assert((*a));
        if((*a) == NULL) return;
        /*Initialize the new points*/
        if(cnt > point_cnt_old) {
            for(i = point_cnt_old - 1; i < cnt; i++) {
                (*a)[i] = SINXOS_CHART_POINT_NONE;
            }
        }
    }
}

#endif
