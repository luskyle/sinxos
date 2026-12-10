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

#include "sinxos/gui/core/ltd-display.h"
#include "sinxos/gui/core/ltd-gui-refresh.h"
#include "sinxos/gui/ltd-gui-global.h"
#include "sinxos/gui/core/ltd-display-private.h"
#include "sinxos/gui/styles/ltd-theme.h"
#include "sinxos/math/math.h"
#include "sinxos/string.h"


#ifdef CONFIG_USE_SW
    #include "sinxos/gui/core/draw/sw/ltd-draw-sw.h"
#endif


#define disp_def LTD_GLOBAL_DEFAULT()->disp_default
#define disp_ll_p &(LTD_GLOBAL_DEFAULT()->disp_ll)


static ltd_obj_tree_walk_res_t invalidate_layout_cb(ltd_obj_t * obj, void * user_data);
static void update_resolution(ltd_display_t * disp);
static void scr_load_internal(ltd_obj_t * scr);
static void scr_load_anim_start(ltd_anim_t * a);
static void opa_scale_anim(void * obj, int32_t v);
static void set_x_anim(void * obj, int32_t v);
static void set_y_anim(void * obj, int32_t v);
static void scr_anim_completed(ltd_anim_t * a);
static bool is_out_anim(ltd_screen_load_anim_t a);
static void disp_event_cb(ltd_event_t * e);

/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

ltd_display_t * ltd_display_create(int32_t hor_res, int32_t ver_res)
{
    ltd_display_t * disp = ltd_ll_ins_head(disp_ll_p);
    assert(disp);
    if(!disp) return NULL;

    memset(disp, 0, sizeof(ltd_display_t));

    disp->hor_res          = hor_res;
    disp->ver_res          = ver_res;
    disp->physical_hor_res = -1;
    disp->physical_ver_res = -1;
    disp->offset_x         = 0;
    disp->offset_y         = 0;
    disp->antialiasing     = CONFIG_COLOR_DEPTH > 8 ? 1 : 0;
    disp->dpi              = CONFIG_DPI;
    disp->color_format = LTD_COLOR_FORMAT_NATIVE;

    disp->layer_head = calloc(1, sizeof(ltd_layer_t));
    assert(disp->layer_head);
    if(disp->layer_head == NULL) return NULL;

    if(disp->layer_init) disp->layer_init(disp, disp->layer_head);
    disp->layer_head->buf_area.x1 = 0;
    disp->layer_head->buf_area.y1 = 0;
    disp->layer_head->buf_area.x2 = hor_res - 1;
    disp->layer_head->buf_area.y2 = ver_res - 1;
    disp->layer_head->color_format = disp->color_format;

    disp->inv_en_cnt = 1;

    ltd_ll_init(&disp->sync_areas, sizeof(ltd_area_t));

    ltd_display_t * disp_def_tmp = disp_def;
    disp_def                 = disp; /*Temporarily change the default screen to create the default screens on the
                                        new display*/
    /*Create a refresh timer*/
    disp->refr_timer = ltd_timer_create(ltd_display_refresh_timer, CONFIG_REFRESH_PERIOD, disp);
    assert(disp->refr_timer);
    if(disp->refr_timer == NULL) {
        free(disp);
        return NULL;
    }

    if(ltd_theme_default_is_inited() == false) {
        disp->theme = ltd_theme_default_init(disp, ltd_palette_main(LTD_PALETTE_BLUE), ltd_palette_main(LTD_PALETTE_RED), 1, CONFIG_FONT_DEFAULT);
    }
    else {
        disp->theme = ltd_theme_default_get();
    }

    disp->bottom_layer = ltd_obj_create(NULL); /*Create bottom layer on the display*/
    disp->act_scr   = ltd_obj_create(NULL); /*Create a default screen on the display*/
    disp->top_layer = ltd_obj_create(NULL); /*Create top layer on the display*/
    disp->sys_layer = ltd_obj_create(NULL); /*Create sys layer on the display*/
    ltd_obj_remove_style_all(disp->bottom_layer);
    ltd_obj_remove_style_all(disp->top_layer);
    ltd_obj_remove_style_all(disp->sys_layer);
    ltd_obj_remove_flag(disp->top_layer, LTD_OBJ_FLAG_CLICKABLE);
    ltd_obj_remove_flag(disp->sys_layer, LTD_OBJ_FLAG_CLICKABLE);

    ltd_obj_set_scrollbar_mode(disp->bottom_layer, LTD_SCROLLBAR_MODE_OFF);
    ltd_obj_set_scrollbar_mode(disp->top_layer, LTD_SCROLLBAR_MODE_OFF);
    ltd_obj_set_scrollbar_mode(disp->sys_layer, LTD_SCROLLBAR_MODE_OFF);

    ltd_obj_invalidate(disp->act_scr);

    disp_def = disp_def_tmp; /*Revert the default display*/
    if(disp_def == NULL) disp_def = disp; /*Initialize the default display*/

    ltd_display_add_event_cb(disp, disp_event_cb, GUI_EVENT_REFR_REQUEST, NULL);

    ltd_timer_ready(disp->refr_timer); /*Be sure the screen will be refreshed immediately on start up*/

    return disp;
}

void ltd_display_delete(ltd_display_t * disp)
{
    bool was_default = false;
    if(disp == ltd_display_get_default()) was_default = true;

    ltd_display_send_event(disp, GUI_EVENT_DELETE, NULL);
    ltd_event_remove_all(&(disp->event_list));

    /*Detach the input devices*/
    ltd_indev_t * indev;
    indev = ltd_indev_get_next(NULL);
    while(indev) {
        if(ltd_indev_get_display(indev) == disp) {
            ltd_indev_set_display(indev, NULL);
        }
        indev = ltd_indev_get_next(indev);
    }

    /* Delete screen and other obj */
    if(disp->sys_layer) {
        ltd_obj_delete(disp->sys_layer);
        disp->sys_layer = NULL;
    }
    if(disp->top_layer) {
        ltd_obj_delete(disp->top_layer);
        disp->top_layer = NULL;
    }

    if(disp->bottom_layer) {
        ltd_obj_delete(disp->bottom_layer);
        disp->bottom_layer = NULL;
    }

    disp->act_scr = NULL;

    while(disp->screen_cnt != 0) {
        /*Delete the screenst*/
        ltd_obj_delete(disp->screens[0]);
    }

    ltd_ll_clear(&disp->sync_areas);
    ltd_ll_remove(disp_ll_p, disp);
    if(disp->refr_timer) ltd_timer_delete(disp->refr_timer);

    if(disp->layer_deinit) disp->layer_deinit(disp, disp->layer_head);
    free(disp->layer_head);

    free(disp);

    if(was_default) ltd_display_set_default(ltd_ll_get_head(disp_ll_p));
}

void ltd_display_set_default(ltd_display_t * disp)
{
    disp_def = disp;
}

ltd_display_t * ltd_display_get_default(void)
{
    return disp_def;
}

ltd_display_t * ltd_display_get_next(ltd_display_t * disp)
{
    if(disp == NULL)
        return ltd_ll_get_head(disp_ll_p);
    else
        return ltd_ll_get_next(disp_ll_p, disp);
}

/*---------------------
 * RESOLUTION
 *--------------------*/

void ltd_display_set_resolution(ltd_display_t * disp, int32_t hor_res, int32_t ver_res)
{
    if(disp == NULL) disp = ltd_display_get_default();
    if(disp == NULL) return;

    if(disp->hor_res == hor_res && disp->ver_res == ver_res) return;

    disp->hor_res = hor_res;
    disp->ver_res = ver_res;

    update_resolution(disp);
}

void ltd_display_set_physical_resolution(ltd_display_t * disp, int32_t hor_res, int32_t ver_res)
{
    if(disp == NULL) disp = ltd_display_get_default();
    if(disp == NULL) return;

    disp->physical_hor_res = hor_res;
    disp->physical_ver_res = ver_res;

    ltd_obj_invalidate(disp->sys_layer);

}

void ltd_display_set_offset(ltd_display_t * disp, int32_t x, int32_t y)
{
    if(disp == NULL) disp = ltd_display_get_default();
    if(disp == NULL) return;

    disp->offset_x = x;
    disp->offset_y = y;

    ltd_obj_invalidate(disp->sys_layer);

}

void ltd_display_set_dpi(ltd_display_t * disp, int32_t dpi)
{
    if(disp == NULL) disp = ltd_display_get_default();
    if(disp == NULL) return;

    disp->dpi = dpi;
}

int32_t ltd_display_get_horizontal_resolution(const ltd_display_t * disp)
{
    if(disp == NULL) disp = ltd_display_get_default();

    if(disp == NULL) {
        return 0;
    }
    else {
        switch(disp->rotation) {
            case LTD_DISPLAY_ROTATION_90:
            case LTD_DISPLAY_ROTATION_270:
                return disp->ver_res;
            default:
                return disp->hor_res;
        }
    }
}

int32_t ltd_display_get_vertical_resolution(const ltd_display_t * disp)
{
    if(disp == NULL) disp = ltd_display_get_default();

    if(disp == NULL) {
        return 0;
    }
    else {
        switch(disp->rotation) {
            case LTD_DISPLAY_ROTATION_90:
            case LTD_DISPLAY_ROTATION_270:
                return disp->hor_res;
            default:
                return disp->ver_res;
        }
    }
}

int32_t ltd_display_get_physical_horizontal_resolution(const ltd_display_t * disp)
{
    if(disp == NULL) disp = ltd_display_get_default();

    if(disp == NULL) {
        return 0;
    }
    else {
        switch(disp->rotation) {
            case LTD_DISPLAY_ROTATION_90:
            case LTD_DISPLAY_ROTATION_270:
                return disp->physical_ver_res > 0 ? disp->physical_ver_res : disp->ver_res;
            default:
                return disp->physical_hor_res > 0 ? disp->physical_hor_res : disp->hor_res;
        }
    }
}

int32_t ltd_display_get_physical_vertical_resolution(const ltd_display_t * disp)
{
    if(disp == NULL) disp = ltd_display_get_default();

    if(disp == NULL) {
        return 0;
    }
    else {
        switch(disp->rotation) {
            case LTD_DISPLAY_ROTATION_90:
            case LTD_DISPLAY_ROTATION_270:
                return disp->physical_hor_res > 0 ? disp->physical_hor_res : disp->hor_res;
            default:
                return disp->physical_ver_res > 0 ? disp->physical_ver_res : disp->ver_res;
        }
    }
}

int32_t ltd_display_get_offset_x(const ltd_display_t * disp)
{
    if(disp == NULL) disp = ltd_display_get_default();

    if(disp == NULL) {
        return 0;
    }
    else {
        switch(disp->rotation) {
            case LTD_DISPLAY_ROTATION_90:
                return disp->offset_y;
            case LTD_DISPLAY_ROTATION_180:
                return ltd_display_get_physical_horizontal_resolution(disp) - disp->offset_x;
            case LTD_DISPLAY_ROTATION_270:
                return ltd_display_get_physical_horizontal_resolution(disp) - disp->offset_y;
            default:
                return disp->offset_x;
        }
    }
}

int32_t ltd_display_get_offset_y(const ltd_display_t * disp)
{
    if(disp == NULL) disp = ltd_display_get_default();

    if(disp == NULL) {
        return 0;
    }
    else {
        switch(disp->rotation) {
            case LTD_DISPLAY_ROTATION_90:
                return disp->offset_x;
            case LTD_DISPLAY_ROTATION_180:
                return ltd_display_get_physical_vertical_resolution(disp) - disp->offset_y;
            case LTD_DISPLAY_ROTATION_270:
                return ltd_display_get_physical_vertical_resolution(disp) - disp->offset_x;
            default:
                return disp->offset_y;
        }
    }
}

int32_t ltd_display_get_dpi(const ltd_display_t * disp)
{
    if(disp == NULL) disp = ltd_display_get_default();
    if(disp == NULL) return CONFIG_DPI;  /*Do not return 0 because it might be a divider*/
    return disp->dpi;
}

/*---------------------
 * BUFFERING
 *--------------------*/

void ltd_display_set_draw_buffers(ltd_display_t * disp, ltd_draw_buf_t * buf1, ltd_draw_buf_t * buf2)
{
    if(disp == NULL) disp = ltd_display_get_default();
    if(disp == NULL) return;

    disp->buf_1 = buf1;
    disp->buf_2 = buf2;
    disp->buf_act = disp->buf_1;
}

void ltd_display_set_buffers(ltd_display_t * disp, void * buf1, void * buf2, uint32_t buf_size,
                            ltd_display_render_mode_t render_mode)
{
    assert(buf1 != NULL);

    ltd_color_format_t cf = ltd_display_get_color_format(disp);
    uint32_t w = ltd_display_get_horizontal_resolution(disp);
    uint32_t h = ltd_display_get_vertical_resolution(disp);

    assert(w != 0 && h != 0);

    uint32_t stride = ltd_draw_buf_width_to_stride(w, cf);
    if(render_mode == LTD_DISPLAY_RENDER_MODE_PARTIAL) {
        /* for partial mode, we calculate the height based on the buf_size and stride */
        h = buf_size / stride;
        assert(h != 0);
    }
    else {
        assert(stride * h <= buf_size);
    }

    ltd_draw_buf_init(&disp->_static_buf1, w, h, cf, stride, buf1, buf_size);
    ltd_draw_buf_init(&disp->_static_buf2, w, h, cf, stride, buf2, buf_size);
    ltd_display_set_draw_buffers(disp, &disp->_static_buf1, buf2 ? &disp->_static_buf2 : NULL);
    ltd_display_set_render_mode(disp, render_mode);
}

void ltd_display_set_render_mode(ltd_display_t * disp, ltd_display_render_mode_t render_mode)
{
    if(disp == NULL) disp = ltd_display_get_default();
    if(disp == NULL) return;
    disp->render_mode = render_mode;
}

void ltd_display_set_flush_cb(ltd_display_t * disp, ltd_display_flush_cb_t flush_cb)
{
    if(disp == NULL) disp = ltd_display_get_default();
    if(disp == NULL) return;

    disp->flush_cb = flush_cb;
}

void ltd_display_set_flush_wait_cb(ltd_display_t * disp, ltd_display_flush_wait_cb_t wait_cb)
{
    if(disp == NULL) disp = ltd_display_get_default();
    if(disp == NULL) return;

    disp->flush_wait_cb = wait_cb;
}

void ltd_display_set_color_format(ltd_display_t * disp, ltd_color_format_t color_format)
{
    if(disp == NULL) disp = ltd_display_get_default();
    if(disp == NULL) return;

    disp->color_format = color_format;
    disp->layer_head->color_format = color_format;

    ltd_display_send_event(disp, GUI_EVENT_COLOR_FORMAT_CHANGED, NULL);
}

ltd_color_format_t ltd_display_get_color_format(ltd_display_t * disp)
{
    if(disp == NULL) disp = ltd_display_get_default();
    if(disp == NULL) return LTD_COLOR_FORMAT_UNKNOWN;

    return disp->color_format;
}

void ltd_display_set_antialiasing(ltd_display_t * disp, bool en)
{
    if(disp == NULL) disp = ltd_display_get_default();
    if(disp == NULL) return;

    disp->antialiasing = en;
}

bool ltd_display_get_antialiasing(ltd_display_t * disp)
{
    if(disp == NULL) disp = ltd_display_get_default();
    if(disp == NULL) return false;

    return disp->antialiasing;
}

void ltd_display_flush_ready(ltd_display_t * disp)
{
    disp->flushing = 0;
}

bool ltd_display_flush_is_last(ltd_display_t * disp)
{
    return disp->flushing_last;
}

bool ltd_display_is_double_buffered(ltd_display_t * disp)
{
    return disp->buf_2 != NULL;
}

/*---------------------
  * SCREENS
  *--------------------*/

ltd_obj_t * ltd_display_get_screen_active(ltd_display_t * disp)
{
    if(!disp) disp = ltd_display_get_default();
    if(!disp) {
        LTD_LOG_WARN("no display registered to get its active screen");
        return NULL;
    }

    return disp->act_scr;
}

ltd_obj_t * ltd_display_get_screen_prev(ltd_display_t * disp)
{
    if(!disp) disp = ltd_display_get_default();
    if(!disp) {
        LTD_LOG_WARN("no display registered to get its previous screen");
        return NULL;
    }

    return disp->prev_scr;
}

ltd_obj_t * ltd_display_get_layer_top(ltd_display_t * disp)
{
    if(!disp) disp = ltd_display_get_default();
    if(!disp) {
        LTD_LOG_WARN("ltd_layer_top: no display registered to get its top layer");
        return NULL;
    }

    return disp->top_layer;
}

ltd_obj_t * ltd_display_get_layer_sys(ltd_display_t * disp)
{
    if(!disp) disp = ltd_display_get_default();
    if(!disp) {
        LTD_LOG_WARN("ltd_layer_sys: no display registered to get its sys. layer");
        return NULL;
    }

    return disp->sys_layer;
}

ltd_obj_t * ltd_display_get_layer_bottom(ltd_display_t * disp)
{
    if(!disp) disp = ltd_display_get_default();
    if(!disp) {
        LTD_LOG_WARN("ltd_layer_bottom: no display registered to get its bottom layer");
        return NULL;
    }

    return disp->bottom_layer;
}

void ltd_screen_load(struct _ltd_obj_t * scr)
{
    ltd_screen_load_anim(scr, LTD_SCR_LOAD_ANIM_NONE, 0, 0, false);
}

void ltd_screen_load_anim(ltd_obj_t * new_scr, ltd_screen_load_anim_t anim_type, uint32_t time, uint32_t delay,
                         bool auto_del)
{
    ltd_display_t * d = ltd_obj_get_display(new_scr);
    ltd_obj_t * act_scr = ltd_screen_active();

    if(act_scr == new_scr || d->scr_to_load == new_scr) {
        return;
    }

    /*If another screen load animation is in progress
     *make target screen loaded immediately. */
    if(d->scr_to_load && act_scr != d->scr_to_load) {
        ltd_anim_delete(d->scr_to_load, NULL);
        ltd_obj_set_pos(d->scr_to_load, 0, 0);
        ltd_obj_remove_local_style_prop(d->scr_to_load, LTD_STYLE_OPA, 0);

        if(d->del_prev) {
            ltd_obj_delete(act_scr);
        }
        act_scr = ltd_screen_active(); /*Active screen changed.*/

        scr_load_internal(d->scr_to_load);
    }

    d->scr_to_load = new_scr;

    if(d->prev_scr && d->del_prev) {
        ltd_obj_delete(d->prev_scr);
        d->prev_scr = NULL;
    }

    d->draw_prev_over_act = is_out_anim(anim_type);
    d->del_prev = auto_del;

    /*Be sure there is no other animation on the screens*/
    ltd_anim_delete(new_scr, NULL);
    if(act_scr) ltd_anim_delete(act_scr, NULL);

    /*Be sure both screens are in a normal position*/
    ltd_obj_set_pos(new_scr, 0, 0);
    if(act_scr) ltd_obj_set_pos(act_scr, 0, 0);
    ltd_obj_remove_local_style_prop(new_scr, LTD_STYLE_OPA, 0);
    if(act_scr) ltd_obj_remove_local_style_prop(act_scr, LTD_STYLE_OPA, 0);

    /*Shortcut for immediate load*/
    if(time == 0 && delay == 0) {
        scr_load_internal(new_scr);
        if(auto_del && act_scr) ltd_obj_delete(act_scr);
        return;
    }

    ltd_anim_t a_new;
    ltd_anim_init(&a_new);
    ltd_anim_set_var(&a_new, new_scr);
    ltd_anim_set_start_cb(&a_new, scr_load_anim_start);
    ltd_anim_set_completed_cb(&a_new, scr_anim_completed);
    ltd_anim_set_duration(&a_new, time);
    ltd_anim_set_delay(&a_new, delay);

    ltd_anim_t a_old;
    ltd_anim_init(&a_old);
    ltd_anim_set_var(&a_old, act_scr);
    ltd_anim_set_duration(&a_old, time);
    ltd_anim_set_delay(&a_old, delay);

    switch(anim_type) {
        case LTD_SCR_LOAD_ANIM_NONE:
            /*Create a dummy animation to apply the delay*/
            ltd_anim_set_exec_cb(&a_new, set_x_anim);
            ltd_anim_set_values(&a_new, 0, 0);
            break;
        case LTD_SCR_LOAD_ANIM_OVER_LEFT:
            ltd_anim_set_exec_cb(&a_new, set_x_anim);
            ltd_anim_set_values(&a_new, ltd_display_get_horizontal_resolution(d), 0);
            break;
        case LTD_SCR_LOAD_ANIM_OVER_RIGHT:
            ltd_anim_set_exec_cb(&a_new, set_x_anim);
            ltd_anim_set_values(&a_new, -ltd_display_get_horizontal_resolution(d), 0);
            break;
        case LTD_SCR_LOAD_ANIM_OVER_TOP:
            ltd_anim_set_exec_cb(&a_new, set_y_anim);
            ltd_anim_set_values(&a_new, ltd_display_get_vertical_resolution(d), 0);
            break;
        case LTD_SCR_LOAD_ANIM_OVER_BOTTOM:
            ltd_anim_set_exec_cb(&a_new, set_y_anim);
            ltd_anim_set_values(&a_new, -ltd_display_get_vertical_resolution(d), 0);
            break;
        case LTD_SCR_LOAD_ANIM_MOVE_LEFT:
            ltd_anim_set_exec_cb(&a_new, set_x_anim);
            ltd_anim_set_values(&a_new, ltd_display_get_horizontal_resolution(d), 0);

            ltd_anim_set_exec_cb(&a_old, set_x_anim);
            ltd_anim_set_values(&a_old, 0, -ltd_display_get_horizontal_resolution(d));
            break;
        case LTD_SCR_LOAD_ANIM_MOVE_RIGHT:
            ltd_anim_set_exec_cb(&a_new, set_x_anim);
            ltd_anim_set_values(&a_new, -ltd_display_get_horizontal_resolution(d), 0);

            ltd_anim_set_exec_cb(&a_old, set_x_anim);
            ltd_anim_set_values(&a_old, 0, ltd_display_get_horizontal_resolution(d));
            break;
        case LTD_SCR_LOAD_ANIM_MOVE_TOP:
            ltd_anim_set_exec_cb(&a_new, set_y_anim);
            ltd_anim_set_values(&a_new, ltd_display_get_vertical_resolution(d), 0);

            ltd_anim_set_exec_cb(&a_old, set_y_anim);
            ltd_anim_set_values(&a_old, 0, -ltd_display_get_vertical_resolution(d));
            break;
        case LTD_SCR_LOAD_ANIM_MOVE_BOTTOM:
            ltd_anim_set_exec_cb(&a_new, set_y_anim);
            ltd_anim_set_values(&a_new, -ltd_display_get_vertical_resolution(d), 0);

            ltd_anim_set_exec_cb(&a_old, set_y_anim);
            ltd_anim_set_values(&a_old, 0, ltd_display_get_vertical_resolution(d));
            break;
        case LTD_SCR_LOAD_ANIM_FADE_IN:
            ltd_anim_set_exec_cb(&a_new, opa_scale_anim);
            ltd_anim_set_values(&a_new, LTD_OPA_TRANSP, LTD_OPA_COVER);
            break;
        case LTD_SCR_LOAD_ANIM_FADE_OUT:
            ltd_anim_set_exec_cb(&a_old, opa_scale_anim);
            ltd_anim_set_values(&a_old, LTD_OPA_COVER, LTD_OPA_TRANSP);
            break;
        case LTD_SCR_LOAD_ANIM_OUT_LEFT:
            ltd_anim_set_exec_cb(&a_old, set_x_anim);
            ltd_anim_set_values(&a_old, 0, -ltd_display_get_horizontal_resolution(d));
            break;
        case LTD_SCR_LOAD_ANIM_OUT_RIGHT:
            ltd_anim_set_exec_cb(&a_old, set_x_anim);
            ltd_anim_set_values(&a_old, 0, ltd_display_get_horizontal_resolution(d));
            break;
        case LTD_SCR_LOAD_ANIM_OUT_TOP:
            ltd_anim_set_exec_cb(&a_old, set_y_anim);
            ltd_anim_set_values(&a_old, 0, -ltd_display_get_vertical_resolution(d));
            break;
        case LTD_SCR_LOAD_ANIM_OUT_BOTTOM:
            ltd_anim_set_exec_cb(&a_old, set_y_anim);
            ltd_anim_set_values(&a_old, 0, ltd_display_get_vertical_resolution(d));
            break;
    }

    if(act_scr) ltd_obj_send_event(act_scr, GUI_EVENT_SCREEN_UNLOAD_START, NULL);

    ltd_anim_start(&a_new);
    if(act_scr) ltd_anim_start(&a_old);
}

/*---------------------
 * OTHERS
 *--------------------*/

void ltd_display_add_event_cb(ltd_display_t * disp, ltd_event_cb_t event_cb, ltd_gui_event_code_t filter, void * user_data)
{
    assert(disp);

    _ltd_event_add(&disp->event_list, event_cb, filter, user_data);
}

uint32_t ltd_display_get_event_count(ltd_display_t * disp)
{
    assert(disp);
    return ltd_event_get_count(&disp->event_list);
}

ltd_event_t * ltd_display_get_event_dsc(ltd_display_t * disp, uint32_t index)
{
    assert(disp);
    return ltd_event_get_dsc(&disp->event_list, index);

}

bool ltd_display_delete_event(ltd_display_t * disp, uint32_t index)
{
    assert(disp);

    return ltd_event_remove(&disp->event_list, index);
}

uint32_t ltd_display_remove_event_cb_with_user_data(ltd_display_t * disp, ltd_event_cb_t event_cb, void * user_data)
{
    assert(disp);

    uint32_t event_cnt = ltd_display_get_event_count(disp);
    uint32_t removed_count = 0;
    int32_t i;

    for(i = event_cnt - 1; i >= 0; i--) {
        ltd_event_t * dsc = ltd_display_get_event_dsc(disp, i);
        if(dsc && dsc->cb == event_cb && dsc->user_data == user_data) {
            ltd_display_delete_event(disp, i);
            removed_count ++;
        }
    }

    return removed_count;
}

bool ltd_display_send_event(ltd_display_t * disp, ltd_gui_event_code_t code, void * param)
{

    ltd_event_t e;
    memset(&e, 0, sizeof(e));
    e.code = code;
    e.current_target = disp;
    e.original_target = disp;
    e.param = param;
    bool res;
    res = ltd_event_send(&disp->event_list, &e, true);
    if(res != true) return res;

    res = ltd_event_send(&disp->event_list, &e, false);
    if(res != true) return res;

    return res;
}

void ltd_display_set_rotation(ltd_display_t * disp, ltd_display_rotation_t rotation)
{
    if(disp == NULL) disp = ltd_display_get_default();
    if(disp == NULL) return;

    disp->rotation = rotation;
    update_resolution(disp);
}

ltd_display_rotation_t ltd_display_get_rotation(ltd_display_t * disp)
{
    if(disp == NULL) disp = ltd_display_get_default();
    if(disp == NULL) return LTD_DISPLAY_ROTATION_0;
    return disp->rotation;
}

void ltd_display_set_theme(ltd_display_t * disp, ltd_theme_t * th)
{
    if(!disp) disp = ltd_display_get_default();
    if(!disp) {
        LTD_LOG_WARN("no display registered");
        return;
    }

    disp->theme = th;

    if(disp->screen_cnt == 4 &&
       ltd_obj_get_child_count(disp->screens[0]) == 0 &&
       ltd_obj_get_child_count(disp->screens[1]) == 0 &&
       ltd_obj_get_child_count(disp->screens[2]) == 0) {
        ltd_theme_apply(disp->screens[0]);
    }
}

ltd_theme_t * ltd_display_get_theme(ltd_display_t * disp)
{
    if(disp == NULL) disp = ltd_display_get_default();
    return disp->theme;
}

uint32_t ltd_display_get_inactive_time(const ltd_display_t * disp)
{
    if(disp) return ltd_tick_elaps(disp->last_activity_time);

    ltd_display_t * d;
    uint32_t t = UINT32_MAX;
    d          = ltd_display_get_next(NULL);
    while(d) {
        uint32_t elaps = ltd_tick_elaps(d->last_activity_time);
        t = MIN2(t, elaps);
        d = ltd_display_get_next(d);
    }

    return t;
}

void ltd_display_trigger_activity(ltd_display_t * disp)
{
    if(!disp) disp = ltd_display_get_default();
    if(!disp) {
        LTD_LOG_WARN("ltd_display_trigger_activity: no display registered");
        return;
    }

    disp->last_activity_time = ltd_tick_get();
}

void ltd_display_enable_invalidation(ltd_display_t * disp, bool en)
{
    if(!disp) disp = ltd_display_get_default();
    if(!disp) {
        LTD_LOG_WARN("no display registered");
        return;
    }

    disp->inv_en_cnt += en ? 1 : -1;
}

bool ltd_display_is_invalidation_enabled(ltd_display_t * disp)
{
    if(!disp) disp = ltd_display_get_default();
    if(!disp) {
        LTD_LOG_WARN("no display registered");
        return false;
    }

    return (disp->inv_en_cnt > 0);
}

ltd_timer_t * ltd_display_get_refr_timer(ltd_display_t * disp)
{
    if(!disp) disp = ltd_display_get_default();
    if(!disp) return NULL;

    return disp->refr_timer;
}

void ltd_display_delete_refr_timer(ltd_display_t * disp)
{
    if(!disp) disp = ltd_display_get_default();
    if(!disp || !disp->refr_timer) return;

    ltd_timer_delete(disp->refr_timer);
    disp->refr_timer = NULL;
}

void ltd_display_set_user_data(ltd_display_t * disp, void * user_data)
{
    if(!disp) disp = ltd_display_get_default();
    if(!disp) return;
    disp->user_data = user_data;
}

void ltd_display_set_driver_data(ltd_display_t * disp, void * driver_data)
{
    if(!disp) disp = ltd_display_get_default();
    if(!disp) return;

    disp->driver_data = driver_data;
}

void * ltd_display_get_user_data(ltd_display_t * disp)
{
    if(!disp) disp = ltd_display_get_default();
    if(!disp) return NULL;
    return disp->user_data;
}

void * ltd_display_get_driver_data(ltd_display_t * disp)
{
    if(!disp) disp = ltd_display_get_default();
    if(!disp) return NULL;

    return disp->driver_data;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void update_resolution(ltd_display_t * disp)
{
    int32_t hor_res = ltd_display_get_horizontal_resolution(disp);
    int32_t ver_res = ltd_display_get_vertical_resolution(disp);

    ltd_area_t prev_coords;
    ltd_obj_get_coords(disp->sys_layer, &prev_coords);
    uint32_t i;
    for(i = 0; i < disp->screen_cnt; i++) {
        ltd_area_set_width(&disp->screens[i]->coords, hor_res);
        ltd_area_set_height(&disp->screens[i]->coords, ver_res);
        ltd_obj_send_event(disp->screens[i], GUI_EVENT_SIZE_CHANGED, &prev_coords);
    }

    ltd_area_set_width(&disp->top_layer->coords, hor_res);
    ltd_area_set_height(&disp->top_layer->coords, ver_res);
    ltd_obj_send_event(disp->top_layer, GUI_EVENT_SIZE_CHANGED, &prev_coords);

    ltd_area_set_width(&disp->sys_layer->coords, hor_res);
    ltd_area_set_height(&disp->sys_layer->coords, ver_res);
    ltd_obj_send_event(disp->sys_layer, GUI_EVENT_SIZE_CHANGED, &prev_coords);

    ltd_area_set_width(&disp->bottom_layer->coords, hor_res);
    ltd_area_set_height(&disp->bottom_layer->coords, ver_res);
    ltd_obj_send_event(disp->bottom_layer, GUI_EVENT_SIZE_CHANGED, &prev_coords);

    memset(disp->inv_areas, 0, sizeof(disp->inv_areas));
    memset(disp->inv_area_joined, 0, sizeof(disp->inv_area_joined));
    disp->inv_p = 0;
    ltd_obj_invalidate(disp->sys_layer);

    ltd_obj_tree_walk(NULL, invalidate_layout_cb, NULL);

    ltd_display_send_event(disp, GUI_EVENT_RESOLUTION_CHANGED, NULL);
}

static ltd_obj_tree_walk_res_t invalidate_layout_cb(ltd_obj_t * obj, void * user_data)
{
    ltd_obj_mark_layout_as_dirty(obj);
    return LTD_OBJ_TREE_WALK_NEXT;
}

static void scr_load_internal(ltd_obj_t * scr)
{
    /*scr must not be NULL, but d->act_scr might be*/
    assert(scr);
    if(scr == NULL) return;

    ltd_display_t * d = ltd_obj_get_display(scr);
    if(!d) return;  /*Shouldn't happen, just to be sure*/

    ltd_obj_t * old_scr = d->act_scr;

    if(old_scr) ltd_obj_send_event(old_scr, GUI_EVENT_SCREEN_UNLOAD_START, NULL);
    ltd_obj_send_event(scr, GUI_EVENT_SCREEN_LOAD_START, NULL);

    d->act_scr = scr;
    d->scr_to_load = NULL;

    ltd_obj_send_event(scr, GUI_EVENT_SCREEN_LOADED, NULL);
    if(old_scr) ltd_obj_send_event(old_scr, GUI_EVENT_SCREEN_UNLOADED, NULL);

    ltd_obj_invalidate(scr);
}

static void scr_load_anim_start(ltd_anim_t * a)
{
    ltd_display_t * d = ltd_obj_get_display(a->var);

    d->prev_scr = ltd_screen_active();
    d->act_scr = a->var;

    ltd_obj_send_event(d->act_scr, GUI_EVENT_SCREEN_LOAD_START, NULL);
}

static void opa_scale_anim(void * obj, int32_t v)
{
    ltd_obj_set_style_opa(obj, v, 0);
}

static void set_x_anim(void * obj, int32_t v)
{
    ltd_obj_set_x(obj, v);
}

static void set_y_anim(void * obj, int32_t v)
{
    ltd_obj_set_y(obj, v);
}

static void scr_anim_completed(ltd_anim_t * a)
{
    ltd_display_t * d = ltd_obj_get_display(a->var);

    ltd_obj_send_event(d->act_scr, GUI_EVENT_SCREEN_LOADED, NULL);
    ltd_obj_send_event(d->prev_scr, GUI_EVENT_SCREEN_UNLOADED, NULL);

    if(d->prev_scr && d->del_prev) ltd_obj_delete(d->prev_scr);
    d->prev_scr = NULL;
    d->draw_prev_over_act = false;
    d->scr_to_load = NULL;
    ltd_obj_remove_local_style_prop(a->var, LTD_STYLE_OPA, 0);
    ltd_obj_invalidate(d->act_scr);
}

static bool is_out_anim(ltd_screen_load_anim_t anim_type)
{
    return anim_type == LTD_SCR_LOAD_ANIM_FADE_OUT  ||
           anim_type == LTD_SCR_LOAD_ANIM_OUT_LEFT  ||
           anim_type == LTD_SCR_LOAD_ANIM_OUT_RIGHT ||
           anim_type == LTD_SCR_LOAD_ANIM_OUT_TOP   ||
           anim_type == LTD_SCR_LOAD_ANIM_OUT_BOTTOM;
}

static void disp_event_cb(ltd_event_t * e)
{
    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_display_t * disp = ltd_event_get_target(e);
    switch(code) {
        case GUI_EVENT_REFR_REQUEST:
            if(disp->refr_timer) ltd_timer_resume(disp->refr_timer);
            break;

        default:
            break;
    }
}
