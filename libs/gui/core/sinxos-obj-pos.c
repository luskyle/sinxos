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

#include "sinxos/gui/core/sinxos-gui-refresh.h"
#include "sinxos/gui/core/sinxos-display.h"
#include "sinxos/gui/core/sinxos-display-private.h"
#include "sinxos/gui/sinxos-gui-global.h"


#define MY_CLASS &sinxos_obj_class
#define update_layout_mutex SINXOS_GLOBAL_DEFAULT()->layout_update_mutex


static int32_t calc_content_width(sinxos_obj_t * obj);
static int32_t calc_content_height(sinxos_obj_t * obj);
static void layout_update_core(sinxos_obj_t * obj);
static void transform_point(const sinxos_obj_t * obj, sinxos_point_t * p, bool inv);


void sinxos_obj_set_pos(sinxos_obj_t * obj, int32_t x, int32_t y)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_obj_set_x(obj, x);
    sinxos_obj_set_y(obj, y);
}

void sinxos_obj_set_x(sinxos_obj_t * obj, int32_t x)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    bool res_x;
    sinxos_style_value_t v_x;

    res_x = sinxos_obj_get_local_style_prop(obj, SINXOS_STYLE_X, &v_x, 0);

    if((res_x == true && v_x.num != x) || res_x == false) {
        sinxos_obj_set_style_x(obj, x, 0);
    }
}

void sinxos_obj_set_y(sinxos_obj_t * obj, int32_t y)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    bool res_y;
    sinxos_style_value_t v_y;

    res_y = sinxos_obj_get_local_style_prop(obj, SINXOS_STYLE_Y, &v_y, 0);

    if((res_y == true && v_y.num != y) || res_y == false) {
        sinxos_obj_set_style_y(obj, y, 0);
    }
}

bool sinxos_obj_refr_size(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    /*If the width or height is set by a layout do not modify them*/
    if(obj->w_layout && obj->h_layout) return false;

    sinxos_obj_t * parent = sinxos_obj_get_parent(obj);
    if(parent == NULL) return false;

    bool w_is_content = false;
    bool w_is_pct = false;

    int32_t w;
    if(obj->w_layout) {
        w = sinxos_obj_get_width(obj);
    }
    else {
        w = sinxos_obj_get_style_width(obj, SINXOS_PART_MAIN);
        w_is_content = w == SINXOS_SIZE_CONTENT;
        w_is_pct = SINXOS_COORD_IS_PCT(w);
        int32_t parent_w = sinxos_obj_get_content_width(parent);

        if(w_is_content) {
            w = calc_content_width(obj);
        }
        else if(w_is_pct) {
            /*If parent has content size and the child has pct size
             *a circular dependency will occur. To solve it keep child size at zero */
            if(parent->w_layout == 0 && sinxos_obj_get_style_width(parent, 0) == SINXOS_SIZE_CONTENT) {
                w = sinxos_obj_get_style_space_left(obj, 0) + sinxos_obj_get_style_space_right(obj, 0);
            }
            else {
                w = (SINXOS_COORD_GET_PCT(w) * parent_w) / 100;
                w -= sinxos_obj_get_style_margin_left(obj, SINXOS_PART_MAIN) + sinxos_obj_get_style_margin_right(obj, SINXOS_PART_MAIN);
            }
        }

        int32_t minw = sinxos_obj_get_style_min_width(obj, SINXOS_PART_MAIN);
        int32_t maxw = sinxos_obj_get_style_max_width(obj, SINXOS_PART_MAIN);
        w = sinxos_clamp_width(w, minw, maxw, parent_w);
    }

    int32_t h;
    bool h_is_content = false;
    bool h_is_pct = false;
    if(obj->h_layout) {
        h = sinxos_obj_get_height(obj);
    }
    else {
        h = sinxos_obj_get_style_height(obj, SINXOS_PART_MAIN);
        h_is_content = h == SINXOS_SIZE_CONTENT;
        h_is_pct = SINXOS_COORD_IS_PCT(h);
        int32_t parent_h = sinxos_obj_get_content_height(parent);

        if(h_is_content) {
            h = calc_content_height(obj);
        }
        else if(h_is_pct) {
            /*If parent has content size and the child has pct size
             *a circular dependency will occur. To solve it keep child size at zero */
            if(parent->h_layout == 0 && sinxos_obj_get_style_height(parent, 0) == SINXOS_SIZE_CONTENT) {
                h = sinxos_obj_get_style_space_top(obj, 0) + sinxos_obj_get_style_space_bottom(obj, 0);
            }
            else {
                h = (SINXOS_COORD_GET_PCT(h) * parent_h) / 100;
                h -= sinxos_obj_get_style_margin_top(obj, SINXOS_PART_MAIN) + sinxos_obj_get_style_margin_bottom(obj, SINXOS_PART_MAIN);
            }
        }

        int32_t minh = sinxos_obj_get_style_min_height(obj, SINXOS_PART_MAIN);
        int32_t maxh = sinxos_obj_get_style_max_height(obj, SINXOS_PART_MAIN);
        h = sinxos_clamp_height(h, minh, maxh, parent_h);
    }

    /*Do nothing if the size is not changed*/
    /*It is very important else recursive resizing can occur without size change*/
    if(sinxos_obj_get_width(obj) == w && sinxos_obj_get_height(obj) == h) return false;

    /*Invalidate the original area*/
    sinxos_obj_invalidate(obj);

    /*Save the original coordinates*/
    sinxos_area_t ori;
    sinxos_obj_get_coords(obj, &ori);

    /*Check if the object inside the parent or not*/
    sinxos_area_t parent_fit_area;
    sinxos_obj_get_content_coords(parent, &parent_fit_area);

    /*If the object is already out of the parent and its position is changes
     *surely the scrollbars also changes so invalidate them*/
    bool on1 = _sinxos_area_is_in(&ori, &parent_fit_area, 0);
    if(!on1) sinxos_obj_scrollbar_invalidate(parent);

    /*Set the length and height
     *Be sure the content is not scrolled in an invalid position on the new size*/
    obj->coords.y2 = obj->coords.y1 + h - 1;
    if(sinxos_obj_get_style_base_dir(obj, SINXOS_PART_MAIN) == SINXOS_BASE_DIR_RTL) {
        obj->coords.x1 = obj->coords.x2 - w + 1;
    }
    else {
        obj->coords.x2 = obj->coords.x1 + w - 1;
    }

    /*Call the ancestor's event handler to the object with its new coordinates*/
    sinxos_obj_send_event(obj, GUI_EVENT_SIZE_CHANGED, &ori);

    /*Call the ancestor's event handler to the parent too*/
    sinxos_obj_send_event(parent, GUI_EVENT_CHILD_CHANGED, obj);

    /*Invalidate the new area*/
    sinxos_obj_invalidate(obj);

    obj->readjust_scroll_after_layout = 1;

    /*If the object was out of the parent invalidate the new scrollbar area too.
     *If it wasn't out of the parent but out now, also invalidate the scrollbars*/
    bool on2 = _sinxos_area_is_in(&obj->coords, &parent_fit_area, 0);
    if(on1 || (!on1 && on2)) sinxos_obj_scrollbar_invalidate(parent);

    sinxos_obj_refresh_ext_draw_size(obj);

    return true;
}

void sinxos_obj_set_size(sinxos_obj_t * obj, int32_t w, int32_t h)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_obj_set_width(obj, w);
    sinxos_obj_set_height(obj, h);
}

void sinxos_obj_set_width(sinxos_obj_t * obj, int32_t w)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    bool res_w;
    sinxos_style_value_t v_w;

    res_w = sinxos_obj_get_local_style_prop(obj, SINXOS_STYLE_WIDTH, &v_w, 0);

    if((res_w == true && v_w.num != w) || res_w == false) {
        sinxos_obj_set_style_width(obj, w, 0);
    }
}

void sinxos_obj_set_height(sinxos_obj_t * obj, int32_t h)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    bool res_h;
    sinxos_style_value_t v_h;

    res_h = sinxos_obj_get_local_style_prop(obj, SINXOS_STYLE_HEIGHT, &v_h, 0);

    if((res_h == true && v_h.num != h) || res_h == false) {
        sinxos_obj_set_style_height(obj, h, 0);
    }
}

void sinxos_obj_set_content_width(sinxos_obj_t * obj, int32_t w)
{
    int32_t left = sinxos_obj_get_style_space_left(obj, SINXOS_PART_MAIN);
    int32_t right = sinxos_obj_get_style_space_right(obj, SINXOS_PART_MAIN);
    sinxos_obj_set_width(obj, w + left + right);
}

void sinxos_obj_set_content_height(sinxos_obj_t * obj, int32_t h)
{
    int32_t top = sinxos_obj_get_style_space_top(obj, SINXOS_PART_MAIN);
    int32_t bottom = sinxos_obj_get_style_space_bottom(obj, SINXOS_PART_MAIN);
    sinxos_obj_set_height(obj, h + top + bottom);
}

void sinxos_obj_set_layout(sinxos_obj_t * obj, uint32_t layout)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_obj_set_style_layout(obj, layout, 0);

    sinxos_obj_mark_layout_as_dirty(obj);
}

bool sinxos_obj_is_layout_positioned(const sinxos_obj_t * obj)
{
    if(sinxos_obj_has_flag_any(obj, SINXOS_OBJ_FLAG_HIDDEN | SINXOS_OBJ_FLAG_IGNORE_LAYOUT | SINXOS_OBJ_FLAG_FLOATING)) return false;

    sinxos_obj_t * parent = sinxos_obj_get_parent(obj);
    if(parent == NULL) return false;

    uint32_t layout = sinxos_obj_get_style_layout(parent, SINXOS_PART_MAIN);
    if(layout) return true;
    else return false;
}

void sinxos_obj_mark_layout_as_dirty(sinxos_obj_t * obj)
{
    obj->layout_inv = 1;

    /*Mark the screen as dirty too to mark that there is something to do on this screen*/
    sinxos_obj_t * scr = sinxos_obj_get_screen(obj);
    scr->scr_layout_inv = 1;

    /*Make the display refreshing*/
    sinxos_display_t * disp = sinxos_obj_get_display(scr);
    sinxos_display_send_event(disp, GUI_EVENT_REFR_REQUEST, NULL);
}

void sinxos_obj_update_layout(const sinxos_obj_t * obj)
{
    if(update_layout_mutex) {
        SINXOS_LOG_TRACE("Already running, returning");
        return;
    }
    ;
    update_layout_mutex = true;

    sinxos_obj_t * scr = sinxos_obj_get_screen(obj);
    /*Repeat until there are no more layout invalidations*/
    while(scr->scr_layout_inv) {
        SINXOS_LOG_TRACE("Layout update begin");
        scr->scr_layout_inv = 0;
        layout_update_core(scr);
        SINXOS_LOG_TRACE("Layout update end");
    }

    update_layout_mutex = false;
    ;
}

void sinxos_obj_set_align(sinxos_obj_t * obj, sinxos_align_t align)
{
    sinxos_obj_set_style_align(obj, align, 0);
}

void sinxos_obj_align(sinxos_obj_t * obj, sinxos_align_t align, int32_t x_ofs, int32_t y_ofs)
{
    sinxos_obj_set_style_align(obj, align, 0);
    sinxos_obj_set_pos(obj, x_ofs, y_ofs);
}

void sinxos_obj_align_to(sinxos_obj_t * obj, const sinxos_obj_t * base, sinxos_align_t align, int32_t x_ofs, int32_t y_ofs)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_obj_update_layout(obj);
    if(base == NULL) base = sinxos_obj_get_parent(obj);

    SINXOS_ASSERT_OBJ(base, MY_CLASS);

    int32_t x = 0;
    int32_t y = 0;

    sinxos_obj_t * parent = sinxos_obj_get_parent(obj);

    SINXOS_ASSERT_OBJ(parent, MY_CLASS);

    int32_t pleft = sinxos_obj_get_style_space_left(parent, SINXOS_PART_MAIN);
    int32_t ptop = sinxos_obj_get_style_space_top(parent, SINXOS_PART_MAIN);

    int32_t bleft = sinxos_obj_get_style_space_left(base, SINXOS_PART_MAIN);
    int32_t btop = sinxos_obj_get_style_space_top(base, SINXOS_PART_MAIN);

    if(align == SINXOS_ALIGN_DEFAULT) {
        if(sinxos_obj_get_style_base_dir(base, SINXOS_PART_MAIN) == SINXOS_BASE_DIR_RTL) align = SINXOS_ALIGN_TOP_RIGHT;
        else align = SINXOS_ALIGN_TOP_LEFT;
    }

    switch(align) {
        case SINXOS_ALIGN_CENTER:
            x = sinxos_obj_get_content_width(base) / 2 - sinxos_obj_get_width(obj) / 2 + bleft;
            y = sinxos_obj_get_content_height(base) / 2 - sinxos_obj_get_height(obj) / 2 + btop;
            break;

        case SINXOS_ALIGN_TOP_LEFT:
            x = bleft;
            y = btop;
            break;

        case SINXOS_ALIGN_TOP_MID:
            x = sinxos_obj_get_content_width(base) / 2 - sinxos_obj_get_width(obj) / 2 + bleft;
            y = btop;
            break;

        case SINXOS_ALIGN_TOP_RIGHT:
            x = sinxos_obj_get_content_width(base) - sinxos_obj_get_width(obj) + bleft;
            y = btop;
            break;

        case SINXOS_ALIGN_BOTTOM_LEFT:
            x = bleft;
            y = sinxos_obj_get_content_height(base) - sinxos_obj_get_height(obj) + btop;
            break;
        case SINXOS_ALIGN_BOTTOM_MID:
            x = sinxos_obj_get_content_width(base) / 2 - sinxos_obj_get_width(obj) / 2 + bleft;
            y = sinxos_obj_get_content_height(base) - sinxos_obj_get_height(obj) + btop;
            break;

        case SINXOS_ALIGN_BOTTOM_RIGHT:
            x = sinxos_obj_get_content_width(base) - sinxos_obj_get_width(obj) + bleft;
            y = sinxos_obj_get_content_height(base) - sinxos_obj_get_height(obj) + btop;
            break;

        case SINXOS_ALIGN_LEFT_MID:
            x = bleft;
            y = sinxos_obj_get_content_height(base) / 2 - sinxos_obj_get_height(obj) / 2 + btop;
            break;

        case SINXOS_ALIGN_RIGHT_MID:
            x = sinxos_obj_get_content_width(base) - sinxos_obj_get_width(obj) + bleft;
            y = sinxos_obj_get_content_height(base) / 2 - sinxos_obj_get_height(obj) / 2 + btop;
            break;

        case SINXOS_ALIGN_OUT_TOP_LEFT:
            x = 0;
            y = -sinxos_obj_get_height(obj);
            break;

        case SINXOS_ALIGN_OUT_TOP_MID:
            x = sinxos_obj_get_width(base) / 2 - sinxos_obj_get_width(obj) / 2;
            y = -sinxos_obj_get_height(obj);
            break;

        case SINXOS_ALIGN_OUT_TOP_RIGHT:
            x = sinxos_obj_get_width(base) - sinxos_obj_get_width(obj);
            y = -sinxos_obj_get_height(obj);
            break;

        case SINXOS_ALIGN_OUT_BOTTOM_LEFT:
            x = 0;
            y = sinxos_obj_get_height(base);
            break;

        case SINXOS_ALIGN_OUT_BOTTOM_MID:
            x = sinxos_obj_get_width(base) / 2 - sinxos_obj_get_width(obj) / 2;
            y = sinxos_obj_get_height(base);
            break;

        case SINXOS_ALIGN_OUT_BOTTOM_RIGHT:
            x = sinxos_obj_get_width(base) - sinxos_obj_get_width(obj);
            y = sinxos_obj_get_height(base);
            break;

        case SINXOS_ALIGN_OUT_LEFT_TOP:
            x = -sinxos_obj_get_width(obj);
            y = 0;
            break;

        case SINXOS_ALIGN_OUT_LEFT_MID:
            x = -sinxos_obj_get_width(obj);
            y = sinxos_obj_get_height(base) / 2 - sinxos_obj_get_height(obj) / 2;
            break;

        case SINXOS_ALIGN_OUT_LEFT_BOTTOM:
            x = -sinxos_obj_get_width(obj);
            y = sinxos_obj_get_height(base) - sinxos_obj_get_height(obj);
            break;

        case SINXOS_ALIGN_OUT_RIGHT_TOP:
            x = sinxos_obj_get_width(base);
            y = 0;
            break;

        case SINXOS_ALIGN_OUT_RIGHT_MID:
            x = sinxos_obj_get_width(base);
            y = sinxos_obj_get_height(base) / 2 - sinxos_obj_get_height(obj) / 2;
            break;

        case SINXOS_ALIGN_OUT_RIGHT_BOTTOM:
            x = sinxos_obj_get_width(base);
            y = sinxos_obj_get_height(base) - sinxos_obj_get_height(obj);
            break;
    }

    if(SINXOS_COORD_IS_PCT(x_ofs)) x_ofs = (sinxos_obj_get_width(base) * SINXOS_COORD_GET_PCT(x_ofs)) / 100;
    if(SINXOS_COORD_IS_PCT(y_ofs)) y_ofs = (sinxos_obj_get_height(base) * SINXOS_COORD_GET_PCT(y_ofs)) / 100;
    if(sinxos_obj_get_style_base_dir(parent, SINXOS_PART_MAIN) == SINXOS_BASE_DIR_RTL) {
        x += x_ofs + base->coords.x1 - parent->coords.x1 + sinxos_obj_get_scroll_right(parent) - pleft;
    }
    else {
        x += x_ofs + base->coords.x1 - parent->coords.x1 + sinxos_obj_get_scroll_left(parent) - pleft;
    }
    y += y_ofs + base->coords.y1 - parent->coords.y1 + sinxos_obj_get_scroll_top(parent) - ptop;
    sinxos_obj_set_style_align(obj, SINXOS_ALIGN_TOP_LEFT, 0);
    sinxos_obj_set_pos(obj, x, y);

}

void sinxos_obj_get_coords(const sinxos_obj_t * obj, sinxos_area_t * coords)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_area_copy(coords, &obj->coords);
}

int32_t sinxos_obj_get_x(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    int32_t rel_x;
    sinxos_obj_t * parent = sinxos_obj_get_parent(obj);
    if(parent) {
        rel_x  = obj->coords.x1 - parent->coords.x1;
        rel_x += sinxos_obj_get_scroll_x(parent);
        rel_x -= sinxos_obj_get_style_space_left(parent, SINXOS_PART_MAIN);
    }
    else {
        rel_x = obj->coords.x1;
    }
    return rel_x;
}

int32_t sinxos_obj_get_x2(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    return sinxos_obj_get_x(obj) + sinxos_obj_get_width(obj);
}

int32_t sinxos_obj_get_y(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    int32_t rel_y;
    sinxos_obj_t * parent = sinxos_obj_get_parent(obj);
    if(parent) {
        rel_y = obj->coords.y1 - parent->coords.y1;
        rel_y += sinxos_obj_get_scroll_y(parent);
        rel_y -= sinxos_obj_get_style_space_top(parent, SINXOS_PART_MAIN);
    }
    else {
        rel_y = obj->coords.y1;
    }
    return rel_y;
}

int32_t sinxos_obj_get_y2(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    return sinxos_obj_get_y(obj) + sinxos_obj_get_height(obj);
}

int32_t sinxos_obj_get_x_aligned(const sinxos_obj_t * obj)
{
    return sinxos_obj_get_style_x(obj, SINXOS_PART_MAIN);
}

int32_t sinxos_obj_get_y_aligned(const sinxos_obj_t * obj)
{
    return sinxos_obj_get_style_y(obj, SINXOS_PART_MAIN);
}

int32_t sinxos_obj_get_width(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    return sinxos_area_get_width(&obj->coords);
}

int32_t sinxos_obj_get_height(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    return sinxos_area_get_height(&obj->coords);
}

int32_t sinxos_obj_get_content_width(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    int32_t left = sinxos_obj_get_style_space_left(obj, SINXOS_PART_MAIN);
    int32_t right = sinxos_obj_get_style_space_right(obj, SINXOS_PART_MAIN);

    return sinxos_obj_get_width(obj) - left - right;
}

int32_t sinxos_obj_get_content_height(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    int32_t top = sinxos_obj_get_style_space_top(obj, SINXOS_PART_MAIN);
    int32_t bottom = sinxos_obj_get_style_space_bottom(obj, SINXOS_PART_MAIN);

    return sinxos_obj_get_height(obj) - top - bottom;
}

void sinxos_obj_get_content_coords(const sinxos_obj_t * obj, sinxos_area_t * area)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_obj_get_coords(obj, area);
    area->x1 += sinxos_obj_get_style_space_left(obj, SINXOS_PART_MAIN);
    area->x2 -= sinxos_obj_get_style_space_right(obj, SINXOS_PART_MAIN);
    area->y1 += sinxos_obj_get_style_space_top(obj, SINXOS_PART_MAIN);
    area->y2 -= sinxos_obj_get_style_space_bottom(obj, SINXOS_PART_MAIN);

}

int32_t sinxos_obj_get_self_width(const sinxos_obj_t * obj)
{
    sinxos_point_t p = {0, SINXOS_COORD_MIN};
    sinxos_obj_send_event((sinxos_obj_t *)obj, GUI_EVENT_GET_SELF_SIZE, &p);
    return p.x;
}

int32_t sinxos_obj_get_self_height(const sinxos_obj_t * obj)
{
    sinxos_point_t p = {SINXOS_COORD_MIN, 0};
    sinxos_obj_send_event((sinxos_obj_t *)obj, GUI_EVENT_GET_SELF_SIZE, &p);
    return p.y;
}

bool sinxos_obj_refresh_self_size(sinxos_obj_t * obj)
{
    int32_t w_set = sinxos_obj_get_style_width(obj, SINXOS_PART_MAIN);
    int32_t h_set = sinxos_obj_get_style_height(obj, SINXOS_PART_MAIN);
    if(w_set != SINXOS_SIZE_CONTENT && h_set != SINXOS_SIZE_CONTENT) return false;

    sinxos_obj_mark_layout_as_dirty(obj);
    return true;
}

void sinxos_obj_refr_pos(sinxos_obj_t * obj)
{
    if(sinxos_obj_is_layout_positioned(obj)) return;

    sinxos_obj_t * parent = sinxos_obj_get_parent(obj);
    int32_t x = sinxos_obj_get_style_x(obj, SINXOS_PART_MAIN);
    int32_t y = sinxos_obj_get_style_y(obj, SINXOS_PART_MAIN);

    if(parent == NULL) {
        sinxos_obj_move_to(obj, x, y);
        return;
    }

    /*Handle percentage value*/
    int32_t pw = sinxos_obj_get_content_width(parent);
    int32_t ph = sinxos_obj_get_content_height(parent);
    if(SINXOS_COORD_IS_PCT(x)) x = (pw * SINXOS_COORD_GET_PCT(x)) / 100;
    if(SINXOS_COORD_IS_PCT(y)) y = (ph * SINXOS_COORD_GET_PCT(y)) / 100;

    /*Handle percentage value of translate*/
    int32_t tr_x = sinxos_obj_get_style_translate_x(obj, SINXOS_PART_MAIN);
    int32_t tr_y = sinxos_obj_get_style_translate_y(obj, SINXOS_PART_MAIN);
    int32_t w = sinxos_obj_get_width(obj);
    int32_t h = sinxos_obj_get_height(obj);
    if(SINXOS_COORD_IS_PCT(tr_x)) tr_x = (w * SINXOS_COORD_GET_PCT(tr_x)) / 100;
    if(SINXOS_COORD_IS_PCT(tr_y)) tr_y = (h * SINXOS_COORD_GET_PCT(tr_y)) / 100;

    /*Use the translation*/
    x += tr_x;
    y += tr_y;

    sinxos_align_t align = sinxos_obj_get_style_align(obj, SINXOS_PART_MAIN);

    if(align == SINXOS_ALIGN_DEFAULT) {
        if(sinxos_obj_get_style_base_dir(parent, SINXOS_PART_MAIN) == SINXOS_BASE_DIR_RTL) align = SINXOS_ALIGN_TOP_RIGHT;
        else align = SINXOS_ALIGN_TOP_LEFT;
    }

    switch(align) {
        case SINXOS_ALIGN_TOP_LEFT:
            break;
        case SINXOS_ALIGN_TOP_MID:
            x += pw / 2 - w / 2;
            break;
        case SINXOS_ALIGN_TOP_RIGHT:
            x += pw - w;
            break;
        case SINXOS_ALIGN_LEFT_MID:
            y += ph / 2 - h / 2;
            break;
        case SINXOS_ALIGN_BOTTOM_LEFT:
            y += ph - h;
            break;
        case SINXOS_ALIGN_BOTTOM_MID:
            x += pw / 2 - w / 2;
            y += ph - h;
            break;
        case SINXOS_ALIGN_BOTTOM_RIGHT:
            x += pw - w;
            y += ph - h;
            break;
        case SINXOS_ALIGN_RIGHT_MID:
            x += pw - w;
            y += ph / 2 - h / 2;
            break;
        case SINXOS_ALIGN_CENTER:
            x += pw / 2 - w / 2;
            y += ph / 2 - h / 2;
            break;
        default:
            break;
    }

    sinxos_obj_move_to(obj, x, y);
}

void sinxos_obj_move_to(sinxos_obj_t * obj, int32_t x, int32_t y)
{
    /*Convert x and y to absolute coordinates*/
    sinxos_obj_t * parent = obj->parent;

    if(parent) {
        if(sinxos_obj_has_flag(obj, SINXOS_OBJ_FLAG_FLOATING)) {
            x += parent->coords.x1;
            y += parent->coords.y1;
        }
        else {
            x += parent->coords.x1 - sinxos_obj_get_scroll_x(parent);
            y += parent->coords.y1 - sinxos_obj_get_scroll_y(parent);
        }

        x += sinxos_obj_get_style_space_left(parent, SINXOS_PART_MAIN);
        y += sinxos_obj_get_style_space_top(parent, SINXOS_PART_MAIN);
    }

    /*Calculate and set the movement*/
    sinxos_point_t diff;
    diff.x = x - obj->coords.x1;
    diff.y = y - obj->coords.y1;

    /*Do nothing if the position is not changed*/
    /*It is very important else recursive positioning can
     *occur without position change*/
    if(diff.x == 0 && diff.y == 0) return;

    /*Invalidate the original area*/
    sinxos_obj_invalidate(obj);

    /*Save the original coordinates*/
    sinxos_area_t ori;
    sinxos_obj_get_coords(obj, &ori);

    /*Check if the object inside the parent or not*/
    sinxos_area_t parent_fit_area;
    bool on1 = false;
    if(parent) {
        sinxos_obj_get_content_coords(parent, &parent_fit_area);

        /*If the object is already out of the parent and its position is changes
         *surely the scrollbars also changes so invalidate them*/
        on1 = _sinxos_area_is_in(&ori, &parent_fit_area, 0);
        if(!on1) sinxos_obj_scrollbar_invalidate(parent);
    }

    obj->coords.x1 += diff.x;
    obj->coords.y1 += diff.y;
    obj->coords.x2 += diff.x;
    obj->coords.y2 += diff.y;

    sinxos_obj_move_children_by(obj, diff.x, diff.y, false);

    /*Call the ancestor's event handler to the parent too*/
    if(parent) sinxos_obj_send_event(parent, GUI_EVENT_CHILD_CHANGED, obj);

    /*Invalidate the new area*/
    sinxos_obj_invalidate(obj);

    /*If the object was out of the parent invalidate the new scrollbar area too.
     *If it wasn't out of the parent but out now, also invalidate the scrollbars*/
    if(parent) {
        bool on2 = _sinxos_area_is_in(&obj->coords, &parent_fit_area, 0);
        if(on1 || (!on1 && on2)) sinxos_obj_scrollbar_invalidate(parent);
    }
}

void sinxos_obj_move_children_by(sinxos_obj_t * obj, int32_t x_diff, int32_t y_diff, bool ignore_floating)
{
    uint32_t i;
    uint32_t child_cnt = sinxos_obj_get_child_count(obj);
    for(i = 0; i < child_cnt; i++) {
        sinxos_obj_t * child = obj->spec_attr->children[i];
        if(ignore_floating && sinxos_obj_has_flag(child, SINXOS_OBJ_FLAG_FLOATING)) continue;
        child->coords.x1 += x_diff;
        child->coords.y1 += y_diff;
        child->coords.x2 += x_diff;
        child->coords.y2 += y_diff;

        sinxos_obj_move_children_by(child, x_diff, y_diff, false);
    }
}

void sinxos_obj_transform_point(const sinxos_obj_t * obj, sinxos_point_t * p, bool recursive, bool inv)
{
    if(obj) {
        sinxos_layer_type_t layer_type = _sinxos_obj_get_layer_type(obj);
        bool do_tranf = layer_type == SINXOS_LAYER_TYPE_TRANSFORM;
        if(inv) {
            if(recursive) sinxos_obj_transform_point(sinxos_obj_get_parent(obj), p, recursive, inv);
            if(do_tranf) transform_point(obj, p, inv);
        }
        else {
            if(do_tranf) transform_point(obj, p, inv);
            if(recursive) sinxos_obj_transform_point(sinxos_obj_get_parent(obj), p, recursive, inv);
        }
    }
}

void sinxos_obj_get_transformed_area(const sinxos_obj_t * obj, sinxos_area_t * area, bool recursive,
                                 bool inv)
{
    sinxos_point_t p[4] = {
        {area->x1, area->y1},
        {area->x1, area->y2},
        {area->x2, area->y1},
        {area->x2, area->y2},
    };

    sinxos_obj_transform_point(obj, &p[0], recursive, inv);
    sinxos_obj_transform_point(obj, &p[1], recursive, inv);
    sinxos_obj_transform_point(obj, &p[2], recursive, inv);
    sinxos_obj_transform_point(obj, &p[3], recursive, inv);

    area->x1 = MIN4(p[0].x, p[1].x, p[2].x, p[3].x);
    area->x2 = MAX4(p[0].x, p[1].x, p[2].x, p[3].x);
    area->y1 = MIN4(p[0].y, p[1].y, p[2].y, p[3].y);
    area->y2 = MAX4(p[0].y, p[1].y, p[2].y, p[3].y);
}

void sinxos_obj_invalidate_area(const sinxos_obj_t * obj, const sinxos_area_t * area)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_display_t * disp   = sinxos_obj_get_display(obj);
    if(!sinxos_display_is_invalidation_enabled(disp)) return;

    sinxos_area_t area_tmp;
    sinxos_area_copy(&area_tmp, area);
    if(!sinxos_obj_area_is_visible(obj, &area_tmp)) return;

    sinxos_invalid_area(sinxos_obj_get_display(obj),  &area_tmp);
}

void sinxos_obj_invalidate(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    /*Truncate the area to the object*/
    sinxos_area_t obj_coords;
    int32_t ext_size = _sinxos_obj_get_ext_draw_size(obj);
    sinxos_area_copy(&obj_coords, &obj->coords);
    obj_coords.x1 -= ext_size;
    obj_coords.y1 -= ext_size;
    obj_coords.x2 += ext_size;
    obj_coords.y2 += ext_size;

    sinxos_obj_invalidate_area(obj, &obj_coords);
}

bool sinxos_obj_area_is_visible(const sinxos_obj_t * obj, sinxos_area_t * area)
{
    if(sinxos_obj_has_flag(obj, SINXOS_OBJ_FLAG_HIDDEN)) return false;

    /*Invalidate the object only if it belongs to the current or previous or one of the layers'*/
    sinxos_obj_t * obj_scr = sinxos_obj_get_screen(obj);
    sinxos_display_t * disp   = sinxos_obj_get_display(obj_scr);
    if(obj_scr != sinxos_display_get_screen_active(disp) &&
       obj_scr != sinxos_display_get_screen_prev(disp) &&
       obj_scr != sinxos_display_get_layer_bottom(disp) &&
       obj_scr != sinxos_display_get_layer_top(disp) &&
       obj_scr != sinxos_display_get_layer_sys(disp)) {
        return false;
    }

    /*Truncate the area to the object*/
    sinxos_area_t obj_coords;
    int32_t ext_size = _sinxos_obj_get_ext_draw_size(obj);
    sinxos_area_copy(&obj_coords, &obj->coords);
    sinxos_area_increase(&obj_coords, ext_size, ext_size);

    /*The area is not on the object*/
    if(!_sinxos_area_intersect(area, area, &obj_coords)) return false;

    sinxos_obj_get_transformed_area(obj, area, true, false);

    /*Truncate recursively to the parents*/
    sinxos_obj_t * parent = sinxos_obj_get_parent(obj);
    while(parent != NULL) {
        /*If the parent is hidden then the child is hidden and won't be drawn*/
        if(sinxos_obj_has_flag(parent, SINXOS_OBJ_FLAG_HIDDEN)) return false;

        /*Truncate to the parent and if no common parts break*/
        sinxos_area_t parent_coords = parent->coords;
        if(sinxos_obj_has_flag(parent, SINXOS_OBJ_FLAG_OVERFLOW_VISIBLE)) {
            int32_t parent_ext_size = _sinxos_obj_get_ext_draw_size(parent);
            sinxos_area_increase(&parent_coords, parent_ext_size, parent_ext_size);
        }

        sinxos_obj_get_transformed_area(parent, &parent_coords, true, false);
        if(!_sinxos_area_intersect(area, area, &parent_coords)) return false;

        parent = sinxos_obj_get_parent(parent);
    }

    return true;
}

bool sinxos_obj_is_visible(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_area_t obj_coords;
    int32_t ext_size = _sinxos_obj_get_ext_draw_size(obj);
    sinxos_area_copy(&obj_coords, &obj->coords);
    obj_coords.x1 -= ext_size;
    obj_coords.y1 -= ext_size;
    obj_coords.x2 += ext_size;
    obj_coords.y2 += ext_size;

    return sinxos_obj_area_is_visible(obj, &obj_coords);
}

void sinxos_obj_set_ext_click_area(sinxos_obj_t * obj, int32_t size)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_obj_allocate_spec_attr(obj);
    obj->spec_attr->ext_click_pad = size;
}

void sinxos_obj_get_click_area(const sinxos_obj_t * obj, sinxos_area_t * area)
{
    sinxos_area_copy(area, &obj->coords);
    if(obj->spec_attr) {
        sinxos_area_increase(area, obj->spec_attr->ext_click_pad, obj->spec_attr->ext_click_pad);
    }
}

int32_t sinxos_clamp_width(int32_t width, int32_t min_width, int32_t max_width, int32_t ref_width)
{
    if(SINXOS_COORD_IS_PCT(min_width)) min_width = (ref_width * SINXOS_COORD_GET_PCT(min_width)) / 100;
    if(SINXOS_COORD_IS_PCT(max_width)) max_width = (ref_width * SINXOS_COORD_GET_PCT(max_width)) / 100;
    return CLAMP(min_width, width, max_width);
}

int32_t sinxos_clamp_height(int32_t height, int32_t min_height, int32_t max_height, int32_t ref_height)
{
    if(SINXOS_COORD_IS_PCT(min_height)) min_height = (ref_height * SINXOS_COORD_GET_PCT(min_height)) / 100;
    if(SINXOS_COORD_IS_PCT(max_height)) max_height = (ref_height * SINXOS_COORD_GET_PCT(max_height)) / 100;
    return CLAMP(min_height, height, max_height);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static int32_t calc_content_width(sinxos_obj_t * obj)
{
    int32_t scroll_x_tmp = sinxos_obj_get_scroll_x(obj);
    if(obj->spec_attr) obj->spec_attr->scroll.x = 0;

    int32_t space_right = sinxos_obj_get_style_space_right(obj, SINXOS_PART_MAIN);
    int32_t space_left = sinxos_obj_get_style_space_left(obj, SINXOS_PART_MAIN);

    int32_t self_w;
    self_w = sinxos_obj_get_self_width(obj) + space_left + space_right;

    int32_t child_res = SINXOS_COORD_MIN;
    uint32_t i;
    uint32_t child_cnt = sinxos_obj_get_child_count(obj);
    /*With RTL find the left most coordinate*/
    if(sinxos_obj_get_style_base_dir(obj, SINXOS_PART_MAIN) == SINXOS_BASE_DIR_RTL) {
        for(i = 0; i < child_cnt; i++) {
            int32_t child_res_tmp = SINXOS_COORD_MIN;
            sinxos_obj_t * child = obj->spec_attr->children[i];
            if(sinxos_obj_has_flag_any(child,  SINXOS_OBJ_FLAG_HIDDEN | SINXOS_OBJ_FLAG_FLOATING)) continue;

            if(!sinxos_obj_is_layout_positioned(child)) {
                sinxos_align_t align = sinxos_obj_get_style_align(child, 0);
                switch(align) {
                    case SINXOS_ALIGN_DEFAULT:
                    case SINXOS_ALIGN_TOP_RIGHT:
                    case SINXOS_ALIGN_BOTTOM_RIGHT:
                    case SINXOS_ALIGN_RIGHT_MID:
                        /*Normal right aligns. Other are ignored due to possible circular dependencies*/
                        child_res_tmp = obj->coords.x2 - child->coords.x1 + 1;
                        break;
                    default:
                        /* Consider other cases only if x=0 and use the width of the object.
                         * With x!=0 circular dependency could occur. */
                        if(sinxos_obj_get_style_x(child, 0) == 0) {
                            child_res_tmp = sinxos_area_get_width(&child->coords) + space_right;
                            child_res_tmp += sinxos_obj_get_style_margin_left(child, SINXOS_PART_MAIN);
                        }
                        break;
                }
            }
            else {
                child_res_tmp = obj->coords.x2 - child->coords.x1 + 1;
            }
            child_res = MAX2(child_res, child_res_tmp + sinxos_obj_get_style_margin_left(child, SINXOS_PART_MAIN));
        }
        if(child_res != SINXOS_COORD_MIN) {
            child_res += space_left;
        }
    }
    /*Else find the right most coordinate*/
    else {
        for(i = 0; i < child_cnt; i++) {
            int32_t child_res_tmp = SINXOS_COORD_MIN;
            sinxos_obj_t * child = obj->spec_attr->children[i];
            if(sinxos_obj_has_flag_any(child,  SINXOS_OBJ_FLAG_HIDDEN | SINXOS_OBJ_FLAG_FLOATING)) continue;

            if(!sinxos_obj_is_layout_positioned(child)) {
                sinxos_align_t align = sinxos_obj_get_style_align(child, 0);
                switch(align) {
                    case SINXOS_ALIGN_DEFAULT:
                    case SINXOS_ALIGN_TOP_LEFT:
                    case SINXOS_ALIGN_BOTTOM_LEFT:
                    case SINXOS_ALIGN_LEFT_MID:
                        /*Normal left aligns.*/
                        child_res_tmp = child->coords.x2 - obj->coords.x1 + 1;
                        break;
                    default:
                        /* Consider other cases only if x=0 and use the width of the object.
                         * With x!=0 circular dependency could occur. */
                        if(sinxos_obj_get_style_y(child, 0) == 0) {
                            child_res_tmp = sinxos_area_get_width(&child->coords) + space_left;
                            child_res_tmp += sinxos_obj_get_style_margin_right(child, SINXOS_PART_MAIN);
                        }
                        break;
                }
            }
            else {
                child_res_tmp = child->coords.x2 - obj->coords.x1 + 1;
            }

            child_res = MAX2(child_res, child_res_tmp + sinxos_obj_get_style_margin_right(child, SINXOS_PART_MAIN));
        }

        if(child_res != SINXOS_COORD_MIN) {
            child_res += space_right;
        }
    }

    if(obj->spec_attr) obj->spec_attr->scroll.x = -scroll_x_tmp;

    if(child_res == SINXOS_COORD_MIN) return self_w;
    return MAX2(child_res, self_w);
}

static int32_t calc_content_height(sinxos_obj_t * obj)
{
    int32_t scroll_y_tmp = sinxos_obj_get_scroll_y(obj);
    if(obj->spec_attr) obj->spec_attr->scroll.y = 0;

    int32_t space_top = sinxos_obj_get_style_space_top(obj, SINXOS_PART_MAIN);
    int32_t space_bottom = sinxos_obj_get_style_space_bottom(obj, SINXOS_PART_MAIN);

    int32_t self_h;
    self_h = sinxos_obj_get_self_height(obj) + space_top + space_bottom;

    int32_t child_res = SINXOS_COORD_MIN;
    uint32_t i;
    uint32_t child_cnt = sinxos_obj_get_child_count(obj);
    for(i = 0; i < child_cnt; i++) {
        int32_t child_res_tmp = SINXOS_COORD_MIN;
        sinxos_obj_t * child = obj->spec_attr->children[i];
        if(sinxos_obj_has_flag_any(child,  SINXOS_OBJ_FLAG_HIDDEN | SINXOS_OBJ_FLAG_FLOATING)) continue;

        if(!sinxos_obj_is_layout_positioned(child)) {
            sinxos_align_t align = sinxos_obj_get_style_align(child, 0);
            switch(align) {
                case SINXOS_ALIGN_DEFAULT:
                case SINXOS_ALIGN_TOP_RIGHT:
                case SINXOS_ALIGN_TOP_MID:
                case SINXOS_ALIGN_TOP_LEFT:
                    /*Normal top aligns. */
                    child_res_tmp = child->coords.y2 - obj->coords.y1 + 1;
                    break;
                default:
                    /* Consider other cases only if y=0 and use the height of the object.
                     * With y!=0 circular dependency could occur. */
                    if(sinxos_obj_get_style_y(child, 0) == 0) {
                        child_res_tmp = sinxos_area_get_height(&child->coords) + space_top;
                        child_res_tmp += sinxos_obj_get_style_margin_top(child, SINXOS_PART_MAIN);
                    }
                    break;
            }
        }
        else {
            child_res_tmp = child->coords.y2 - obj->coords.y1 + 1;
        }

        child_res = MAX2(child_res, child_res_tmp + sinxos_obj_get_style_margin_bottom(child, SINXOS_PART_MAIN));
    }

    if(obj->spec_attr) obj->spec_attr->scroll.y = -scroll_y_tmp;

    if(child_res == SINXOS_COORD_MIN) return self_h;
    return MAX2(self_h, child_res + space_bottom);
}

static void layout_update_core(sinxos_obj_t * obj)
{
    uint32_t i;
    uint32_t child_cnt = sinxos_obj_get_child_count(obj);
    for(i = 0; i < child_cnt; i++) {
        sinxos_obj_t * child = obj->spec_attr->children[i];
        layout_update_core(child);
    }

    if(obj->layout_inv) {
        obj->layout_inv = 0;
        sinxos_obj_refr_size(obj);
        sinxos_obj_refr_pos(obj);

        if(child_cnt > 0) {
            _sinxos_layout_apply(obj);
        }
    }

    if(obj->readjust_scroll_after_layout) {
        obj->readjust_scroll_after_layout = 0;
        sinxos_obj_readjust_scroll(obj, SINXOS_ANIM_OFF);
    }
}

static void transform_point(const sinxos_obj_t * obj, sinxos_point_t * p, bool inv)
{
    int32_t angle = sinxos_obj_get_style_transform_rotation(obj, 0);
    int32_t scale_x = sinxos_obj_get_style_transform_scale_x_safe(obj, 0);
    int32_t scale_y = sinxos_obj_get_style_transform_scale_y_safe(obj, 0);

    if(angle == 0 && scale_x == SINXOS_SCALE_NONE && scale_y == SINXOS_SCALE_NONE) return;

    sinxos_point_t pivot = {
        .x = sinxos_obj_get_style_transform_pivot_x(obj, 0),
        .y = sinxos_obj_get_style_transform_pivot_y(obj, 0)
    };

    if(SINXOS_COORD_IS_PCT(pivot.x)) {
        pivot.x = (SINXOS_COORD_GET_PCT(pivot.x) * sinxos_area_get_width(&obj->coords)) / 100;
    }
    if(SINXOS_COORD_IS_PCT(pivot.y)) {
        pivot.y = (SINXOS_COORD_GET_PCT(pivot.y) * sinxos_area_get_height(&obj->coords)) / 100;
    }

    pivot.x = obj->coords.x1 + pivot.x;
    pivot.y = obj->coords.y1 + pivot.y;

    if(inv) {
        angle = -angle;
        scale_x = (256 * 256) / scale_x;
        scale_y = (256 * 256) / scale_y;
    }

    sinxos_point_transform(p, angle, scale_x, scale_y, &pivot, !inv);
}
