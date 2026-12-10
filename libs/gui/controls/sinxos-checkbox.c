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

#include "sinxos/gui/controls/sinxos-checkbox.h"
#include "sinxos/gui/core/sinxos-group.h"
#include "sinxos/gui/core/draw/sinxos-draw.h"
#include "sinxos/string.h"

#ifdef CONFIG_USE_CHECKBOX

#define MY_CLASS &sinxos_checkbox_class


static void sinxos_checkbox_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_checkbox_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_checkbox_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);
static void sinxos_checkbox_draw(sinxos_event_t * e);

/**********************
 *  STATIC VARIABLES
 **********************/
const sinxos_obj_class_t sinxos_checkbox_class = {
    .constructor_cb = sinxos_checkbox_constructor,
    .destructor_cb = sinxos_checkbox_destructor,
    .event_cb = sinxos_checkbox_event,
    .width_def = SINXOS_SIZE_CONTENT,
    .height_def = SINXOS_SIZE_CONTENT,
    .group_def = SINXOS_OBJ_CLASS_GROUP_DEF_TRUE,
    .instance_size = sizeof(sinxos_checkbox_t),
    .base_class = &sinxos_obj_class,
    .name = "checkbox",
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

sinxos_obj_t * sinxos_checkbox_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void sinxos_checkbox_set_text(sinxos_obj_t * obj, const char * txt)
{
    sinxos_checkbox_t * cb = (sinxos_checkbox_t *)obj;

    if(NULL != txt) {
        size_t len;

#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
        len = _sinxos_text_ap_calc_bytes_count(txt) + 1;
#else
        len = strlen(txt) + 1;
#endif

        if(!cb->static_txt) cb->txt = realloc(cb->txt, len);
        else cb->txt = malloc(len);

        assert(cb->txt);
        if(NULL == cb->txt) return;

#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
        _sinxos_text_ap_proc(txt, cb->txt);
#else
        strcpy(cb->txt, txt);
#endif

        cb->static_txt = 0;
    }

    sinxos_obj_refresh_self_size(obj);
    sinxos_obj_invalidate(obj);
}

void sinxos_checkbox_set_text_static(sinxos_obj_t * obj, const char * txt)
{
    sinxos_checkbox_t * cb = (sinxos_checkbox_t *)obj;

    if(!cb->static_txt) free(cb->txt);

    cb->txt = (char *)txt;
    cb->static_txt = 1;

    sinxos_obj_refresh_self_size(obj);
    sinxos_obj_invalidate(obj);
}

/*=====================
 * Getter functions
 *====================*/

const char * sinxos_checkbox_get_text(const sinxos_obj_t * obj)
{
    sinxos_checkbox_t * cb = (sinxos_checkbox_t *)obj;
    return cb->txt;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_checkbox_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_checkbox_t * cb = (sinxos_checkbox_t *)obj;

#if CONFIG_CONTROLS_HAS_DEFAULT_VALUE
    cb->txt = (char *)"Check box";
    cb->static_txt = 1;
#else
    cb->txt = (char *)"";
    cb->static_txt = 1;
#endif

    sinxos_obj_add_flag(obj, SINXOS_OBJ_FLAG_CLICKABLE);
    sinxos_obj_add_flag(obj, SINXOS_OBJ_FLAG_CHECKABLE);
    sinxos_obj_add_flag(obj, SINXOS_OBJ_FLAG_SCROLL_ON_FOCUS);
    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_SCROLLABLE);

    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void sinxos_checkbox_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_checkbox_t * cb = (sinxos_checkbox_t *)obj;
    if(!cb->static_txt) {
        free(cb->txt);
        cb->txt = NULL;
    }
    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void sinxos_checkbox_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    bool res;
    /*Call the ancestor's event handler*/
    res = sinxos_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);

    if(code == GUI_EVENT_GET_SELF_SIZE) {
        sinxos_point_t * p = sinxos_event_get_param(e);
        sinxos_checkbox_t * cb = (sinxos_checkbox_t *)obj;

        const sinxos_font_t * font = sinxos_obj_get_style_text_font(obj, SINXOS_PART_MAIN);
        int32_t font_h = sinxos_font_get_line_height(font);
        int32_t line_space = sinxos_obj_get_style_text_line_space(obj, SINXOS_PART_MAIN);
        int32_t letter_space = sinxos_obj_get_style_text_letter_space(obj, SINXOS_PART_MAIN);

        sinxos_point_t txt_size;
        sinxos_text_get_size(&txt_size, cb->txt, font, letter_space, line_space, SINXOS_COORD_MAX, SINXOS_TEXT_FLAG_NONE);

        int32_t bg_colp = sinxos_obj_get_style_pad_column(obj, SINXOS_PART_MAIN);
        int32_t marker_leftp = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_INDICATOR);
        int32_t marker_rightp = sinxos_obj_get_style_pad_right(obj, SINXOS_PART_INDICATOR);
        int32_t marker_topp = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_INDICATOR);
        int32_t marker_bottomp = sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_INDICATOR);
        sinxos_point_t marker_size;
        marker_size.x = font_h + marker_leftp + marker_rightp;
        marker_size.y = font_h + marker_topp + marker_bottomp;

        p->x = marker_size.x + txt_size.x + bg_colp;
        p->y = MAX2(marker_size.y, txt_size.y);
    }
    else if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {
        int32_t * s = sinxos_event_get_param(e);
        int32_t m = sinxos_obj_calculate_ext_draw_size(obj, SINXOS_PART_INDICATOR);
        *s = MAX2(*s, m);
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        sinxos_checkbox_draw(e);
    }
}

static void sinxos_checkbox_draw(sinxos_event_t * e)
{
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_checkbox_t * cb = (sinxos_checkbox_t *)obj;

    sinxos_layer_t * layer = sinxos_event_get_layer(e);
    const sinxos_font_t * font = sinxos_obj_get_style_text_font(obj, SINXOS_PART_MAIN);
    int32_t font_h = sinxos_font_get_line_height(font);

    const bool is_rtl = SINXOS_BASE_DIR_RTL == sinxos_obj_get_style_base_dir(obj, SINXOS_PART_MAIN);

    int32_t bg_border = sinxos_obj_get_style_border_width(obj, SINXOS_PART_MAIN);
    int32_t bg_topp = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_MAIN) + bg_border;
    int32_t bg_p = is_rtl ? sinxos_obj_get_style_pad_right(obj, SINXOS_PART_MAIN) : sinxos_obj_get_style_pad_left(obj,
                                                                                                      SINXOS_PART_MAIN) + bg_border;
    int32_t bg_colp = sinxos_obj_get_style_pad_column(obj, SINXOS_PART_MAIN);

    int32_t marker_leftp = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_INDICATOR);
    int32_t marker_rightp = sinxos_obj_get_style_pad_right(obj, SINXOS_PART_INDICATOR);
    int32_t marker_topp = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_INDICATOR);
    int32_t marker_bottomp = sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_INDICATOR);

    int32_t transf_w = sinxos_obj_get_style_transform_width(obj, SINXOS_PART_INDICATOR);
    int32_t transf_h = sinxos_obj_get_style_transform_height(obj, SINXOS_PART_INDICATOR);

    sinxos_draw_rect_dsc_t indic_dsc;
    sinxos_draw_rect_dsc_init(&indic_dsc);
    sinxos_obj_init_draw_rect_dsc(obj, SINXOS_PART_INDICATOR, &indic_dsc);
    sinxos_area_t marker_area;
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

    sinxos_area_t marker_area_transf;
    sinxos_area_copy(&marker_area_transf, &marker_area);
    sinxos_area_increase(&marker_area_transf, transf_w, transf_h);

    sinxos_draw_rect(layer, &indic_dsc, &marker_area_transf);

    int32_t line_space = sinxos_obj_get_style_text_line_space(obj, SINXOS_PART_MAIN);
    int32_t letter_space = sinxos_obj_get_style_text_letter_space(obj, SINXOS_PART_MAIN);

    sinxos_point_t txt_size;
    sinxos_text_get_size(&txt_size, cb->txt, font, letter_space, line_space, SINXOS_COORD_MAX, SINXOS_TEXT_FLAG_NONE);

    sinxos_draw_label_dsc_t txt_dsc;
    sinxos_draw_label_dsc_init(&txt_dsc);
    sinxos_obj_init_draw_label_dsc(obj, SINXOS_PART_MAIN, &txt_dsc);
    txt_dsc.text = cb->txt;

    int32_t y_ofs = (sinxos_area_get_height(&marker_area) - font_h) / 2;
    sinxos_area_t txt_area;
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

    sinxos_draw_label(layer, &txt_dsc, &txt_area);
}
#endif
