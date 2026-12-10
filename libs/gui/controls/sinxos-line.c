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

#include "sinxos/gui/controls/ltd-line.h"
#include "sinxos/gui/core/draw/ltd-draw.h"
#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"
#include "sinxos/math/math.h"

#ifdef CONFIG_USE_LINE

#define MY_CLASS &ltd_line_class


static void ltd_line_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_line_event(const ltd_obj_class_t * class_p, ltd_event_t * e);


const ltd_obj_class_t ltd_line_class = {
    .constructor_cb = ltd_line_constructor,
    .event_cb = ltd_line_event,
    .width_def = LTD_SIZE_CONTENT,
    .height_def = LTD_SIZE_CONTENT,
    .instance_size = sizeof(ltd_line_t),
    .base_class = &ltd_obj_class,
    .name = "line",
};


ltd_obj_t * ltd_line_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void ltd_line_set_points(ltd_obj_t * obj, const ltd_point_precise_t points[], uint32_t point_num)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_line_t * line = (ltd_line_t *)obj;
    line->point_array    = points;
    line->point_num      = point_num;

    ltd_obj_refresh_self_size(obj);

    ltd_obj_invalidate(obj);
}

void ltd_line_set_y_invert(ltd_obj_t * obj, bool en)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_line_t * line = (ltd_line_t *)obj;
    if(line->y_inv == en) return;

    line->y_inv = en ? 1U : 0U;

    ltd_obj_invalidate(obj);
}

/*=====================
 * Getter functions
 *====================*/

bool ltd_line_get_y_invert(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_line_t * line = (ltd_line_t *)obj;

    return line->y_inv == 1U;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_line_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_line_t * line = (ltd_line_t *)obj;

    line->point_num   = 0;
    line->point_array = NULL;
    line->y_inv       = 0;

    ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_CLICKABLE);

    LTD_TRACE_OBJ_CREATE("finished");
}

static inline ltd_value_precise_t resolve_point_coord(ltd_value_precise_t coord, int32_t max)
{
    if(LTD_COORD_IS_PCT((int32_t)coord)) {
        return CLAMP(0, max * LTD_COORD_GET_PCT((int32_t)coord) / 100, max);
    }
    else {
        return coord;
    }
}

static void ltd_line_event(const ltd_obj_class_t * class_p, ltd_event_t * e)
{
    bool res;

    /*Call the ancestor's event handler*/
    res = ltd_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * obj = ltd_event_get_current_target(e);

    if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {
        /*The corner of the skew lines is out of the intended area*/
        int32_t line_width = ltd_obj_get_style_line_width(obj, LTD_PART_MAIN);
        int32_t * s = ltd_event_get_param(e);
        if(*s < line_width) *s = line_width;
    }
    else if(code == GUI_EVENT_GET_SELF_SIZE) {
        ltd_line_t * line = (ltd_line_t *)obj;

        if(line->point_num == 0 || line->point_array == NULL) return;

        ltd_point_t * p = ltd_event_get_param(e);
        int32_t w = 0;
        int32_t h = 0;

        uint32_t i;
        for(i = 0; i < line->point_num; i++) {
            if(!LTD_COORD_IS_PCT((int32_t)line->point_array[i].x)) {
                w = (int32_t)MAX2(line->point_array[i].x, w);
            }

            if(!LTD_COORD_IS_PCT((int32_t)line->point_array[i].y)) {
                h = (int32_t)MAX2(line->point_array[i].y, h);
            }
        }

        p->x = w;
        p->y = h;
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        ltd_line_t * line = (ltd_line_t *)obj;
        ltd_layer_t * layer = ltd_event_get_layer(e);

        if(line->point_num == 0 || line->point_array == NULL) return;

        ltd_area_t area;
        ltd_obj_get_coords(obj, &area);
        int32_t x_ofs = area.x1 - ltd_obj_get_scroll_x(obj);
        int32_t y_ofs = area.y1 - ltd_obj_get_scroll_y(obj);

        ltd_draw_line_dsc_t line_dsc;
        ltd_draw_line_dsc_init(&line_dsc);
        ltd_obj_init_draw_line_dsc(obj, LTD_PART_MAIN, &line_dsc);

        /*Read all points and draw the lines*/
        uint32_t i;
        for(i = 0; i < line->point_num - 1; i++) {
            int32_t w = ltd_obj_get_width(obj);
            int32_t h = ltd_obj_get_height(obj);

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

            ltd_draw_line(layer, &line_dsc);
            line_dsc.round_start = 0;   /*Draw the rounding only on the end points after the first line*/
        }
    }
}

#endif /*CONFIG_USE_LINE*/
