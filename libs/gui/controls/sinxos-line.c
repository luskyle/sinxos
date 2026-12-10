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

#include "sinxos/gui/controls/sinxos-line.h"
#include "sinxos/gui/core/draw/sinxos-draw.h"
#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"
#include "sinxos/math/math.h"

#ifdef CONFIG_USE_LINE

#define MY_CLASS &sinxos_line_class


static void sinxos_line_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_line_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);


const sinxos_obj_class_t sinxos_line_class = {
    .constructor_cb = sinxos_line_constructor,
    .event_cb = sinxos_line_event,
    .width_def = SINXOS_SIZE_CONTENT,
    .height_def = SINXOS_SIZE_CONTENT,
    .instance_size = sizeof(sinxos_line_t),
    .base_class = &sinxos_obj_class,
    .name = "line",
};


sinxos_obj_t * sinxos_line_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void sinxos_line_set_points(sinxos_obj_t * obj, const sinxos_point_precise_t points[], uint32_t point_num)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_line_t * line = (sinxos_line_t *)obj;
    line->point_array    = points;
    line->point_num      = point_num;

    sinxos_obj_refresh_self_size(obj);

    sinxos_obj_invalidate(obj);
}

void sinxos_line_set_y_invert(sinxos_obj_t * obj, bool en)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_line_t * line = (sinxos_line_t *)obj;
    if(line->y_inv == en) return;

    line->y_inv = en ? 1U : 0U;

    sinxos_obj_invalidate(obj);
}

/*=====================
 * Getter functions
 *====================*/

bool sinxos_line_get_y_invert(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_line_t * line = (sinxos_line_t *)obj;

    return line->y_inv == 1U;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_line_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_line_t * line = (sinxos_line_t *)obj;

    line->point_num   = 0;
    line->point_array = NULL;
    line->y_inv       = 0;

    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_CLICKABLE);

    SINXOS_TRACE_OBJ_CREATE("finished");
}

static inline sinxos_value_precise_t resolve_point_coord(sinxos_value_precise_t coord, int32_t max)
{
    if(SINXOS_COORD_IS_PCT((int32_t)coord)) {
        return CLAMP(0, max * SINXOS_COORD_GET_PCT((int32_t)coord) / 100, max);
    }
    else {
        return coord;
    }
}

static void sinxos_line_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    bool res;

    /*Call the ancestor's event handler*/
    res = sinxos_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);

    if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {
        /*The corner of the skew lines is out of the intended area*/
        int32_t line_width = sinxos_obj_get_style_line_width(obj, SINXOS_PART_MAIN);
        int32_t * s = sinxos_event_get_param(e);
        if(*s < line_width) *s = line_width;
    }
    else if(code == GUI_EVENT_GET_SELF_SIZE) {
        sinxos_line_t * line = (sinxos_line_t *)obj;

        if(line->point_num == 0 || line->point_array == NULL) return;

        sinxos_point_t * p = sinxos_event_get_param(e);
        int32_t w = 0;
        int32_t h = 0;

        uint32_t i;
        for(i = 0; i < line->point_num; i++) {
            if(!SINXOS_COORD_IS_PCT((int32_t)line->point_array[i].x)) {
                w = (int32_t)MAX2(line->point_array[i].x, w);
            }

            if(!SINXOS_COORD_IS_PCT((int32_t)line->point_array[i].y)) {
                h = (int32_t)MAX2(line->point_array[i].y, h);
            }
        }

        p->x = w;
        p->y = h;
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        sinxos_line_t * line = (sinxos_line_t *)obj;
        sinxos_layer_t * layer = sinxos_event_get_layer(e);

        if(line->point_num == 0 || line->point_array == NULL) return;

        sinxos_area_t area;
        sinxos_obj_get_coords(obj, &area);
        int32_t x_ofs = area.x1 - sinxos_obj_get_scroll_x(obj);
        int32_t y_ofs = area.y1 - sinxos_obj_get_scroll_y(obj);

        sinxos_draw_line_dsc_t line_dsc;
        sinxos_draw_line_dsc_init(&line_dsc);
        sinxos_obj_init_draw_line_dsc(obj, SINXOS_PART_MAIN, &line_dsc);

        /*Read all points and draw the lines*/
        uint32_t i;
        for(i = 0; i < line->point_num - 1; i++) {
            int32_t w = sinxos_obj_get_width(obj);
            int32_t h = sinxos_obj_get_height(obj);

            line_dsc.p1.x = resolve_point_coord(line->point_array[i].x, w) + x_ofs;
            line_dsc.p1.y = resolve_point_coord(line->point_array[i].y, h);

            line_dsc.p2.x = resolve_point_coord(line->point_array[i + 1].x, w) + x_ofs;
            line_dsc.p2.y = resolve_point_coord(line->point_array[i + 1].y, h);

            if(line->y_inv == 0) {
                line_dsc.p1.y = line_dsc.p1.y + y_ofs;
                line_dsc.p2.y = line_dsc.p2.y + y_ofs;
            }
            else {
                line_dsc.p1.y = h - line_dsc.p1.y + y_ofs;
                line_dsc.p2.y = h - line_dsc.p2.y + y_ofs;
            }

            sinxos_draw_line(layer, &line_dsc);
            line_dsc.round_start = 0;   /*Draw the rounding only on the end points after the first line*/
        }
    }
}

#endif /*CONFIG_USE_LINE*/
