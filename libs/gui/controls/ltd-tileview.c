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

#include "sinxos/gui/controls/ltd-tileview.h"

#ifdef CONFIG_USE_TILEVIEW

static void ltd_tileview_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_tileview_tile_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void tileview_event_cb(ltd_event_t * e);

const ltd_obj_class_t ltd_tileview_class = {
    .constructor_cb = ltd_tileview_constructor,
    .base_class = &ltd_obj_class,
    .instance_size = sizeof(ltd_tileview_t),
    .name = "tileview",
};

const ltd_obj_class_t ltd_tileview_tile_class = {
    .constructor_cb = ltd_tileview_tile_constructor,
    .base_class = &ltd_obj_class,
    .instance_size = sizeof(ltd_tileview_tile_t),
    .name = "tile",
};


ltd_obj_t * ltd_tileview_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_tileview_class, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

/*======================
 * Add/remove functions
 *=====================*/

ltd_obj_t * ltd_tileview_add_tile(ltd_obj_t * tv, uint8_t col_id, uint8_t row_id, ltd_dir_t dir)
{
    LTD_LOG_INFO("begin");

    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_tileview_tile_class, tv);
    ltd_obj_class_init_obj(obj);
    ltd_obj_set_pos(obj, col_id * ltd_obj_get_content_width(tv),
                   row_id * ltd_obj_get_content_height(tv));

    ltd_tileview_tile_t * tile = (ltd_tileview_tile_t *)obj;
    tile->dir = dir;

    if(col_id == 0 && row_id == 0) {
        ltd_obj_set_scroll_dir(tv, dir);
    }
    return obj;
}

void ltd_tileview_set_tile(ltd_obj_t * obj, ltd_obj_t * tile_obj, ltd_anim_enable_t anim_en)
{
    int32_t tx = ltd_obj_get_x(tile_obj);
    int32_t ty = ltd_obj_get_y(tile_obj);

    ltd_tileview_tile_t * tile = (ltd_tileview_tile_t *)tile_obj;
    ltd_tileview_t * tv = (ltd_tileview_t *) obj;
    tv->tile_act = (ltd_obj_t *)tile;

    ltd_obj_set_scroll_dir(obj, tile->dir);
    ltd_obj_scroll_to(obj, tx, ty, anim_en);
}

void ltd_tileview_set_tile_by_index(ltd_obj_t * tv, uint32_t col_id, uint32_t row_id, ltd_anim_enable_t anim_en)
{
    ltd_obj_update_layout(tv);

    int32_t w = ltd_obj_get_content_width(tv);
    int32_t h = ltd_obj_get_content_height(tv);

    int32_t tx = col_id * w;
    int32_t ty = row_id * h;

    uint32_t i;
    for(i = 0; i < ltd_obj_get_child_count(tv); i++) {
        ltd_obj_t * tile_obj = ltd_obj_get_child(tv, i);
        int32_t x = ltd_obj_get_x(tile_obj);
        int32_t y = ltd_obj_get_y(tile_obj);
        if(x == tx && y == ty) {
            ltd_tileview_set_tile(tv, tile_obj, anim_en);
            return;
        }
    }

    LTD_LOG_WARN("No tile found with at (%d,%d) index", (int)col_id, (int)row_id);
}

ltd_obj_t * ltd_tileview_get_tile_active(ltd_obj_t * obj)
{
    ltd_tileview_t * tv = (ltd_tileview_t *) obj;
    return tv->tile_act;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_tileview_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_obj_set_size(obj, LTD_PCT(100), LTD_PCT(100));
    ltd_obj_add_event_cb(obj, tileview_event_cb, GUI_EVENT_ALL, NULL);
    ltd_obj_add_flag(obj, LTD_OBJ_FLAG_SCROLL_ONE);
    ltd_obj_set_scroll_snap_x(obj, LTD_SCROLL_SNAP_CENTER);
    ltd_obj_set_scroll_snap_y(obj, LTD_SCROLL_SNAP_CENTER);

}

static void ltd_tileview_tile_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_obj_set_size(obj, LTD_PCT(100), LTD_PCT(100));
    ltd_obj_update_layout(obj);  /*Be sure the size is correct*/
}

static void tileview_event_cb(ltd_event_t * e)
{
    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_tileview_t * tv = (ltd_tileview_t *) obj;

    if(code == GUI_EVENT_SCROLL_END) {
        ltd_indev_t * indev = ltd_indev_active();
        if(indev && indev->state == LTD_INDEV_STATE_PRESSED) {
            return;
        }

        int32_t w = ltd_obj_get_content_width(obj);
        int32_t h = ltd_obj_get_content_height(obj);

        ltd_point_t scroll_end;
        ltd_obj_get_scroll_end(obj, &scroll_end);
        int32_t left = scroll_end.x;
        int32_t top = scroll_end.y;

        int32_t tx = ((left + (w / 2)) / w) * w;
        int32_t ty = ((top + (h / 2)) / h) * h;

        ltd_dir_t dir = LTD_DIR_ALL;
        uint32_t i;
        for(i = 0; i < ltd_obj_get_child_count(obj); i++) {
            ltd_obj_t * tile_obj = ltd_obj_get_child(obj, i);
            int32_t x = ltd_obj_get_x(tile_obj);
            int32_t y = ltd_obj_get_y(tile_obj);
            if(x == tx && y == ty) {
                ltd_tileview_tile_t * tile = (ltd_tileview_tile_t *)tile_obj;
                tv->tile_act = (ltd_obj_t *)tile;
                dir = tile->dir;
                ltd_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
                break;
            }
        }
        ltd_obj_set_scroll_dir(obj, dir);
    }
}
#endif /*CONFIG_USE_TILEVIEW*/
