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

#include "sinxos/gui/controls/ltd-chart.h"
#include "sinxos/math/math.h"
#include "sinxos/ltd-ll.h"

#ifdef CONFIG_USE_CHART

#define MY_CLASS &ltd_chart_class

#define LTD_CHART_HDIV_DEF 3
#define LTD_CHART_VDIV_DEF 5
#define LTD_CHART_POINT_CNT_DEF 10
#define LTD_CHART_LABEL_MAX_TEXT_LENGTH 16


static void ltd_chart_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_chart_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_chart_event(const ltd_obj_class_t * class_p, ltd_event_t * e);

static void draw_div_lines(ltd_obj_t * obj, ltd_layer_t * layer);
static void draw_series_line(ltd_obj_t * obj, ltd_layer_t * layer);
static void draw_series_bar(ltd_obj_t * obj, ltd_layer_t * layer);
static void draw_series_scatter(ltd_obj_t * obj, ltd_layer_t * layer);
static void draw_cursors(ltd_obj_t * obj, ltd_layer_t * layer);
static uint32_t get_index_from_x(ltd_obj_t * obj, int32_t x);
static void invalidate_point(ltd_obj_t * obj, uint32_t i);
static void new_points_alloc(ltd_obj_t * obj, ltd_chart_series_t * ser, uint32_t cnt, int32_t ** a);

/**********************
 *  STATIC VARIABLES
 **********************/

const ltd_obj_class_t ltd_chart_class = {
    .constructor_cb = ltd_chart_constructor,
    .destructor_cb = ltd_chart_destructor,
    .event_cb = ltd_chart_event,
    .width_def = LTD_PCT(100),
    .height_def = CONFIG_DPI * 2,
    .instance_size = sizeof(ltd_chart_t),
    .base_class = &ltd_obj_class,
    .name = "chart",
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

ltd_obj_t * ltd_chart_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

void ltd_chart_set_type(ltd_obj_t * obj, ltd_chart_type_t type)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    if(chart->type == type) return;

    if(chart->type == LTD_CHART_TYPE_SCATTER) {
        ltd_chart_series_t * ser;
        LTD_LL_READ_BACK(&chart->series_ll, ser) {
            free(ser->x_points);
            ser->x_points = NULL;
        }
    }

    if(type == LTD_CHART_TYPE_SCATTER) {
        ltd_chart_series_t * ser;
        LTD_LL_READ_BACK(&chart->series_ll, ser) {
            ser->x_points = malloc(sizeof(ltd_point_t) * chart->point_cnt);
            assert(ser->x_points);
            if(ser->x_points == NULL) return;
        }
    }

    chart->type = type;

    ltd_chart_refresh(obj);
}

void ltd_chart_set_point_count(ltd_obj_t * obj, uint32_t cnt)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    if(chart->point_cnt == cnt) return;

    ltd_chart_series_t * ser;

    if(cnt < 1) cnt = 1;

    LTD_LL_READ_BACK(&chart->series_ll, ser) {
        if(chart->type == LTD_CHART_TYPE_SCATTER) {
            if(!ser->x_ext_buf_assigned) new_points_alloc(obj, ser, cnt, &ser->x_points);
        }
        if(!ser->y_ext_buf_assigned) new_points_alloc(obj, ser, cnt, &ser->y_points);
        ser->start_point = 0;
    }

    chart->point_cnt = cnt;

    ltd_chart_refresh(obj);
}

void ltd_chart_set_range(ltd_obj_t * obj, ltd_chart_axis_t axis, int32_t min, int32_t max)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    max = max == min ? max + 1 : max;

    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    switch(axis) {
        case LTD_CHART_AXIS_PRIMARY_Y:
            chart->ymin[0] = min;
            chart->ymax[0] = max;
            break;
        case LTD_CHART_AXIS_SECONDARY_Y:
            chart->ymin[1] = min;
            chart->ymax[1] = max;
            break;
        case LTD_CHART_AXIS_PRIMARY_X:
            chart->xmin[0] = min;
            chart->xmax[0] = max;
            break;
        case LTD_CHART_AXIS_SECONDARY_X:
            chart->xmin[1] = min;
            chart->xmax[1] = max;
            break;
        default:
            LTD_LOG_WARN("Invalid axis: %d", axis);
            return;
    }

    ltd_chart_refresh(obj);
}

void ltd_chart_set_update_mode(ltd_obj_t * obj, ltd_chart_update_mode_t update_mode)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    if(chart->update_mode == update_mode) return;

    chart->update_mode = update_mode;
    ltd_obj_invalidate(obj);
}

void ltd_chart_set_div_line_count(ltd_obj_t * obj, uint8_t hdiv, uint8_t vdiv)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    if(chart->hdiv_cnt == hdiv && chart->vdiv_cnt == vdiv) return;

    chart->hdiv_cnt = hdiv;
    chart->vdiv_cnt = vdiv;

    ltd_obj_invalidate(obj);
}

ltd_chart_type_t ltd_chart_get_type(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    return chart->type;
}

uint32_t ltd_chart_get_point_count(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    return chart->point_cnt;
}

uint32_t ltd_chart_get_x_start_point(const ltd_obj_t * obj, ltd_chart_series_t * ser)
{
    assert(ser);

    return ser->start_point;
}

void ltd_chart_get_point_pos_by_id(ltd_obj_t * obj, ltd_chart_series_t * ser, uint32_t id, ltd_point_t * p_out)
{
    assert(obj);
    assert(ser);
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    if(id >= chart->point_cnt) {
        LTD_LOG_WARN("Invalid index: %"PRIu32, id);
        p_out->x = 0;
        p_out->y = 0;
        return;
    }

    int32_t w = ltd_obj_get_content_width(obj);
    int32_t h = ltd_obj_get_content_height(obj);

    if(chart->type == LTD_CHART_TYPE_LINE) {
        p_out->x = (w * id) / (chart->point_cnt - 1);
    }
    else if(chart->type == LTD_CHART_TYPE_SCATTER) {
        p_out->x = ltd_map(ser->x_points[id], chart->xmin[ser->x_axis_sec], chart->xmax[ser->x_axis_sec], 0, w);
    }
    else if(chart->type == LTD_CHART_TYPE_BAR) {
        uint32_t ser_cnt = ltd_ll_get_len(&chart->series_ll);
        int32_t ser_gap = ltd_obj_get_style_pad_column(obj, LTD_PART_ITEMS);

        /*Gap between the columns on adjacent X ticks*/
        int32_t block_gap = ltd_obj_get_style_pad_column(obj, LTD_PART_MAIN);

        int32_t block_w = (w - ((chart->point_cnt - 1) * block_gap)) / chart->point_cnt;

        p_out->x = (int32_t)((int32_t)(w - block_w) * id) / (chart->point_cnt - 1);
        ltd_chart_series_t * ser_i = NULL;
        uint32_t ser_idx = 0;
        LTD_LL_READ_BACK(&chart->series_ll, ser_i) {
            if(ser_i == ser) break;
            ser_idx++;
        }

        p_out->x = (int32_t)((int32_t)(w + block_gap) * id) / chart->point_cnt;
        p_out->x += block_w * ser_idx / ser_cnt;

        int32_t col_w = (block_w - (ser_gap * (ser_cnt - 1))) / ser_cnt;
        p_out->x += col_w / 2;
    }

    int32_t border_width = ltd_obj_get_style_border_width(obj, LTD_PART_MAIN);
    p_out->x += ltd_obj_get_style_pad_left(obj, LTD_PART_MAIN) + border_width;
    p_out->x -= ltd_obj_get_scroll_left(obj);

    uint32_t start_point = chart->update_mode == LTD_CHART_UPDATE_MODE_SHIFT ? ser->start_point : 0;
    id = ((int32_t)start_point + id) % chart->point_cnt;
    int32_t temp_y = 0;
    temp_y = (int32_t)((int32_t)ser->y_points[id] - chart->ymin[ser->y_axis_sec]) * h;
    temp_y = temp_y / (chart->ymax[ser->y_axis_sec] - chart->ymin[ser->y_axis_sec]);
    p_out->y = h - temp_y;
    p_out->y += ltd_obj_get_style_pad_top(obj, LTD_PART_MAIN) + border_width;
    p_out->y -= ltd_obj_get_scroll_top(obj);
}

void ltd_chart_refresh(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_obj_invalidate(obj);
}

/*======================
 * Series
 *=====================*/

ltd_chart_series_t * ltd_chart_add_series(ltd_obj_t * obj, ltd_color_t color, ltd_chart_axis_t axis)
{
    LTD_LOG_INFO("begin");

    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_chart_t * chart    = (ltd_chart_t *)obj;

    /* Allocate space for a new series and add it to the chart series linked list */
    ltd_chart_series_t * ser = ltd_ll_ins_tail(&chart->series_ll);
    assert(ser);
    if(ser == NULL) return NULL;

    /* Allocate memory for point_cnt points, handle failure below */
    ser->y_points = malloc(sizeof(int32_t) * chart->point_cnt);
    assert(ser->y_points);

    if(chart->type == LTD_CHART_TYPE_SCATTER) {
        ser->x_points = malloc(sizeof(int32_t) * chart->point_cnt);
        assert(ser->x_points);
        if(NULL == ser->x_points) {
            free(ser->y_points);
            ltd_ll_remove(&chart->series_ll, ser);
            free(ser);
            return NULL;
        }
    }
    else {
        ser->x_points = NULL;
    }

    if(ser->y_points == NULL) {
        ltd_ll_remove(&chart->series_ll, ser);
        free(ser);
        return NULL;
    }

    /* Set series properties on successful allocation */
    ser->color = color;
    ser->start_point = 0;
    ser->y_ext_buf_assigned = false;
    ser->hidden = 0;
    ser->x_axis_sec = axis & LTD_CHART_AXIS_SECONDARY_X ? 1 : 0;
    ser->y_axis_sec = axis & LTD_CHART_AXIS_SECONDARY_Y ? 1 : 0;

    uint32_t i;
    const int32_t def = LTD_CHART_POINT_NONE;
    int32_t * p_tmp = ser->y_points;
    for(i = 0; i < chart->point_cnt; i++) {
        *p_tmp = def;
        p_tmp++;
    }

    return ser;
}

void ltd_chart_remove_series(ltd_obj_t * obj, ltd_chart_series_t * series)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(series);

    ltd_chart_t * chart    = (ltd_chart_t *)obj;
    if(!series->y_ext_buf_assigned && series->y_points) free(series->y_points);
    if(!series->x_ext_buf_assigned && series->x_points) free(series->x_points);

    ltd_ll_remove(&chart->series_ll, series);
    free(series);

    return;
}

void ltd_chart_hide_series(ltd_obj_t * chart, ltd_chart_series_t * series, bool hide)
{
    LTD_ASSERT_OBJ(chart, MY_CLASS);
    assert(series);

    series->hidden = hide ? 1 : 0;
    ltd_chart_refresh(chart);
}

void ltd_chart_set_series_color(ltd_obj_t * chart, ltd_chart_series_t * series, ltd_color_t color)
{
    LTD_ASSERT_OBJ(chart, MY_CLASS);
    assert(series);

    series->color = color;
    ltd_chart_refresh(chart);
}

void ltd_chart_set_x_start_point(ltd_obj_t * obj, ltd_chart_series_t * ser, uint32_t id)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);

    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    if(id >= chart->point_cnt) return;
    ser->start_point = id;
}

ltd_chart_series_t * ltd_chart_get_series_next(const ltd_obj_t * obj, const ltd_chart_series_t * ser)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    if(ser == NULL) return ltd_ll_get_head(&chart->series_ll);
    else return ltd_ll_get_next(&chart->series_ll, ser);
}

/*=====================
 * Cursor
 *====================*/

ltd_chart_cursor_t  * ltd_chart_add_cursor(ltd_obj_t * obj, ltd_color_t color, ltd_dir_t dir)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    ltd_chart_cursor_t * cursor = ltd_ll_ins_head(&chart->cursor_ll);
    assert(cursor);
    if(cursor == NULL) return NULL;

    ltd_point_set(&cursor->pos, LTD_CHART_POINT_NONE, LTD_CHART_POINT_NONE);
    cursor->point_id = LTD_CHART_POINT_NONE;
    cursor->pos_set = 0;
    cursor->color = color;
    cursor->dir = dir;

    return cursor;
}

void ltd_chart_set_cursor_pos(ltd_obj_t * chart, ltd_chart_cursor_t * cursor, ltd_point_t * pos)
{
    assert(cursor);

    cursor->pos = *pos;
    cursor->pos_set = 1;
    ltd_chart_refresh(chart);
}

void ltd_chart_set_cursor_point(ltd_obj_t * chart, ltd_chart_cursor_t * cursor, ltd_chart_series_t * ser, uint32_t point_id)
{
    assert(cursor);

    cursor->point_id = point_id;
    cursor->pos_set = 0;
    if(ser == NULL) ser = ltd_chart_get_series_next(chart, NULL);
    cursor->ser = ser;
    ltd_chart_refresh(chart);
}

ltd_point_t ltd_chart_get_cursor_point(ltd_obj_t * chart, ltd_chart_cursor_t * cursor)
{
    assert(cursor);

    return cursor->pos;
}

/*=====================
 * Set/Get value(s)
 *====================*/

void ltd_chart_set_all_value(ltd_obj_t * obj, ltd_chart_series_t * ser, int32_t value)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);

    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    uint32_t i;
    for(i = 0; i < chart->point_cnt; i++) {
        ser->y_points[i] = value;
    }
    ser->start_point = 0;
    ltd_chart_refresh(obj);
}

void ltd_chart_set_next_value(ltd_obj_t * obj, ltd_chart_series_t * ser, int32_t value)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);

    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    ser->y_points[ser->start_point] = value;
    invalidate_point(obj, ser->start_point);
    ser->start_point = (ser->start_point + 1) % chart->point_cnt;
    invalidate_point(obj, ser->start_point);
}

void ltd_chart_set_next_value2(ltd_obj_t * obj, ltd_chart_series_t * ser, int32_t x_value, int32_t y_value)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);

    ltd_chart_t * chart  = (ltd_chart_t *)obj;

    if(chart->type != LTD_CHART_TYPE_SCATTER) {
        LTD_LOG_WARN("Type must be LTD_CHART_TYPE_SCATTER");
        return;
    }

    ser->x_points[ser->start_point] = x_value;
    ser->y_points[ser->start_point] = y_value;
    ser->start_point = (ser->start_point + 1) % chart->point_cnt;
    invalidate_point(obj, ser->start_point);
}

void ltd_chart_set_value_by_id(ltd_obj_t * obj, ltd_chart_series_t * ser, uint32_t id, int32_t value)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);
    ltd_chart_t * chart  = (ltd_chart_t *)obj;

    if(id >= chart->point_cnt) return;
    ser->y_points[id] = value;
    invalidate_point(obj, id);
}

void ltd_chart_set_value_by_id2(ltd_obj_t * obj, ltd_chart_series_t * ser, uint32_t id, int32_t x_value,
                               int32_t y_value)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);
    ltd_chart_t * chart  = (ltd_chart_t *)obj;

    if(chart->type != LTD_CHART_TYPE_SCATTER) {
        LTD_LOG_WARN("Type must be LTD_CHART_TYPE_SCATTER");
        return;
    }

    if(id >= chart->point_cnt) return;
    ser->x_points[id] = x_value;
    ser->y_points[id] = y_value;
    invalidate_point(obj, id);
}

void ltd_chart_set_ext_y_array(ltd_obj_t * obj, ltd_chart_series_t * ser, int32_t array[])
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);

    if(!ser->y_ext_buf_assigned && ser->y_points) free(ser->y_points);
    ser->y_ext_buf_assigned = true;
    ser->y_points = array;
    ltd_obj_invalidate(obj);
}

void ltd_chart_set_ext_x_array(ltd_obj_t * obj, ltd_chart_series_t * ser, int32_t array[])
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);

    if(!ser->x_ext_buf_assigned && ser->x_points) free(ser->x_points);
    ser->x_ext_buf_assigned = true;
    ser->x_points = array;
    ltd_obj_invalidate(obj);
}

int32_t * ltd_chart_get_y_array(const ltd_obj_t * obj, ltd_chart_series_t * ser)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);
    return ser->y_points;
}

int32_t * ltd_chart_get_x_array(const ltd_obj_t * obj, ltd_chart_series_t * ser)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(ser);
    return ser->x_points;
}

uint32_t ltd_chart_get_pressed_point(const ltd_obj_t * obj)
{
    ltd_chart_t * chart = (ltd_chart_t *)obj;
    return chart->pressed_point_id;
}

int32_t ltd_chart_get_first_point_center_offset(ltd_obj_t * obj)
{
    ltd_chart_t * chart = (ltd_chart_t *)obj;

    int32_t x_ofs = ltd_obj_get_style_pad_left(obj, LTD_PART_MAIN);
    if(chart->type == LTD_CHART_TYPE_BAR) {
        ltd_obj_update_layout(obj);
        /*Gap between the columns on ~adjacent X*/
        int32_t block_gap = ltd_obj_get_style_pad_column(obj, LTD_PART_MAIN);
        int32_t w = ltd_obj_get_content_width(obj);
        int32_t block_w = (w + block_gap) / (chart->point_cnt);

        x_ofs += (block_w - block_gap) / 2;
    }

    return x_ofs;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_chart_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_chart_t * chart = (ltd_chart_t *)obj;

    ltd_ll_init(&chart->series_ll, sizeof(ltd_chart_series_t));
    ltd_ll_init(&chart->cursor_ll, sizeof(ltd_chart_cursor_t));

    chart->ymin[0] = 0;
    chart->xmin[0] = 0;
    chart->ymin[1] = 0;
    chart->xmin[1] = 0;
    chart->ymax[0] = 100;
    chart->xmax[0] = 100;
    chart->ymax[1] = 100;
    chart->xmax[1] = 100;

    chart->hdiv_cnt    = LTD_CHART_HDIV_DEF;
    chart->vdiv_cnt    = LTD_CHART_VDIV_DEF;
    chart->point_cnt   = LTD_CHART_POINT_CNT_DEF;
    chart->pressed_point_id  = LTD_CHART_POINT_NONE;
    chart->type        = LTD_CHART_TYPE_LINE;
    chart->update_mode = LTD_CHART_UPDATE_MODE_SHIFT;

    LTD_TRACE_OBJ_CREATE("finished");
}

static void ltd_chart_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_chart_t * chart = (ltd_chart_t *)obj;
    ltd_chart_series_t * ser;
    while(chart->series_ll.head) {
        ser = ltd_ll_get_head(&chart->series_ll);
        if(!ser) continue;

        if(!ser->y_ext_buf_assigned) free(ser->y_points);
        if(!ser->x_ext_buf_assigned) free(ser->x_points);

        ltd_ll_remove(&chart->series_ll, ser);
        free(ser);
    }
    ltd_ll_clear(&chart->series_ll);

    ltd_chart_cursor_t * cur;
    while(chart->cursor_ll.head) {
        cur = ltd_ll_get_head(&chart->cursor_ll);
        ltd_ll_remove(&chart->cursor_ll, cur);
        free(cur);
    }
    ltd_ll_clear(&chart->cursor_ll);

    LTD_TRACE_OBJ_CREATE("finished");
}

static void ltd_chart_event(const ltd_obj_class_t * class_p, ltd_event_t * e)
{
    /*Call the ancestor's event handler*/
    bool res;

    res = ltd_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * obj = ltd_event_get_current_target(e);

    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    if(code == GUI_EVENT_PRESSED) {
        ltd_indev_t * indev = ltd_indev_active();
        ltd_point_t p;
        ltd_indev_get_point(indev, &p);

        p.x -= obj->coords.x1;
        uint32_t id = get_index_from_x(obj, p.x + ltd_obj_get_scroll_left(obj));
        if(id != (uint32_t)chart->pressed_point_id) {
            invalidate_point(obj, id);
            invalidate_point(obj, chart->pressed_point_id);
            chart->pressed_point_id = id;
            ltd_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
        }
    }
    else if(code == GUI_EVENT_RELEASED) {
        invalidate_point(obj, chart->pressed_point_id);
        chart->pressed_point_id = LTD_CHART_POINT_NONE;
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        ltd_layer_t * layer = ltd_event_get_layer(e);
        draw_div_lines(obj, layer);

        if(ltd_ll_is_empty(&chart->series_ll) == false) {
            if(chart->type == LTD_CHART_TYPE_LINE) draw_series_line(obj, layer);
            else if(chart->type == LTD_CHART_TYPE_BAR) draw_series_bar(obj, layer);
            else if(chart->type == LTD_CHART_TYPE_SCATTER) draw_series_scatter(obj, layer);
        }

        draw_cursors(obj, layer);
    }
}

static void draw_div_lines(ltd_obj_t * obj, ltd_layer_t * layer)
{
    ltd_chart_t * chart  = (ltd_chart_t *)obj;

    ltd_area_t series_clip_area;
    bool mask_ret = _ltd_area_intersect(&series_clip_area, &obj->coords, &layer->_clip_area);
    if(mask_ret == false) return;

    const ltd_area_t clip_area_ori = layer->_clip_area;
    layer->_clip_area = series_clip_area;

    int16_t i;
    int16_t i_start;
    int16_t i_end;
    int32_t border_width = ltd_obj_get_style_border_width(obj, LTD_PART_MAIN);
    int32_t pad_left = ltd_obj_get_style_pad_left(obj, LTD_PART_MAIN) + border_width;
    int32_t pad_top = ltd_obj_get_style_pad_top(obj, LTD_PART_MAIN) + border_width;
    int32_t w = ltd_obj_get_content_width(obj);
    int32_t h = ltd_obj_get_content_height(obj);

    ltd_draw_line_dsc_t line_dsc;
    ltd_draw_line_dsc_init(&line_dsc);
    ltd_obj_init_draw_line_dsc(obj, LTD_PART_MAIN, &line_dsc);

    ltd_opa_t border_opa = ltd_obj_get_style_border_opa(obj, LTD_PART_MAIN);
    int32_t border_w = ltd_obj_get_style_border_width(obj, LTD_PART_MAIN);
    ltd_border_side_t border_side = ltd_obj_get_style_border_side(obj, LTD_PART_MAIN);

    int32_t scroll_left = ltd_obj_get_scroll_left(obj);
    int32_t scroll_top = ltd_obj_get_scroll_top(obj);
    if(chart->hdiv_cnt != 0) {
        int32_t y_ofs = obj->coords.y1 + pad_top - scroll_top;
        line_dsc.p1.x = obj->coords.x1;
        line_dsc.p2.x = obj->coords.x2;

        i_start = 0;
        i_end = chart->hdiv_cnt;
        if(border_opa > LTD_OPA_MIN && border_w > 0) {
            if((border_side & LTD_BORDER_SIDE_TOP) && (ltd_obj_get_style_pad_top(obj, LTD_PART_MAIN) == 0)) i_start++;
            if((border_side & LTD_BORDER_SIDE_BOTTOM) && (ltd_obj_get_style_pad_bottom(obj, LTD_PART_MAIN) == 0)) i_end--;
        }

        for(i = i_start; i < i_end; i++) {
            line_dsc.p1.y = (int32_t)((int32_t)h * i) / (chart->hdiv_cnt - 1);
            line_dsc.p1.y += y_ofs;
            line_dsc.p2.y = line_dsc.p1.y;
            line_dsc.base.id1 = i;

            ltd_draw_line(layer, &line_dsc);
        }
    }

    if(chart->vdiv_cnt != 0) {
        int32_t x_ofs = obj->coords.x1 + pad_left - scroll_left;
        line_dsc.p1.y = obj->coords.y1;
        line_dsc.p2.y = obj->coords.y2;
        i_start = 0;
        i_end = chart->vdiv_cnt;
        if(border_opa > LTD_OPA_MIN && border_w > 0) {
            if((border_side & LTD_BORDER_SIDE_LEFT) && (ltd_obj_get_style_pad_left(obj, LTD_PART_MAIN) == 0)) i_start++;
            if((border_side & LTD_BORDER_SIDE_RIGHT) && (ltd_obj_get_style_pad_right(obj, LTD_PART_MAIN) == 0)) i_end--;
        }

        for(i = i_start; i < i_end; i++) {
            line_dsc.p1.x = (int32_t)((int32_t)w * i) / (chart->vdiv_cnt - 1);
            line_dsc.p1.x += x_ofs;
            line_dsc.p2.x = line_dsc.p1.x;
            line_dsc.base.id1 = i;

            ltd_draw_line(layer, &line_dsc);
        }
    }

    layer->_clip_area = clip_area_ori;
}

static void draw_series_line(ltd_obj_t * obj, ltd_layer_t * layer)
{
    ltd_area_t clip_area;
    if(_ltd_area_intersect(&clip_area, &obj->coords, &layer->_clip_area) == false) return;

    const ltd_area_t clip_area_ori = layer->_clip_area;
    layer->_clip_area = clip_area;

    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    if(chart->point_cnt < 2) return;

    uint32_t i;
    int32_t border_width = ltd_obj_get_style_border_width(obj, LTD_PART_MAIN);
    int32_t pad_left = ltd_obj_get_style_pad_left(obj, LTD_PART_MAIN) + border_width;
    int32_t pad_top = ltd_obj_get_style_pad_top(obj, LTD_PART_MAIN) + border_width;
    int32_t w     = ltd_obj_get_content_width(obj);
    int32_t h     = ltd_obj_get_content_height(obj);
    int32_t x_ofs = obj->coords.x1 + pad_left - ltd_obj_get_scroll_left(obj);
    int32_t y_ofs = obj->coords.y1 + pad_top - ltd_obj_get_scroll_top(obj);
    ltd_chart_series_t * ser;

    ltd_area_t series_clip_area;
    bool mask_ret = _ltd_area_intersect(&series_clip_area, &obj->coords, &layer->_clip_area);
    if(mask_ret == false) return;

    ltd_draw_line_dsc_t line_dsc;
    ltd_draw_line_dsc_init(&line_dsc);
    ltd_obj_init_draw_line_dsc(obj, LTD_PART_ITEMS, &line_dsc);

    ltd_draw_rect_dsc_t point_dsc_default;
    ltd_draw_rect_dsc_init(&point_dsc_default);
    ltd_obj_init_draw_rect_dsc(obj, LTD_PART_INDICATOR, &point_dsc_default);

    int32_t point_w = ltd_obj_get_style_width(obj, LTD_PART_INDICATOR) / 2;
    int32_t point_h = ltd_obj_get_style_height(obj, LTD_PART_INDICATOR) / 2;

    /*Do not bother with line ending is the point will over it*/
    if(MIN2(point_w, point_h) > line_dsc.width / 2) line_dsc.raw_end = 1;
    if(line_dsc.width == 1) line_dsc.raw_end = 1;

    /*If there are at least as many points as pixels then draw only vertical lines*/
    bool crowded_mode = (int32_t)chart->point_cnt >= w;

    /*Go through all data lines*/
    LTD_LL_READ_BACK(&chart->series_ll, ser) {
        if(ser->hidden) continue;
        line_dsc.color = ser->color;
        point_dsc_default.bg_color = ser->color;
        line_dsc.base.id2 = 0;
        point_dsc_default.base.id2 = 0;

        int32_t start_point = chart->update_mode == LTD_CHART_UPDATE_MODE_SHIFT ? ser->start_point : 0;

        line_dsc.p1.x = x_ofs;
        line_dsc.p2.x = x_ofs;

        int32_t p_act = start_point;
        int32_t p_prev = start_point;
        int32_t y_tmp = (int32_t)((int32_t)ser->y_points[p_prev] - chart->ymin[ser->y_axis_sec]) * h;
        y_tmp  = y_tmp / (chart->ymax[ser->y_axis_sec] - chart->ymin[ser->y_axis_sec]);
        line_dsc.p2.y   = h - y_tmp + y_ofs;

        ltd_value_precise_t y_min = line_dsc.p2.y;
        ltd_value_precise_t y_max = line_dsc.p2.y;

        for(i = 0; i < chart->point_cnt; i++) {
            line_dsc.p1.x = line_dsc.p2.x;
            line_dsc.p1.y = line_dsc.p2.y;

            if(line_dsc.p1.x > clip_area_ori.x2 + point_w + 1) break;
            line_dsc.p2.x = (ltd_value_precise_t)((w * i) / (chart->point_cnt - 1)) + x_ofs;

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
                    if(ser->y_points[p_prev] != LTD_CHART_POINT_NONE && ser->y_points[p_act] != LTD_CHART_POINT_NONE) {
                        /*Draw only one vertical line between the min and max y-values on the same x-value*/
                        y_max = MAX2(y_max, line_dsc.p2.y);
                        y_min = MIN2(y_min, line_dsc.p2.y);
                        if(line_dsc.p1.x != line_dsc.p2.x) {
                            ltd_value_precise_t y_cur = line_dsc.p2.y;
                            line_dsc.p2.x--;         /*It's already on the next x value*/
                            line_dsc.p1.x = line_dsc.p2.x;
                            line_dsc.p1.y = y_min;
                            line_dsc.p2.y = y_max;
                            if(line_dsc.p1.y == line_dsc.p2.y) line_dsc.p2.y++;    /*If they are the same no line will be drawn*/
                            ltd_draw_line(layer, &line_dsc);
                            line_dsc.p2.x++;         /*Compensate the previous x--*/
                            y_min = y_cur;  /*Start the line of the next x from the current last y*/
                            y_max = y_cur;
                        }
                    }
                }
                else {
                    ltd_area_t point_area;
                    point_area.x1 = (int32_t)line_dsc.p1.x - point_w;
                    point_area.x2 = (int32_t)line_dsc.p1.x + point_w;
                    point_area.y1 = (int32_t)line_dsc.p1.y - point_h;
                    point_area.y2 = (int32_t)line_dsc.p1.y + point_h;

                    if(ser->y_points[p_prev] != LTD_CHART_POINT_NONE && ser->y_points[p_act] != LTD_CHART_POINT_NONE) {
                        line_dsc.base.id2 = i;
                        ltd_draw_line(layer, &line_dsc);
                    }

                    if(point_w && point_h && ser->y_points[p_prev] != LTD_CHART_POINT_NONE) {
                        point_dsc_default.base.id2 = i - 1;
                        ltd_draw_rect(layer, &point_dsc_default, &point_area);
                    }
                }

            }
            p_prev = p_act;
        }

        /*Draw the last point*/
        if(!crowded_mode && i == chart->point_cnt) {

            if(ser->y_points[p_act] != LTD_CHART_POINT_NONE) {
                ltd_area_t point_area;
                point_area.x1 = (int32_t)line_dsc.p2.x - point_w;
                point_area.x2 = (int32_t)line_dsc.p2.x + point_w;
                point_area.y1 = (int32_t)line_dsc.p2.y - point_h;
                point_area.y2 = (int32_t)line_dsc.p2.y + point_h;
                point_dsc_default.base.id2 = i - 1;
                ltd_draw_rect(layer, &point_dsc_default, &point_area);
            }

            point_dsc_default.base.id1++;
            line_dsc.base.id1++;
        }
    }

    layer->_clip_area = clip_area_ori;
}

static void draw_series_scatter(ltd_obj_t * obj, ltd_layer_t * layer)
{

    ltd_area_t clip_area;
    if(_ltd_area_intersect(&clip_area, &obj->coords, &layer->_clip_area) == false) return;

    const ltd_area_t clip_area_ori = layer->_clip_area;
    layer->_clip_area = clip_area;

    ltd_chart_t * chart  = (ltd_chart_t *)obj;

    uint32_t i;
    int32_t border_width = ltd_obj_get_style_border_width(obj, LTD_PART_MAIN);
    int32_t pad_left = ltd_obj_get_style_pad_left(obj, LTD_PART_MAIN);
    int32_t pad_top = ltd_obj_get_style_pad_top(obj, LTD_PART_MAIN);
    int32_t w     = ltd_obj_get_content_width(obj);
    int32_t h     = ltd_obj_get_content_height(obj);
    int32_t x_ofs = obj->coords.x1 + pad_left + border_width - ltd_obj_get_scroll_left(obj);
    int32_t y_ofs = obj->coords.y1 + pad_top + border_width - ltd_obj_get_scroll_top(obj);
    ltd_chart_series_t * ser;

    ltd_draw_line_dsc_t line_dsc;
    ltd_draw_line_dsc_init(&line_dsc);
    ltd_obj_init_draw_line_dsc(obj, LTD_PART_ITEMS, &line_dsc);

    ltd_draw_rect_dsc_t point_dsc_default;
    ltd_draw_rect_dsc_init(&point_dsc_default);
    ltd_obj_init_draw_rect_dsc(obj, LTD_PART_INDICATOR, &point_dsc_default);

    int32_t point_w = ltd_obj_get_style_width(obj, LTD_PART_INDICATOR) / 2;
    int32_t point_h = ltd_obj_get_style_height(obj, LTD_PART_INDICATOR) / 2;

    /*Do not bother with line ending is the point will over it*/
    if(MIN2(point_w, point_h) > line_dsc.width / 2) line_dsc.raw_end = 1;
    if(line_dsc.width == 1) line_dsc.raw_end = 1;

    /*Go through all data lines*/
    LTD_LL_READ_BACK(&chart->series_ll, ser) {
        if(ser->hidden) continue;
        line_dsc.color = ser->color;
        point_dsc_default.bg_color = ser->color;

        int32_t start_point = chart->update_mode == LTD_CHART_UPDATE_MODE_SHIFT ? ser->start_point : 0;

        line_dsc.p1.x = x_ofs;
        line_dsc.p2.x = x_ofs;

        int32_t p_act = start_point;
        int32_t p_prev = start_point;
        if(ser->y_points[p_act] != LTD_CHART_POINT_CNT_DEF) {
            line_dsc.p2.x = ltd_map(ser->x_points[p_act], chart->xmin[ser->x_axis_sec], chart->xmax[ser->x_axis_sec], 0, w);
            line_dsc.p2.x += x_ofs;

            line_dsc.p2.y = ltd_map(ser->y_points[p_act], chart->ymin[ser->y_axis_sec], chart->ymax[ser->y_axis_sec], 0, h);
            line_dsc.p2.y = h - line_dsc.p2.y;
            line_dsc.p2.y += y_ofs;
        }
        else {
            line_dsc.p2.x = (ltd_value_precise_t)LTD_COORD_MIN;
            line_dsc.p2.y = (ltd_value_precise_t)LTD_COORD_MIN;
        }

        for(i = 0; i < chart->point_cnt; i++) {
            line_dsc.p1.x = line_dsc.p2.x;
            line_dsc.p1.y = line_dsc.p2.y;

            p_act = (start_point + i) % chart->point_cnt;
            if(ser->y_points[p_act] != LTD_CHART_POINT_NONE) {
                line_dsc.p2.y = ltd_map(ser->y_points[p_act], chart->ymin[ser->y_axis_sec], chart->ymax[ser->y_axis_sec], 0, h);
                line_dsc.p2.y = h - line_dsc.p2.y;
                line_dsc.p2.y += y_ofs;

                line_dsc.p2.x = ltd_map(ser->x_points[p_act], chart->xmin[ser->x_axis_sec], chart->xmax[ser->x_axis_sec], 0, w);
                line_dsc.p2.x += x_ofs;
            }
            else {
                p_prev = p_act;
                continue;
            }

            /*Don't draw the first point. A second point is also required to draw the line*/
            if(i != 0) {
                ltd_area_t point_area;
                point_area.x1 = (int32_t)line_dsc.p1.x - point_w;
                point_area.x2 = (int32_t)line_dsc.p1.x + point_w;
                point_area.y1 = (int32_t)line_dsc.p1.y - point_h;
                point_area.y2 = (int32_t)line_dsc.p1.y + point_h;

                if(ser->y_points[p_prev] != LTD_CHART_POINT_NONE && ser->y_points[p_act] != LTD_CHART_POINT_NONE) {
                    line_dsc.base.id2 = i;
                    ltd_draw_line(layer, &line_dsc);
                    if(point_w && point_h) {
                        point_dsc_default.base.id2 = i;
                        ltd_draw_rect(layer, &point_dsc_default, &point_area);
                    }
                }

                p_prev = p_act;
            }

            /*Draw the last point*/
            if(i == chart->point_cnt) {

                if(ser->y_points[p_act] != LTD_CHART_POINT_NONE) {
                    ltd_area_t point_area;
                    point_area.x1 = (int32_t)line_dsc.p2.x - point_w;
                    point_area.x2 = (int32_t)line_dsc.p2.x + point_w;
                    point_area.y1 = (int32_t)line_dsc.p2.y - point_h;
                    point_area.y2 = (int32_t)line_dsc.p2.y + point_h;

                    point_dsc_default.base.id2 = i;
                    ltd_draw_rect(layer, &point_dsc_default, &point_area);
                }
            }
        }
        line_dsc.base.id1++;
        point_dsc_default.base.id1++;
        layer->_clip_area = clip_area_ori;
    }
}

static void draw_series_bar(ltd_obj_t * obj, ltd_layer_t * layer)
{
    ltd_area_t clip_area;
    if(_ltd_area_intersect(&clip_area, &obj->coords, &layer->_clip_area) == false) return;

    const ltd_area_t clip_area_ori = layer->_clip_area;
    layer->_clip_area = clip_area;

    ltd_chart_t * chart  = (ltd_chart_t *)obj;

    uint32_t i;
    ltd_area_t col_a;
    int32_t pad_left = ltd_obj_get_style_pad_left(obj, LTD_PART_MAIN);
    int32_t pad_top = ltd_obj_get_style_pad_top(obj, LTD_PART_MAIN);
    int32_t w = ltd_obj_get_content_width(obj);
    int32_t h  = ltd_obj_get_content_height(obj);
    int32_t y_tmp;
    ltd_chart_series_t * ser;
    uint32_t ser_cnt = ltd_ll_get_len(&chart->series_ll);
    int32_t block_gap = ltd_obj_get_style_pad_column(obj, LTD_PART_MAIN);  /*Gap between the column on ~adjacent X*/
    int32_t block_w = (w - ((chart->point_cnt - 1) * block_gap)) / chart->point_cnt;
    int32_t ser_gap = ltd_obj_get_style_pad_column(obj, LTD_PART_ITEMS); /*Gap between the columns on the ~same X*/
    int32_t col_w = (block_w - (ser_cnt - 1) * ser_gap) / ser_cnt;
    if(col_w < 1) col_w  = 1;

    int32_t border_w = ltd_obj_get_style_border_width(obj, LTD_PART_MAIN);
    int32_t x_ofs = pad_left - ltd_obj_get_scroll_left(obj) + border_w;
    int32_t y_ofs = pad_top - ltd_obj_get_scroll_top(obj) + border_w;

    ltd_draw_rect_dsc_t col_dsc;
    ltd_draw_rect_dsc_init(&col_dsc);
    ltd_obj_init_draw_rect_dsc(obj, LTD_PART_ITEMS, &col_dsc);
    col_dsc.bg_grad.dir = LTD_GRAD_DIR_NONE;
    col_dsc.bg_opa = LTD_OPA_COVER;

    /*Make the cols longer with `radius` to clip the rounding from the bottom*/
    col_a.y2 = obj->coords.y2 + col_dsc.radius;

    /*Go through all points*/
    for(i = 0; i < chart->point_cnt; i++) {
        int32_t x_act = (int32_t)((int32_t)(w - block_w) * i) / (chart->point_cnt - 1) + obj->coords.x1 + x_ofs;
        col_dsc.base.id2 = i;
        col_dsc.base.id1 = 0;

        /*Draw the current point of all data line*/
        LTD_LL_READ(&chart->series_ll, ser) {
            if(ser->hidden) continue;

            int32_t start_point = chart->update_mode == LTD_CHART_UPDATE_MODE_SHIFT ? ser->start_point : 0;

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

            if(ser->y_points[p_act] != LTD_CHART_POINT_NONE) {
                ltd_draw_rect(layer, &col_dsc, &col_a);
            }
            col_dsc.base.id1++;
        }
    }
    layer->_clip_area = clip_area_ori;
}

static void draw_cursors(ltd_obj_t * obj, ltd_layer_t * layer)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    if(ltd_ll_is_empty(&chart->cursor_ll)) return;

    ltd_area_t clip_area;
    if(!_ltd_area_intersect(&clip_area, &layer->_clip_area, &obj->coords)) return;

    const ltd_area_t clip_area_ori = layer->_clip_area;
    layer->_clip_area = clip_area;

    ltd_chart_cursor_t * cursor;

    ltd_draw_line_dsc_t line_dsc_ori;
    ltd_draw_line_dsc_init(&line_dsc_ori);
    ltd_obj_init_draw_line_dsc(obj, LTD_PART_CURSOR, &line_dsc_ori);

    ltd_draw_rect_dsc_t point_dsc_ori;
    ltd_draw_rect_dsc_init(&point_dsc_ori);
    ltd_obj_init_draw_rect_dsc(obj, LTD_PART_CURSOR, &point_dsc_ori);

    ltd_draw_line_dsc_t line_dsc;
    ltd_draw_rect_dsc_t point_dsc_tmp;

    int32_t point_w = ltd_obj_get_style_width(obj, LTD_PART_CURSOR) / 2;
    int32_t point_h = ltd_obj_get_style_width(obj, LTD_PART_CURSOR) / 2;

    /*Go through all cursor lines*/
    LTD_LL_READ_BACK(&chart->cursor_ll, cursor) {
        memcpy(&line_dsc, &line_dsc_ori, sizeof(ltd_draw_line_dsc_t));
        memcpy(&point_dsc_tmp, &point_dsc_ori, sizeof(ltd_draw_rect_dsc_t));
        line_dsc.color = cursor->color;
        point_dsc_tmp.bg_color = cursor->color;

        int32_t cx;
        int32_t cy;
        if(cursor->pos_set) {
            cx = cursor->pos.x;
            cy = cursor->pos.y;
        }
        else {
            if(cursor->point_id == LTD_CHART_POINT_NONE) continue;
            ltd_point_t p;
            ltd_chart_get_point_pos_by_id(obj, cursor->ser, cursor->point_id, &p);
            cx = p.x;
            cy = p.y;
        }

        cx += obj->coords.x1;
        cy += obj->coords.y1;

        ltd_area_t point_area;
        bool draw_point = point_w && point_h;
        point_area.x1 = cx - point_w;
        point_area.x2 = cx + point_w;
        point_area.y1 = cy - point_h;
        point_area.y2 = cy + point_h;

        if(cursor->dir & LTD_DIR_HOR) {
            line_dsc.p1.x = cursor->dir & LTD_DIR_LEFT ? obj->coords.x1 : cx;
            line_dsc.p1.y = cy;
            line_dsc.p2.x = cursor->dir & LTD_DIR_RIGHT ? obj->coords.x2 : cx;
            line_dsc.p2.y = line_dsc.p1.y;

            line_dsc.base.id2 = 0;
            point_dsc_tmp.base.id2 = 0;

            ltd_draw_line(layer, &line_dsc);

            if(draw_point) {
                ltd_draw_rect(layer, &point_dsc_tmp, &point_area);
            }
        }

        if(cursor->dir & LTD_DIR_VER) {
            line_dsc.p1.x = cx;
            line_dsc.p1.y = cursor->dir & LTD_DIR_TOP ? obj->coords.y1 : cy;
            line_dsc.p2.x = line_dsc.p1.x;
            line_dsc.p2.y = cursor->dir & LTD_DIR_BOTTOM ? obj->coords.y2 : cy;

            line_dsc.base.id2 = 1;
            point_dsc_tmp.base.id2 = 1;

            ltd_draw_line(layer, &line_dsc);

            if(draw_point) {
                ltd_draw_rect(layer, &point_dsc_tmp, &point_area);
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
static uint32_t get_index_from_x(ltd_obj_t * obj, int32_t x)
{
    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    int32_t w = ltd_obj_get_content_width(obj);
    int32_t pad_left = ltd_obj_get_style_pad_left(obj, LTD_PART_MAIN);
    x -= pad_left;

    if(x < 0) return 0;
    if(x > w) return chart->point_cnt - 1;
    if(chart->type == LTD_CHART_TYPE_LINE) return (x * (chart->point_cnt - 1) + w / 2) / w;
    if(chart->type == LTD_CHART_TYPE_BAR) return (x * chart->point_cnt) / w;

    return 0;
}

static void invalidate_point(ltd_obj_t * obj, uint32_t i)
{
    ltd_chart_t * chart  = (ltd_chart_t *)obj;
    if(i >= chart->point_cnt) return;

    int32_t w  = ltd_obj_get_content_width(obj);
    int32_t scroll_left = ltd_obj_get_scroll_left(obj);

    /*In shift mode the whole chart changes so the whole object*/
    if(chart->update_mode == LTD_CHART_UPDATE_MODE_SHIFT) {
        ltd_obj_invalidate(obj);
        return;
    }

    if(chart->type == LTD_CHART_TYPE_LINE) {
        int32_t bwidth = ltd_obj_get_style_border_width(obj, LTD_PART_MAIN);
        int32_t pleft = ltd_obj_get_style_pad_left(obj, LTD_PART_MAIN);
        int32_t x_ofs = obj->coords.x1 + pleft + bwidth - scroll_left;
        int32_t line_width = ltd_obj_get_style_line_width(obj, LTD_PART_ITEMS);
        int32_t point_w = ltd_obj_get_style_width(obj, LTD_PART_INDICATOR);

        ltd_area_t coords;
        ltd_area_copy(&coords, &obj->coords);
        coords.y1 -= line_width + point_w;
        coords.y2 += line_width + point_w;

        if(i < chart->point_cnt - 1) {
            coords.x1 = ((w * i) / (chart->point_cnt - 1)) + x_ofs - line_width - point_w;
            coords.x2 = ((w * (i + 1)) / (chart->point_cnt - 1)) + x_ofs + line_width + point_w;
            ltd_obj_invalidate_area(obj, &coords);
        }

        if(i > 0) {
            coords.x1 = ((w * (i - 1)) / (chart->point_cnt - 1)) + x_ofs - line_width - point_w;
            coords.x2 = ((w * i) / (chart->point_cnt - 1)) + x_ofs + line_width + point_w;
            ltd_obj_invalidate_area(obj, &coords);
        }
    }
    else if(chart->type == LTD_CHART_TYPE_BAR) {
        ltd_area_t col_a;
        /*Gap between the column on ~adjacent X*/
        int32_t block_gap = ltd_obj_get_style_pad_column(obj, LTD_PART_MAIN);

        int32_t block_w = (w + block_gap) / chart->point_cnt;

        int32_t bwidth = ltd_obj_get_style_border_width(obj, LTD_PART_MAIN);
        int32_t x_act;
        x_act = (int32_t)((int32_t)(block_w) * i) ;
        x_act += obj->coords.x1 + bwidth + ltd_obj_get_style_pad_left(obj, LTD_PART_MAIN);

        ltd_obj_get_coords(obj, &col_a);
        col_a.x1 = x_act - scroll_left;
        col_a.x2 = col_a.x1 + block_w;
        col_a.x1 -= block_gap;

        ltd_obj_invalidate_area(obj, &col_a);
    }
    else {
        ltd_obj_invalidate(obj);
    }
}

static void new_points_alloc(ltd_obj_t * obj, ltd_chart_series_t * ser, uint32_t cnt, int32_t ** a)
{
    if((*a) == NULL) return;

    ltd_chart_t * chart = (ltd_chart_t *) obj;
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
                new_points[i] = LTD_CHART_POINT_NONE; /*Fill up the rest with default value*/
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
                (*a)[i] = LTD_CHART_POINT_NONE;
            }
        }
    }
}

#endif
