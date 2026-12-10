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


#include "kernel/core/ltd-dummy-tick.h"
#include "kernel/core/ltd-timer.h"
#include "sinxos/gui/core/ltd-gui-refresh.h"
#include "sinxos/gui/ltd-gui-global.h"
#include "sinxos/gui/core/ltd-display.h"
#include "sinxos/gui/core/ltd-display-private.h"
#include "sinxos/gui/core/misc/ltd-profiler.h"
#include "sinxos/gui/core/draw/ltd-draw.h"
#include "sinxos/gui/core/font/ltd-font-fmt-txt.h"
#include "sinxos/stddef.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/math/math.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/draw/ltd-draw-mask.h"


/*Display being refreshed*/
#define disp_refr LTD_GLOBAL_DEFAULT()->disp_refresh


static void ltd_refr_join_area(void);
static void refr_invalid_areas(void);
static void refr_sync_areas(void);
static void refr_area(const ltd_area_t * area_p);
static void refr_area_part(ltd_layer_t * layer);
static ltd_obj_t * ltd_refr_get_top_obj(const ltd_area_t * area_p, ltd_obj_t * obj);
static void refr_obj_and_children(ltd_layer_t * layer, ltd_obj_t * top_obj);
static void refr_obj(ltd_layer_t * layer, ltd_obj_t * obj);
static uint32_t get_max_row(ltd_display_t * disp, int32_t area_w, int32_t area_h);
static void draw_buf_flush(ltd_display_t * disp);
static void call_flush_cb(ltd_display_t * disp, const ltd_area_t * area, uint8_t * px_map);
static void wait_for_flushing(ltd_display_t * disp);

/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/
#ifdef CONFIG_USE_LOG
    #define LTD_TRACE_REFR(...) LTD_LOG_TRACE(__VA_ARGS__)
#else
    #define LTD_TRACE_REFR(...)
#endif

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

/**
 * Initialize the screen refresh subsystem
 */
void ltd_refresh_init(void)
{
}

void ltd_refresh_deinit(void)
{
}

void ltd_refr_now(ltd_display_t * disp)
{
    ltd_anim_refr_now();

    if(disp) {
        if(disp->refr_timer) ltd_display_refresh_timer(disp->refr_timer);
    }
    else {
        ltd_display_t * d;
        d = ltd_display_get_next(NULL);
        while(d) {
            if(d->refr_timer) ltd_display_refresh_timer(d->refr_timer);
            d = ltd_display_get_next(d);
        }
    }
}

void ltd_obj_redraw(ltd_layer_t * layer, ltd_obj_t * obj)
{
    ltd_area_t clip_area_ori = layer->_clip_area;
    ltd_area_t clip_coords_for_obj;

    /*Truncate the clip area to `obj size + ext size` area*/
    ltd_area_t obj_coords_ext;
    ltd_obj_get_coords(obj, &obj_coords_ext);
    int32_t ext_draw_size = _ltd_obj_get_ext_draw_size(obj);
    ltd_area_increase(&obj_coords_ext, ext_draw_size, ext_draw_size);

    if(!_ltd_area_intersect(&clip_coords_for_obj, &clip_area_ori, &obj_coords_ext)) return;
    /*If the object is visible on the current clip area*/
    layer->_clip_area = clip_coords_for_obj;

    ltd_obj_send_event(obj, GUI_EVENT_DRAW_MAIN_BEGIN, layer);
    ltd_obj_send_event(obj, GUI_EVENT_DRAW_MAIN, layer);
    ltd_obj_send_event(obj, GUI_EVENT_DRAW_MAIN_END, layer);

    const ltd_area_t * obj_coords;
    if(ltd_obj_has_flag(obj, LTD_OBJ_FLAG_OVERFLOW_VISIBLE)) {
        obj_coords = &obj_coords_ext;
    }
    else {
        obj_coords = &obj->coords;
    }
    ltd_area_t clip_coords_for_children;
    bool refr_children = true;
    if(!_ltd_area_intersect(&clip_coords_for_children, &clip_area_ori, obj_coords)) {
        refr_children = false;
    }

    if(refr_children) {
        uint32_t i;
        uint32_t child_cnt = ltd_obj_get_child_count(obj);
        if(child_cnt == 0) {
            /*If the object was visible on the clip area call the post draw events too*/
            layer->_clip_area = clip_coords_for_obj;
            /*If all the children are redrawn make 'post draw' draw*/
            ltd_obj_send_event(obj, GUI_EVENT_DRAW_POST_BEGIN, layer);
            ltd_obj_send_event(obj, GUI_EVENT_DRAW_POST, layer);
            ltd_obj_send_event(obj, GUI_EVENT_DRAW_POST_END, layer);
        }
        else {
            layer->_clip_area = clip_coords_for_children;
            bool clip_corner = ltd_obj_get_style_clip_corner(obj, LTD_PART_MAIN);

            int32_t radius = 0;
            if(clip_corner) {
                radius = ltd_obj_get_style_radius(obj, LTD_PART_MAIN);
                if(radius == 0) clip_corner = false;
            }

            if(clip_corner == false) {
                for(i = 0; i < child_cnt; i++) {
                    ltd_obj_t * child = obj->spec_attr->children[i];
                    refr_obj(layer, child);
                }

                /*If the object was visible on the clip area call the post draw events too*/
                layer->_clip_area = clip_coords_for_obj;
                /*If all the children are redrawn make 'post draw' draw*/
                ltd_obj_send_event(obj, GUI_EVENT_DRAW_POST_BEGIN, layer);
                ltd_obj_send_event(obj, GUI_EVENT_DRAW_POST, layer);
                ltd_obj_send_event(obj, GUI_EVENT_DRAW_POST_END, layer);
            }
            else {
                ltd_layer_t * layer_children;
                ltd_draw_mask_rect_dsc_t mask_draw_dsc;
                ltd_draw_mask_rect_dsc_init(&mask_draw_dsc);
                mask_draw_dsc.radius = radius;
                mask_draw_dsc.area = obj->coords;

                ltd_draw_image_dsc_t img_draw_dsc;
                ltd_draw_image_dsc_init(&img_draw_dsc);

                int32_t short_side = MIN2(ltd_area_get_width(&obj->coords), ltd_area_get_height(&obj->coords));
                int32_t rout = MIN2(radius, short_side >> 1);

                ltd_area_t bottom = obj->coords;
                bottom.y1 = bottom.y2 - rout + 1;
                if(_ltd_area_intersect(&bottom, &bottom, &clip_area_ori)) {
                    layer_children = ltd_draw_layer_create(layer, LTD_COLOR_FORMAT_ARGB8888, &bottom);

                    for(i = 0; i < child_cnt; i++) {
                        ltd_obj_t * child = obj->spec_attr->children[i];
                        refr_obj(layer_children, child);
                    }

                    /*If all the children are redrawn send 'post draw' draw*/
                    ltd_obj_send_event(obj, GUI_EVENT_DRAW_POST_BEGIN, layer_children);
                    ltd_obj_send_event(obj, GUI_EVENT_DRAW_POST, layer_children);
                    ltd_obj_send_event(obj, GUI_EVENT_DRAW_POST_END, layer_children);

                    ltd_draw_mask_rect(layer_children, &mask_draw_dsc);

                    img_draw_dsc.src = layer_children;
                    ltd_draw_layer(layer, &img_draw_dsc, &bottom);
                }

                ltd_area_t top = obj->coords;
                top.y2 = top.y1 + rout - 1;
                if(_ltd_area_intersect(&top, &top, &clip_area_ori)) {
                    layer_children = ltd_draw_layer_create(layer, LTD_COLOR_FORMAT_ARGB8888, &top);

                    for(i = 0; i < child_cnt; i++) {
                        ltd_obj_t * child = obj->spec_attr->children[i];
                        refr_obj(layer_children, child);
                    }

                    /*If all the children are redrawn send 'post draw' draw*/
                    ltd_obj_send_event(obj, GUI_EVENT_DRAW_POST_BEGIN, layer_children);
                    ltd_obj_send_event(obj, GUI_EVENT_DRAW_POST, layer_children);
                    ltd_obj_send_event(obj, GUI_EVENT_DRAW_POST_END, layer_children);

                    ltd_draw_mask_rect(layer_children, &mask_draw_dsc);

                    img_draw_dsc.src = layer_children;
                    ltd_draw_layer(layer, &img_draw_dsc, &top);

                }

                ltd_area_t mid = obj->coords;
                mid.y1 += rout;
                mid.y2 -= rout;
                if(_ltd_area_intersect(&mid, &mid, &clip_area_ori)) {
                    layer->_clip_area = mid;
                    for(i = 0; i < child_cnt; i++) {
                        ltd_obj_t * child = obj->spec_attr->children[i];
                        refr_obj(layer, child);
                    }

                    /*If all the children are redrawn make 'post draw' draw*/
                    ltd_obj_send_event(obj, GUI_EVENT_DRAW_POST_BEGIN, layer);
                    ltd_obj_send_event(obj, GUI_EVENT_DRAW_POST, layer);
                    ltd_obj_send_event(obj, GUI_EVENT_DRAW_POST_END, layer);

                }

            }
        }
    }

    layer->_clip_area = clip_area_ori;
}

void ltd_invalid_area(ltd_display_t * disp, const ltd_area_t * area_p)
{
    if(!disp) disp = ltd_display_get_default();
    if(!disp) return;
    if(!ltd_display_is_invalidation_enabled(disp)) return;

    assert(!disp->rendering_in_progress);

    /*Clear the invalidate buffer if the parameter is NULL*/
    if(area_p == NULL) {
        disp->inv_p = 0;
        return;
    }

    ltd_area_t scr_area;
    scr_area.x1 = 0;
    scr_area.y1 = 0;
    scr_area.x2 = ltd_display_get_horizontal_resolution(disp) - 1;
    scr_area.y2 = ltd_display_get_vertical_resolution(disp) - 1;

    ltd_area_t com_area;
    bool suc;

    suc = _ltd_area_intersect(&com_area, area_p, &scr_area);
    if(suc == false)  return; /*Out of the screen*/

    /*If there were at least 1 invalid area in full refresh mode, redraw the whole screen*/
    if(disp->render_mode == LTD_DISPLAY_RENDER_MODE_FULL) {
        disp->inv_areas[0] = scr_area;
        disp->inv_p = 1;
        ltd_display_send_event(disp, GUI_EVENT_REFR_REQUEST, NULL);
        return;
    }

    bool res = ltd_display_send_event(disp, GUI_EVENT_INVALIDATE_AREA, &com_area);
    if(res != true) return;

    /*Save only if this area is not in one of the saved areas*/
    uint16_t i;
    for(i = 0; i < disp->inv_p; i++) {
        if(_ltd_area_is_in(&com_area, &disp->inv_areas[i], 0) != false) return;
    }

    /*Save the area*/
    ltd_area_t * tmp_area_p = &com_area;
    if(disp->inv_p >= CONFIG_INV_BUF_SIZE) { /*If no place for the area add the screen*/
        disp->inv_p = 0;
        tmp_area_p = &scr_area;
    }
    ltd_area_copy(&disp->inv_areas[disp->inv_p], tmp_area_p);
    disp->inv_p++;

    ltd_display_send_event(disp, GUI_EVENT_REFR_REQUEST, NULL);
}

/**
 * Get the display which is being refreshed
 * @return the display being refreshed
 */
ltd_display_t * ltd_refresh_get_display(void)
{
    return disp_refr;
}

/**
 * Get the display which is being refreshed
 * @return the display being refreshed
 */
void ltd_refresh_set_display(ltd_display_t * disp)
{
    disp_refr = disp;
}

void ltd_display_refresh_timer(ltd_timer_t * tmr)
{
    ;
    LTD_TRACE_REFR("begin");

    if(tmr) {
        disp_refr = tmr->user_data;
        /* Ensure the timer does not run again automatically.
         * This is done before refreshing in case refreshing invalidates something else.
         * However if the performance monitor is enabled keep the timer running to count the FPS.*/
#if !(defined(CONFIG_USE_PERF_MONITOR) && CONFIG_USE_PERF_MONITOR)
        ltd_timer_pause(tmr);
#endif
    }
    else {
        disp_refr = ltd_display_get_default();
    }

    if(disp_refr == NULL) {
        LTD_LOG_WARN("No display registered");
        return;
    }

    ltd_draw_buf_t * buf_act = disp_refr->buf_act;
    if(!(buf_act && buf_act->data && buf_act->data_size)) {
        LTD_LOG_WARN("No draw buffer");
        return;
    }

    ltd_display_send_event(disp_refr, GUI_EVENT_REFR_START, NULL);

    ltd_obj_update_layout(disp_refr->act_scr);
    if(disp_refr->prev_scr) ltd_obj_update_layout(disp_refr->prev_scr);

    ltd_obj_update_layout(disp_refr->bottom_layer);
    ltd_obj_update_layout(disp_refr->top_layer);
    ltd_obj_update_layout(disp_refr->sys_layer);

#ifdef CONFIG_USE_PROFILER
    CONFIG_PROFILER_END_TAG("layout");
#endif

    /*Do nothing if there is no active screen*/
    if(disp_refr->act_scr == NULL) {
        disp_refr->inv_p = 0;
        LTD_LOG_WARN("there is no active screen");
        goto refr_finish;
    }

    ltd_refr_join_area();
    refr_sync_areas();
    refr_invalid_areas();

    if(disp_refr->inv_p == 0) goto refr_finish;

    /*If refresh happened ...*/
    ltd_display_send_event(disp_refr, GUI_EVENT_RENDER_READY, NULL);

    if(!ltd_display_is_double_buffered(disp_refr) ||
       disp_refr->render_mode != LTD_DISPLAY_RENDER_MODE_DIRECT) goto refr_clean_up;

    /*With double buffered direct mode synchronize the rendered areas to the other buffer*/
    /*We need to wait for ready here to not mess up the active screen*/
    wait_for_flushing(disp_refr);

    uint32_t i;
    for(i = 0; i < disp_refr->inv_p; i++) {
        if(disp_refr->inv_area_joined[i])
            continue;

        ltd_area_t * sync_area = ltd_ll_ins_tail(&disp_refr->sync_areas);
        *sync_area = disp_refr->inv_areas[i];
    }

refr_clean_up:
    memset(disp_refr->inv_areas, 0, sizeof(disp_refr->inv_areas));
    memset(disp_refr->inv_area_joined, 0, sizeof(disp_refr->inv_area_joined));
    disp_refr->inv_p = 0;

refr_finish:

#ifdef CONFIG_SW_COMPLEX
    _ltd_draw_sw_mask_cleanup();
#endif

    ltd_display_send_event(disp_refr, GUI_EVENT_REFR_READY, NULL);

    LTD_TRACE_REFR("finished");
    ;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

/**
 * Join the areas which has got common parts
 */
static void ltd_refr_join_area(void)
{
    ;
    uint32_t join_from;
    uint32_t join_in;
    ltd_area_t joined_area;
    for(join_in = 0; join_in < disp_refr->inv_p; join_in++) {
        if(disp_refr->inv_area_joined[join_in] != 0) continue;

        /*Check all areas to join them in 'join_in'*/
        for(join_from = 0; join_from < disp_refr->inv_p; join_from++) {
            /*Handle only unjoined areas and ignore itself*/
            if(disp_refr->inv_area_joined[join_from] != 0 || join_in == join_from) {
                continue;
            }

            /*Check if the areas are on each other*/
            if(_ltd_area_is_on(&disp_refr->inv_areas[join_in], &disp_refr->inv_areas[join_from]) == false) {
                continue;
            }

            _ltd_area_join(&joined_area, &disp_refr->inv_areas[join_in], &disp_refr->inv_areas[join_from]);

            /*Join two area only if the joined area size is smaller*/
            if(ltd_area_get_size(&joined_area) < (ltd_area_get_size(&disp_refr->inv_areas[join_in]) +
                                                 ltd_area_get_size(&disp_refr->inv_areas[join_from]))) {
                ltd_area_copy(&disp_refr->inv_areas[join_in], &joined_area);

                /*Mark 'join_form' is joined into 'join_in'*/
                disp_refr->inv_area_joined[join_from] = 1;
            }
        }
    }
    ;
}

/**
 * Refresh the sync areas
 */
static void refr_sync_areas(void)
{
    /*Do not sync if not direct or double buffered*/
    if(disp_refr->render_mode != LTD_DISPLAY_RENDER_MODE_DIRECT) return;

    /*Do not sync if not double buffered*/
    if(!ltd_display_is_double_buffered(disp_refr)) return;

    /*Do not sync if no sync areas*/
    if(ltd_ll_is_empty(&disp_refr->sync_areas)) return;

    ;
    /*With double buffered direct mode synchronize the rendered areas to the other buffer*/
    /*We need to wait for ready here to not mess up the active screen*/
    wait_for_flushing(disp_refr);

    /*The buffers are already swapped.
     *So the active buffer is the off screen buffer where sinxos will render*/
    ltd_draw_buf_t * off_screen = disp_refr->buf_act;
    ltd_draw_buf_t * on_screen = disp_refr->buf_act == disp_refr->buf_1 ? disp_refr->buf_2 : disp_refr->buf_1;

    uint32_t hor_res = ltd_display_get_horizontal_resolution(disp_refr);
    uint32_t ver_res = ltd_display_get_vertical_resolution(disp_refr);

    /*Iterate through invalidated areas to see if sync area should be copied*/
    uint16_t i;
    int8_t j;
    ltd_area_t res[4] = {0};
    int8_t res_c;
    ltd_area_t * sync_area, * new_area, * next_area;
    for(i = 0; i < disp_refr->inv_p; i++) {
        /*Skip joined areas*/
        if(disp_refr->inv_area_joined[i]) continue;

        /*Iterate over sync areas*/
        sync_area = ltd_ll_get_head(&disp_refr->sync_areas);
        while(sync_area != NULL) {
            /*Get next sync area*/
            next_area = ltd_ll_get_next(&disp_refr->sync_areas, sync_area);

            /*Remove intersect of redraw area from sync area and get remaining areas*/
            res_c = _ltd_area_diff(res, sync_area, &disp_refr->inv_areas[i]);

            /*New sub areas created after removing intersect*/
            if(res_c != -1) {
                /*Replace old sync area with new areas*/
                for(j = 0; j < res_c; j++) {
                    new_area = ltd_ll_ins_prev(&disp_refr->sync_areas, sync_area);
                    *new_area = res[j];
                }
                ltd_ll_remove(&disp_refr->sync_areas, sync_area);
                free(sync_area);
            }

            /*Move on to next sync area*/
            sync_area = next_area;
        }
    }

    ltd_area_t disp_area = {0, 0, (int32_t)hor_res - 1, (int32_t)ver_res - 1};
    /*Copy sync areas (if any remaining)*/
    for(sync_area = ltd_ll_get_head(&disp_refr->sync_areas); sync_area != NULL;
        sync_area = ltd_ll_get_next(&disp_refr->sync_areas, sync_area)) {
        /**
         * @todo Resize SDL window will trigger crash because of sync_area is larger than disp_area
         */
        _ltd_area_intersect(sync_area, sync_area, &disp_area);
        ltd_draw_buf_copy(off_screen, sync_area, on_screen, sync_area);
    }

    /*Clear sync areas*/
    ltd_ll_clear(&disp_refr->sync_areas);
    ;
}

/**
 * Refresh the joined areas
 */
static void refr_invalid_areas(void)
{
    if(disp_refr->inv_p == 0) return;
    ;

    /*Find the last area which will be drawn*/
    int32_t i;
    int32_t last_i = 0;
    for(i = disp_refr->inv_p - 1; i >= 0; i--) {
        if(disp_refr->inv_area_joined[i] == 0) {
            last_i = i;
            break;
        }
    }

    /*Notify the display driven rendering has started*/
    ltd_display_send_event(disp_refr, GUI_EVENT_RENDER_START, NULL);

    disp_refr->last_area = 0;
    disp_refr->last_part = 0;
    disp_refr->rendering_in_progress = true;

    for(i = 0; i < (int32_t)disp_refr->inv_p; i++) {
        /*Refresh the unjoined areas*/
        if(disp_refr->inv_area_joined[i] == 0) {

            if(i == last_i) disp_refr->last_area = 1;
            disp_refr->last_part = 0;
            refr_area(&disp_refr->inv_areas[i]);
        }
    }

    disp_refr->rendering_in_progress = false;
    ;
}

/**
 * Reshape the draw buffer if required
 * @param layer  pointer to a layer which will be drawn
 */
static void layer_reshape_draw_buf(ltd_layer_t * layer)
{
    assert(ltd_draw_buf_reshape(
                  layer->draw_buf,
                  layer->color_format,
                  ltd_area_get_width(&layer->buf_area),
                  ltd_area_get_height(&layer->buf_area),
                  0)
              != NULL);
}

/**
 * Refresh an area if there is Virtual Display Buffer
 * @param area_p  pointer to an area to refresh
 */
static void refr_area(const ltd_area_t * area_p)
{
    ;
    ltd_layer_t * layer = disp_refr->layer_head;
    layer->draw_buf = disp_refr->buf_act;

    /*With full refresh just redraw directly into the buffer*/
    /*In direct mode draw directly on the absolute coordinates of the buffer*/
    if(disp_refr->render_mode != LTD_DISPLAY_RENDER_MODE_PARTIAL) {
        layer->buf_area.x1 = 0;
        layer->buf_area.y1 = 0;
        layer->buf_area.x2 = ltd_display_get_horizontal_resolution(disp_refr) - 1;
        layer->buf_area.y2 = ltd_display_get_vertical_resolution(disp_refr) - 1;
        layer_reshape_draw_buf(layer);
        ltd_area_t disp_area;
        ltd_area_set(&disp_area, 0, 0, ltd_display_get_horizontal_resolution(disp_refr) - 1,
                    ltd_display_get_vertical_resolution(disp_refr) - 1);

        if(disp_refr->render_mode == LTD_DISPLAY_RENDER_MODE_FULL) {
            disp_refr->last_part = 1;
            layer->_clip_area = disp_area;
            refr_area_part(layer);
        }
        else if(disp_refr->render_mode == LTD_DISPLAY_RENDER_MODE_DIRECT) {
            disp_refr->last_part = disp_refr->last_area;
            layer->_clip_area = *area_p;
            refr_area_part(layer);
        }
        ;
        return;
    }

    /*Normal refresh: draw the area in parts*/
    /*Calculate the max row num*/
    int32_t w = ltd_area_get_width(area_p);
    int32_t h = ltd_area_get_height(area_p);
    int32_t y2 = area_p->y2 >= ltd_display_get_vertical_resolution(disp_refr) ?
                 ltd_display_get_vertical_resolution(disp_refr) - 1 : area_p->y2;

    int32_t max_row = get_max_row(disp_refr, w, h);

    int32_t row;
    int32_t row_last = 0;
    ltd_area_t sub_area;
    for(row = area_p->y1; row + max_row - 1 <= y2; row += max_row) {
        /*Calc. the next y coordinates of draw_buf*/
        sub_area.x1 = area_p->x1;
        sub_area.x2 = area_p->x2;
        sub_area.y1 = row;
        sub_area.y2 = row + max_row - 1;
        layer->draw_buf = disp_refr->buf_act;
        layer->buf_area = sub_area;
        layer->_clip_area = sub_area;
        layer_reshape_draw_buf(layer);
        if(sub_area.y2 > y2) sub_area.y2 = y2;
        row_last = sub_area.y2;
        if(y2 == row_last) disp_refr->last_part = 1;
        refr_area_part(layer);
    }

    /*If the last y coordinates are not handled yet ...*/
    if(y2 != row_last) {
        /*Calc. the next y coordinates of draw_buf*/
        sub_area.x1 = area_p->x1;
        sub_area.x2 = area_p->x2;
        sub_area.y1 = row;
        sub_area.y2 = y2;
        layer->draw_buf = disp_refr->buf_act;
        layer->buf_area = sub_area;
        layer->_clip_area = sub_area;
        layer_reshape_draw_buf(layer);
        disp_refr->last_part = 1;
        refr_area_part(layer);
    }
    ;
}

static void refr_area_part(ltd_layer_t * layer)
{
    ;
    disp_refr->refreshed_area = layer->_clip_area;

    /* In single buffered mode wait here until the buffer is freed.
     * Else we would draw into the buffer while it's still being transferred to the display*/
    if(!ltd_display_is_double_buffered(disp_refr)) {
        wait_for_flushing(disp_refr);
    }
    /*If the screen is transparent initialize it when the flushing is ready*/
    if(ltd_color_format_has_alpha(disp_refr->color_format)) {
        ltd_draw_buf_clear(layer->draw_buf, &disp_refr->refreshed_area);
    }

    ltd_obj_t * top_act_scr = NULL;
    ltd_obj_t * top_prev_scr = NULL;

    /*Get the most top object which is not covered by others*/
    top_act_scr = ltd_refr_get_top_obj(&layer->_clip_area, ltd_display_get_screen_active(disp_refr));
    if(disp_refr->prev_scr) {
        top_prev_scr = ltd_refr_get_top_obj(&layer->_clip_area, disp_refr->prev_scr);
    }

    /*Draw a bottom layer background if there is no top object*/
    if(top_act_scr == NULL && top_prev_scr == NULL) {
        refr_obj_and_children(layer, ltd_display_get_layer_bottom(disp_refr));
    }

    if(disp_refr->draw_prev_over_act) {
        if(top_act_scr == NULL) top_act_scr = disp_refr->act_scr;
        refr_obj_and_children(layer, top_act_scr);

        /*Refresh the previous screen if any*/
        if(disp_refr->prev_scr) {
            if(top_prev_scr == NULL) top_prev_scr = disp_refr->prev_scr;
            refr_obj_and_children(layer, top_prev_scr);
        }
    }
    else {
        /*Refresh the previous screen if any*/
        if(disp_refr->prev_scr) {
            if(top_prev_scr == NULL) top_prev_scr = disp_refr->prev_scr;
            refr_obj_and_children(layer, top_prev_scr);
        }

        if(top_act_scr == NULL) top_act_scr = disp_refr->act_scr;
        refr_obj_and_children(layer, top_act_scr);
    }

    /*Also refresh top and sys layer unconditionally*/
    refr_obj_and_children(layer, ltd_display_get_layer_top(disp_refr));
    refr_obj_and_children(layer, ltd_display_get_layer_sys(disp_refr));

    draw_buf_flush(disp_refr);
    ;
}

/**
 * Search the most top object which fully covers an area
 * @param area_p pointer to an area
 * @param obj the first object to start the searching (typically a screen)
 * @return
 */
static ltd_obj_t * ltd_refr_get_top_obj(const ltd_area_t * area_p, ltd_obj_t * obj)
{
    ltd_obj_t * found_p = NULL;

    if(_ltd_area_is_in(area_p, &obj->coords, 0) == false) return NULL;
    if(ltd_obj_has_flag(obj, LTD_OBJ_FLAG_HIDDEN)) return NULL;
    if(_ltd_obj_get_layer_type(obj) != LTD_LAYER_TYPE_NONE) return NULL;

    /*If this object is fully cover the draw area then check the children too*/
    ltd_cover_check_info_t info;
    info.res = LTD_COVER_RES_COVER;
    info.area = area_p;
    ltd_obj_send_event(obj, GUI_EVENT_COVER_CHECK, &info);
    if(info.res == LTD_COVER_RES_MASKED) return NULL;

    int32_t i;
    int32_t child_cnt = ltd_obj_get_child_count(obj);
    for(i = child_cnt - 1; i >= 0; i--) {
        ltd_obj_t * child = obj->spec_attr->children[i];
        found_p = ltd_refr_get_top_obj(area_p, child);

        /*If a children is ok then break*/
        if(found_p != NULL) {
            break;
        }
    }

    /*If no better children use this object*/
    if(found_p == NULL && info.res == LTD_COVER_RES_COVER) {
        found_p = obj;
    }

    return found_p;
}

/**
 * Make the refreshing from an object. Draw all its children and the youngers too.
 * @param top_p pointer to an objects. Start the drawing from it.
 * @param mask_p pointer to an area, the objects will be drawn only here
 */
static void refr_obj_and_children(ltd_layer_t * layer, ltd_obj_t * top_obj)
{
    /*Normally always will be a top_obj (at least the screen)
     *but in special cases (e.g. if the screen has alpha) it won't.
     *In this case use the screen directly*/
    if(top_obj == NULL) top_obj = ltd_display_get_screen_active(disp_refr);
    if(top_obj == NULL) return;  /*Shouldn't happen*/

    ;
    /*Refresh the top object and its children*/
    refr_obj(layer, top_obj);

    /*Draw the 'younger' sibling objects because they can be on top_obj*/
    ltd_obj_t * parent;
    ltd_obj_t * border_p = top_obj;

    parent = ltd_obj_get_parent(top_obj);

    /*Do until not reach the screen*/
    while(parent != NULL) {
        bool go = false;
        uint32_t i;
        uint32_t child_cnt = ltd_obj_get_child_count(parent);
        for(i = 0; i < child_cnt; i++) {
            ltd_obj_t * child = parent->spec_attr->children[i];
            if(!go) {
                if(child == border_p) go = true;
            }
            else {
                /*Refresh the objects*/
                refr_obj(layer, child);
            }
        }

        /*Call the post draw draw function of the parents of the to object*/
        ltd_obj_send_event(parent, GUI_EVENT_DRAW_POST_BEGIN, (void *)layer);
        ltd_obj_send_event(parent, GUI_EVENT_DRAW_POST, (void *)layer);
        ltd_obj_send_event(parent, GUI_EVENT_DRAW_POST_END, (void *)layer);

        /*The new border will be the last parents,
         *so the 'younger' brothers of parent will be refreshed*/
        border_p = parent;
        /*Go a level deeper*/
        parent = ltd_obj_get_parent(parent);
    }
    ;
}

static bool layer_get_area(ltd_layer_t * layer, ltd_obj_t * obj, ltd_layer_type_t layer_type, ltd_area_t * layer_area_out)
{
    int32_t ext_draw_size = _ltd_obj_get_ext_draw_size(obj);
    ltd_area_t obj_coords_ext;
    ltd_obj_get_coords(obj, &obj_coords_ext);
    ltd_area_increase(&obj_coords_ext, ext_draw_size, ext_draw_size);

    if(layer_type == LTD_LAYER_TYPE_TRANSFORM) {
        /*Get the transformed area and clip it to the current clip area.
         *This area needs to be updated on the screen.*/
        ltd_area_t clip_coords_for_obj;
        ltd_area_t tranf_coords = obj_coords_ext;
        ltd_obj_get_transformed_area(obj, &tranf_coords, false, false);
        if(!_ltd_area_intersect(&clip_coords_for_obj, &layer->_clip_area, &tranf_coords)) {
            return false;
        }

        /*Transform back (inverse) the transformed area.
         *It will tell which area of the non-transformed widget needs to be redrawn
         *in order to cover transformed area after transformation.*/
        ltd_area_t inverse_clip_coords_for_obj = clip_coords_for_obj;
        ltd_obj_get_transformed_area(obj, &inverse_clip_coords_for_obj, false, true);
        if(!_ltd_area_intersect(&inverse_clip_coords_for_obj, &inverse_clip_coords_for_obj, &obj_coords_ext)) {
            return false;
        }

        *layer_area_out = inverse_clip_coords_for_obj;
        ltd_area_increase(layer_area_out, 5, 5); /*To avoid rounding error*/
    }
    else if(layer_type == LTD_LAYER_TYPE_SIMPLE) {
        ltd_area_t clip_coords_for_obj;
        if(!_ltd_area_intersect(&clip_coords_for_obj, &layer->_clip_area, &obj_coords_ext)) {
            return false;
        }
        *layer_area_out = clip_coords_for_obj;
    }
    else {
        LTD_LOG_WARN("Unhandled layer type");
        return false;
    }

    return true;
}

static bool alpha_test_area_on_obj(ltd_obj_t * obj, const ltd_area_t * area)
{
    /*Test for alpha by assuming there is no alpha. If it fails, fall back to rendering with alpha*/
    /*If the layer area is not fully on the object, it can't fully cover it*/
    if(!_ltd_area_is_on(area, &obj->coords)) return true;

    ltd_cover_check_info_t info;
    info.res = LTD_COVER_RES_COVER;
    info.area = area;
    ltd_obj_send_event(obj, GUI_EVENT_COVER_CHECK, &info);
    if(info.res == LTD_COVER_RES_COVER) return false;
    else return true;
}

void refr_obj(ltd_layer_t * layer, ltd_obj_t * obj)
{
    if(ltd_obj_has_flag(obj, LTD_OBJ_FLAG_HIDDEN)) return;

    ltd_layer_type_t layer_type = _ltd_obj_get_layer_type(obj);
    if(layer_type == LTD_LAYER_TYPE_NONE) {
        ltd_obj_redraw(layer, obj);
    }
    else {
        ltd_opa_t opa = ltd_obj_get_style_opa_layered(obj, 0);
        if(opa < LTD_OPA_MIN) return;

        ltd_area_t layer_area_full;
        bool res = layer_get_area(layer, obj, layer_type, &layer_area_full);
        if(res != true) return;

        /*Simple layers can be subdivied into smaller layers*/
        uint32_t max_rgb_row_height = ltd_area_get_height(&layer_area_full);
        uint32_t max_argb_row_height = ltd_area_get_height(&layer_area_full);
        if(layer_type == LTD_LAYER_TYPE_SIMPLE) {
            int32_t w = ltd_area_get_width(&layer_area_full);
            uint8_t px_size = ltd_color_format_get_size(disp_refr->color_format);
            max_rgb_row_height = CONFIG_SW_LAYER_SIMPLE_BUF_SIZE / w / px_size;
            max_argb_row_height = CONFIG_SW_LAYER_SIMPLE_BUF_SIZE / w / sizeof(ltd_color32_t);
        }

        ltd_area_t layer_area_act;
        layer_area_act.x1 = layer_area_full.x1;
        layer_area_act.x2 = layer_area_full.x2;
        layer_area_act.y1 = layer_area_full.y1;
        layer_area_act.y2 = layer_area_full.y1;

        while(layer_area_act.y2 < layer_area_full.y2) {
            /* Test with an RGB layer size (which is larger than the ARGB layer size)
             * If it really doesn't need alpha use it. Else switch to the ARGB size*/
            layer_area_act.y2 = layer_area_act.y1 + max_rgb_row_height - 1;
            if(layer_area_act.y2 > layer_area_full.y2) layer_area_act.y2 = layer_area_full.y2;
            bool area_need_alpha = alpha_test_area_on_obj(obj, &layer_area_act);
            if(area_need_alpha) {
                layer_area_act.y2 = layer_area_act.y1 + max_argb_row_height - 1;
                if(layer_area_act.y2 > layer_area_full.y2) layer_area_act.y2 = layer_area_full.y2;
            }

            ltd_layer_t * new_layer = ltd_draw_layer_create(layer, area_need_alpha ? LTD_COLOR_FORMAT_ARGB8888 : LTD_COLOR_FORMAT_NATIVE, &layer_area_act);
            ltd_obj_redraw(new_layer, obj);

            ltd_draw_image_dsc_t layer_draw_dsc;
            ltd_draw_image_dsc_init(&layer_draw_dsc);
            layer_draw_dsc.pivot.x = obj->coords.x1 + ltd_obj_get_style_transform_pivot_x(obj, 0) - new_layer->buf_area.x1;
            layer_draw_dsc.pivot.y = obj->coords.y1 + ltd_obj_get_style_transform_pivot_y(obj, 0) - new_layer->buf_area.y1;

            layer_draw_dsc.opa = opa;
            layer_draw_dsc.rotation = ltd_obj_get_style_transform_rotation(obj, 0);
            while(layer_draw_dsc.rotation > 3600) layer_draw_dsc.rotation -= 3600;
            while(layer_draw_dsc.rotation < 0) layer_draw_dsc.rotation += 3600;
            layer_draw_dsc.scale_x = ltd_obj_get_style_transform_scale_x(obj, 0);
            layer_draw_dsc.scale_y = ltd_obj_get_style_transform_scale_y(obj, 0);
            layer_draw_dsc.skew_x = ltd_obj_get_style_transform_skew_x(obj, 0);
            layer_draw_dsc.skew_y = ltd_obj_get_style_transform_skew_y(obj, 0);
            layer_draw_dsc.blend_mode = ltd_obj_get_style_blend_mode(obj, 0);
            layer_draw_dsc.antialias = disp_refr->antialiasing;
            layer_draw_dsc.src = new_layer;

            ltd_draw_layer(layer, &layer_draw_dsc, &layer_area_act);

            layer_area_act.y1 = layer_area_act.y2 + 1;
        }
    }
}

static uint32_t get_max_row(ltd_display_t * disp, int32_t area_w, int32_t area_h)
{
    bool has_alpha = ltd_color_format_has_alpha(disp->color_format);
    uint32_t px_size_disp =  ltd_color_format_get_size(disp->color_format);
    uint8_t px_size_render = has_alpha ? sizeof(ltd_color32_t) : px_size_disp;
    int32_t max_row = (uint32_t)disp->buf_act->data_size / MAX2(px_size_render, px_size_disp) / area_w;

    if(max_row > area_h) max_row = area_h;

    /*Round down the lines of draw_buf if rounding is added*/
    ltd_area_t tmp;
    tmp.x1 = 0;
    tmp.x2 = 0;
    tmp.y1 = 0;

    int32_t h_tmp = max_row;
    do {
        tmp.y2 = h_tmp - 1;
        ltd_display_send_event(disp_refr, GUI_EVENT_INVALIDATE_AREA, &tmp);

        /*If this height fits into `max_row` then fine*/
        if(ltd_area_get_height(&tmp) <= max_row) break;

        /*Decrement the height of the area until it fits into `max_row` after rounding*/
        h_tmp--;
    } while(h_tmp > 0);

    if(h_tmp <= 0) {
        LTD_LOG_WARN("Can't set draw_buf height using the round function. (Wrong round_cb or too "
                    "small draw_buf)");
        return 0;
    }
    else {
        max_row = tmp.y2 + 1;
    }

    return max_row;
}

/**
 * Flush the content of the draw buffer
 */
static void draw_buf_flush(ltd_display_t * disp)
{
    /*Flush the rendered content to the display*/
    ltd_layer_t * layer = disp->layer_head;

    while(layer->draw_task_head) {
        ltd_draw_dispatch_wait_for_request();
        ltd_draw_dispatch();
    }

    /* In double buffered mode wait until the other buffer is freed
     * and driver is ready to receive the new buffer.
     * If we need to wait here it means that the content of one buffer is being sent to display
     * and other buffer already contains the new rendered image. */
    if(ltd_display_is_double_buffered(disp)) {
        wait_for_flushing(disp_refr);
    }

    disp->flushing = 1;

    if(disp->last_area && disp->last_part) disp->flushing_last = 1;
    else disp->flushing_last = 0;

    bool flushing_last = disp->flushing_last;

    if(disp->flush_cb) {
        call_flush_cb(disp, &disp->refreshed_area, layer->draw_buf->data);
    }
    /*If there are 2 buffers swap them. With direct mode swap only on the last area*/
    if(ltd_display_is_double_buffered(disp) && (disp->render_mode != LTD_DISPLAY_RENDER_MODE_DIRECT || flushing_last)) {
        if(disp->buf_act == disp->buf_1) {
            disp->buf_act = disp->buf_2;
        }
        else {
            disp->buf_act = disp->buf_1;
        }
    }
}

static void call_flush_cb(ltd_display_t * disp, const ltd_area_t * area, uint8_t * px_map)
{
    ;
    LTD_TRACE_REFR("Calling flush_cb on (%d;%d)(%d;%d) area with %p image pointer",
                  (int)area->x1, (int)area->y1, (int)area->x2, (int)area->y2, (void *)px_map);

    ltd_area_t offset_area = {
        .x1 = area->x1 + disp->offset_x,
        .y1 = area->y1 + disp->offset_y,
        .x2 = area->x2 + disp->offset_x,
        .y2 = area->y2 + disp->offset_y
    };

    ltd_display_send_event(disp, GUI_EVENT_FLUSH_START, &offset_area);
    disp->flush_cb(disp, &offset_area, px_map);
    ltd_display_send_event(disp, GUI_EVENT_FLUSH_FINISH, &offset_area);

    ;
}

static void wait_for_flushing(ltd_display_t * disp)
{
    ;
    LTD_LOG_TRACE("begin");

    if(disp->flush_wait_cb) {
        disp->flush_wait_cb(disp);
    }
    else {
        while(disp->flushing);
    }
    disp->flushing_last = 0;

    LTD_LOG_TRACE("end");
    ;
}
