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

#include "sinxos/gui/controls/ltd-checkbox.h"
#include "sinxos/gui/core/ltd-group.h"
#include "sinxos/gui/core/draw/ltd-draw.h"
#include "sinxos/string.h"

#ifdef CONFIG_USE_CHECKBOX

#define MY_CLASS &ltd_checkbox_class


static void ltd_checkbox_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_checkbox_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_checkbox_event(const ltd_obj_class_t * class_p, ltd_event_t * e);
static void ltd_checkbox_draw(ltd_event_t * e);

/**********************
 *  STATIC VARIABLES
 **********************/
const ltd_obj_class_t ltd_checkbox_class = {
    .constructor_cb = ltd_checkbox_constructor,
    .destructor_cb = ltd_checkbox_destructor,
    .event_cb = ltd_checkbox_event,
    .width_def = LTD_SIZE_CONTENT,
    .height_def = LTD_SIZE_CONTENT,
    .group_def = LTD_OBJ_CLASS_GROUP_DEF_TRUE,
    .instance_size = sizeof(ltd_checkbox_t),
    .base_class = &ltd_obj_class,
    .name = "checkbox",
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

ltd_obj_t * ltd_checkbox_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void ltd_checkbox_set_text(ltd_obj_t * obj, const char * txt)
{
    ltd_checkbox_t * cb = (ltd_checkbox_t *)obj;

    if(NULL != txt) {
        size_t len;

#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
        len = _ltd_text_ap_calc_bytes_count(txt) + 1;
#else
        len = strlen(txt) + 1;
#endif

        if(!cb->static_txt) cb->txt = realloc(cb->txt, len);
        else cb->txt = malloc(len);

        assert(cb->txt);
        if(NULL == cb->txt) return;

#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
        _ltd_text_ap_proc(txt, cb->txt);
#else
        strcpy(cb->txt, txt);
#endif

        cb->static_txt = 0;
    }

    ltd_obj_refresh_self_size(obj);
    ltd_obj_invalidate(obj);
}

void ltd_checkbox_set_text_static(ltd_obj_t * obj, const char * txt)
{
    ltd_checkbox_t * cb = (ltd_checkbox_t *)obj;

    if(!cb->static_txt) free(cb->txt);

    cb->txt = (char *)txt;
    cb->static_txt = 1;

    ltd_obj_refresh_self_size(obj);
    ltd_obj_invalidate(obj);
}

/*=====================
 * Getter functions
 *====================*/

const char * ltd_checkbox_get_text(const ltd_obj_t * obj)
{
    ltd_checkbox_t * cb = (ltd_checkbox_t *)obj;
    return cb->txt;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_checkbox_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_checkbox_t * cb = (ltd_checkbox_t *)obj;

#if CONFIG_CONTROLS_HAS_DEFAULT_VALUE
    cb->txt = (char *)"Check box";
    cb->static_txt = 1;
#else
    cb->txt = (char *)"";
    cb->static_txt = 1;
#endif

    ltd_obj_add_flag(obj, LTD_OBJ_FLAG_CLICKABLE);
    ltd_obj_add_flag(obj, LTD_OBJ_FLAG_CHECKABLE);
    ltd_obj_add_flag(obj, LTD_OBJ_FLAG_SCROLL_ON_FOCUS);
    ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_SCROLLABLE);

    LTD_TRACE_OBJ_CREATE("finished");
}

static void ltd_checkbox_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_checkbox_t * cb = (ltd_checkbox_t *)obj;
    if(!cb->static_txt) {
        free(cb->txt);
        cb->txt = NULL;
    }
    LTD_TRACE_OBJ_CREATE("finished");
}

static void ltd_checkbox_event(const ltd_obj_class_t * class_p, ltd_event_t * e)
{
    bool res;
    /*Call the ancestor's event handler*/
    res = ltd_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * obj = ltd_event_get_current_target(e);

    if(code == GUI_EVENT_GET_SELF_SIZE) {
        ltd_point_t * p = ltd_event_get_param(e);
        ltd_checkbox_t * cb = (ltd_checkbox_t *)obj;

        const ltd_font_t * font = ltd_obj_get_style_text_font(obj, LTD_PART_MAIN);
        int32_t font_h = ltd_font_get_line_height(font);
        int32_t line_space = ltd_obj_get_style_text_line_space(obj, LTD_PART_MAIN);
        int32_t letter_space = ltd_obj_get_style_text_letter_space(obj, LTD_PART_MAIN);

        ltd_point_t txt_size;
        ltd_text_get_size(&txt_size, cb->txt, font, letter_space, line_space, LTD_COORD_MAX, LTD_TEXT_FLAG_NONE);

        int32_t bg_colp = ltd_obj_get_style_pad_column(obj, LTD_PART_MAIN);
        int32_t marker_leftp = ltd_obj_get_style_pad_left(obj, LTD_PART_INDICATOR);
        int32_t marker_rightp = ltd_obj_get_style_pad_right(obj, LTD_PART_INDICATOR);
        int32_t marker_topp = ltd_obj_get_style_pad_top(obj, LTD_PART_INDICATOR);
        int32_t marker_bottomp = ltd_obj_get_style_pad_bottom(obj, LTD_PART_INDICATOR);
        ltd_point_t marker_size;
        marker_size.x = font_h + marker_leftp + marker_rightp;
        marker_size.y = font_h + marker_topp + marker_bottomp;

        p->x = marker_size.x + txt_size.x + bg_colp;
        p->y = MAX2(marker_size.y, txt_size.y);
    }
    else if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {
        int32_t * s = ltd_event_get_param(e);
        int32_t m = ltd_obj_calculate_ext_draw_size(obj, LTD_PART_INDICATOR);
        *s = MAX2(*s, m);
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        ltd_checkbox_draw(e);
    }
}

static void ltd_checkbox_draw(ltd_event_t * e)
{
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_checkbox_t * cb = (ltd_checkbox_t *)obj;

    ltd_layer_t * layer = ltd_event_get_layer(e);
    const ltd_font_t * font = ltd_obj_get_style_text_font(obj, LTD_PART_MAIN);
    int32_t font_h = ltd_font_get_line_height(font);

    const bool is_rtl = LTD_BASE_DIR_RTL == ltd_obj_get_style_base_dir(obj, LTD_PART_MAIN);

    int32_t bg_border = ltd_obj_get_style_border_width(obj, LTD_PART_MAIN);
    int32_t bg_topp = ltd_obj_get_style_pad_top(obj, LTD_PART_MAIN) + bg_border;
    int32_t bg_p = is_rtl ? ltd_obj_get_style_pad_right(obj, LTD_PART_MAIN) : ltd_obj_get_style_pad_left(obj,
                                                                                                      LTD_PART_MAIN) + bg_border;
    int32_t bg_colp = ltd_obj_get_style_pad_column(obj, LTD_PART_MAIN);

    int32_t marker_leftp = ltd_obj_get_style_pad_left(obj, LTD_PART_INDICATOR);
    int32_t marker_rightp = ltd_obj_get_style_pad_right(obj, LTD_PART_INDICATOR);
    int32_t marker_topp = ltd_obj_get_style_pad_top(obj, LTD_PART_INDICATOR);
    int32_t marker_bottomp = ltd_obj_get_style_pad_bottom(obj, LTD_PART_INDICATOR);

    int32_t transf_w = ltd_obj_get_style_transform_width(obj, LTD_PART_INDICATOR);
    int32_t transf_h = ltd_obj_get_style_transform_height(obj, LTD_PART_INDICATOR);

    ltd_draw_rect_dsc_t indic_dsc;
    ltd_draw_rect_dsc_init(&indic_dsc);
    ltd_obj_init_draw_rect_dsc(obj, LTD_PART_INDICATOR, &indic_dsc);
    ltd_area_t marker_area;
    if(is_rtl) {
        marker_area.x2 = obj->coords.x2 - bg_p;
        marker_area.x1 = marker_area.x2 - font_h - marker_leftp - marker_rightp + 1;
    }
    else {
        marker_area.x1 = obj->coords.x1 + bg_p;
        marker_area.x2 = marker_area.x1 + font_h + marker_leftp + marker_rightp - 1;
    }
    marker_area.y1 = obj->coords.y1 + bg_topp;
    marker_area.y2 = marker_area.y1 + font_h + marker_topp + marker_bottomp - 1;

    ltd_area_t marker_area_transf;
    ltd_area_copy(&marker_area_transf, &marker_area);
    ltd_area_increase(&marker_area_transf, transf_w, transf_h);

    ltd_draw_rect(layer, &indic_dsc, &marker_area_transf);

    int32_t line_space = ltd_obj_get_style_text_line_space(obj, LTD_PART_MAIN);
    int32_t letter_space = ltd_obj_get_style_text_letter_space(obj, LTD_PART_MAIN);

    ltd_point_t txt_size;
    ltd_text_get_size(&txt_size, cb->txt, font, letter_space, line_space, LTD_COORD_MAX, LTD_TEXT_FLAG_NONE);

    ltd_draw_label_dsc_t txt_dsc;
    ltd_draw_label_dsc_init(&txt_dsc);
    ltd_obj_init_draw_label_dsc(obj, LTD_PART_MAIN, &txt_dsc);
    txt_dsc.text = cb->txt;

    int32_t y_ofs = (ltd_area_get_height(&marker_area) - font_h) / 2;
    ltd_area_t txt_area;
    if(is_rtl) {
        txt_area.x2 = marker_area.x1 - bg_colp;
        txt_area.x1 = txt_area.x2 - txt_size.x;
    }
    else {
        txt_area.x1 = marker_area.x2 + bg_colp;
        txt_area.x2 = txt_area.x1 + txt_size.x;
    }
    txt_area.y1 = obj->coords.y1 + bg_topp + y_ofs;
    txt_area.y2 = txt_area.y1 + txt_size.y;

    ltd_draw_label(layer, &txt_dsc, &txt_area);
}
#endif
