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

#include "sinxos/gui/controls/sinxos-tileview.h"

#ifdef CONFIG_USE_TILEVIEW

static void sinxos_tileview_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_tileview_tile_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void tileview_event_cb(sinxos_event_t * e);

const sinxos_obj_class_t sinxos_tileview_class = {
    .constructor_cb = sinxos_tileview_constructor,
    .base_class = &sinxos_obj_class,
    .instance_size = sizeof(sinxos_tileview_t),
    .name = "tileview",
};

const sinxos_obj_class_t sinxos_tileview_tile_class = {
    .constructor_cb = sinxos_tileview_tile_constructor,
    .base_class = &sinxos_obj_class,
    .instance_size = sizeof(sinxos_tileview_tile_t),
    .name = "tile",
};


sinxos_obj_t * sinxos_tileview_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_tileview_class, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

/*======================
 * Add/remove functions
 *=====================*/

sinxos_obj_t * sinxos_tileview_add_tile(sinxos_obj_t * tv, uint8_t col_id, uint8_t row_id, sinxos_dir_t dir)
{
    SINXOS_LOG_INFO("begin");

    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_tileview_tile_class, tv);
    sinxos_obj_class_init_obj(obj);
    sinxos_obj_set_pos(obj, col_id * sinxos_obj_get_content_width(tv),
                   row_id * sinxos_obj_get_content_height(tv));

    sinxos_tileview_tile_t * tile = (sinxos_tileview_tile_t *)obj;
    tile->dir = dir;

    if(col_id == 0 && row_id == 0) {
        sinxos_obj_set_scroll_dir(tv, dir);
    }
    return obj;
}

void sinxos_tileview_set_tile(sinxos_obj_t * obj, sinxos_obj_t * tile_obj, sinxos_anim_enable_t anim_en)
{
    int32_t tx = sinxos_obj_get_x(tile_obj);
    int32_t ty = sinxos_obj_get_y(tile_obj);

    sinxos_tileview_tile_t * tile = (sinxos_tileview_tile_t *)tile_obj;
    sinxos_tileview_t * tv = (sinxos_tileview_t *) obj;
    tv->tile_act = (sinxos_obj_t *)tile;

    sinxos_obj_set_scroll_dir(obj, tile->dir);
    sinxos_obj_scroll_to(obj, tx, ty, anim_en);
}

void sinxos_tileview_set_tile_by_index(sinxos_obj_t * tv, uint32_t col_id, uint32_t row_id, sinxos_anim_enable_t anim_en)
{
    sinxos_obj_update_layout(tv);

    int32_t w = sinxos_obj_get_content_width(tv);
    int32_t h = sinxos_obj_get_content_height(tv);

    int32_t tx = col_id * w;
    int32_t ty = row_id * h;

    uint32_t i;
    for(i = 0; i < sinxos_obj_get_child_count(tv); i++) {
        sinxos_obj_t * tile_obj = sinxos_obj_get_child(tv, i);
        int32_t x = sinxos_obj_get_x(tile_obj);
        int32_t y = sinxos_obj_get_y(tile_obj);
        if(x == tx && y == ty) {
            sinxos_tileview_set_tile(tv, tile_obj, anim_en);
            return;
        }
    }

    SINXOS_LOG_WARN("No tile found with at (%d,%d) index", (int)col_id, (int)row_id);
}

sinxos_obj_t * sinxos_tileview_get_tile_active(sinxos_obj_t * obj)
{
    sinxos_tileview_t * tv = (sinxos_tileview_t *) obj;
    return tv->tile_act;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_tileview_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_obj_set_size(obj, SINXOS_PCT(100), SINXOS_PCT(100));
    sinxos_obj_add_event_cb(obj, tileview_event_cb, GUI_EVENT_ALL, NULL);
    sinxos_obj_add_flag(obj, SINXOS_OBJ_FLAG_SCROLL_ONE);
    sinxos_obj_set_scroll_snap_x(obj, SINXOS_SCROLL_SNAP_CENTER);
    sinxos_obj_set_scroll_snap_y(obj, SINXOS_SCROLL_SNAP_CENTER);

}

static void sinxos_tileview_tile_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_obj_set_size(obj, SINXOS_PCT(100), SINXOS_PCT(100));
    sinxos_obj_update_layout(obj);  /*Be sure the size is correct*/
}

static void tileview_event_cb(sinxos_event_t * e)
{
    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_tileview_t * tv = (sinxos_tileview_t *) obj;

    if(code == GUI_EVENT_SCROLL_END) {
        sinxos_indev_t * indev = sinxos_indev_active();
        if(indev && indev->state == SINXOS_INDEV_STATE_PRESSED) {
            return;
        }

        int32_t w = sinxos_obj_get_content_width(obj);
        int32_t h = sinxos_obj_get_content_height(obj);

        sinxos_point_t scroll_end;
        sinxos_obj_get_scroll_end(obj, &scroll_end);
        int32_t left = scroll_end.x;
        int32_t top = scroll_end.y;

        int32_t tx = ((left + (w / 2)) / w) * w;
        int32_t ty = ((top + (h / 2)) / h) * h;

        sinxos_dir_t dir = SINXOS_DIR_ALL;
        uint32_t i;
        for(i = 0; i < sinxos_obj_get_child_count(obj); i++) {
            sinxos_obj_t * tile_obj = sinxos_obj_get_child(obj, i);
            int32_t x = sinxos_obj_get_x(tile_obj);
            int32_t y = sinxos_obj_get_y(tile_obj);
            if(x == tx && y == ty) {
                sinxos_tileview_tile_t * tile = (sinxos_tileview_tile_t *)tile_obj;
                tv->tile_act = (sinxos_obj_t *)tile;
                dir = tile->dir;
                sinxos_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
                break;
            }
        }
        sinxos_obj_set_scroll_dir(obj, dir);
    }
}
#endif /*CONFIG_USE_TILEVIEW*/
