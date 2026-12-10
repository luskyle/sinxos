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

#include "sinxos/assert.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/ltd-obj.h"
#include "sinxos/gui/events/ltd-obj-event.h"
#include "sinxos/gui/core/draw/ltd-draw-rect.h"


void ltd_draw_rect_dsc_init(ltd_draw_rect_dsc_t * dsc)
{
    memset(dsc, 0, sizeof(ltd_draw_rect_dsc_t));
    dsc->bg_color = ltd_color_white();
    dsc->bg_grad.stops[0].color = ltd_color_white();
    dsc->bg_grad.stops[1].color = ltd_color_black();
    dsc->bg_grad.stops[1].frac = 0xFF;
    dsc->bg_grad.stops_count = 2;
    dsc->border_color = ltd_color_black();
    dsc->shadow_color = ltd_color_black();
    dsc->bg_image_symbol_font = CONFIG_FONT_DEFAULT;
    dsc->bg_opa = LTD_OPA_COVER;
    dsc->bg_image_opa = LTD_OPA_COVER;
    dsc->outline_opa = LTD_OPA_COVER;
    dsc->border_opa = LTD_OPA_COVER;
    dsc->shadow_opa = LTD_OPA_COVER;
    dsc->border_side = LTD_BORDER_SIDE_FULL;
}

void ltd_draw_fill_dsc_init(ltd_draw_fill_dsc_t * dsc)
{
    memset(dsc, 0, sizeof(*dsc));
    dsc->opa = LTD_OPA_COVER;
    dsc->base.dsc_size = sizeof(ltd_draw_fill_dsc_t);
}

void ltd_draw_border_dsc_init(ltd_draw_border_dsc_t * dsc)
{
    memset(dsc, 0, sizeof(*dsc));
    dsc->opa = LTD_OPA_COVER;
    dsc->side = LTD_BORDER_SIDE_FULL;
    dsc->base.dsc_size = sizeof(ltd_draw_border_dsc_t);
}

void ltd_draw_box_shadow_dsc_init(ltd_draw_box_shadow_dsc_t * dsc)
{
    memset(dsc, 0, sizeof(*dsc));
    dsc->opa = LTD_OPA_COVER;
    dsc->base.dsc_size = sizeof(ltd_draw_box_shadow_dsc_t);
}

void ltd_draw_rect(ltd_layer_t * layer, const ltd_draw_rect_dsc_t * dsc, const ltd_area_t * coords)
{

    ;
    bool has_shadow;
    bool has_fill;
    bool has_border;
    bool has_outline;
    bool has_bg_img;

    if(dsc->shadow_width == 0 ||
       dsc->shadow_opa <= LTD_OPA_MIN ||
       (dsc->shadow_width == 1 && dsc->shadow_spread <= 0 &&
        dsc->shadow_offset_x == 0 && dsc->shadow_offset_y == 0)) {
        has_shadow = false;
    }
    else {
        has_shadow = true;
    }

    if(dsc->bg_opa <= LTD_OPA_MIN) has_fill = false;
    else has_fill = true;

    if(dsc->bg_image_opa <= LTD_OPA_MIN || dsc->bg_image_src == NULL) has_bg_img = false;
    else has_bg_img = true;

    if(dsc->border_opa <= LTD_OPA_MIN || dsc->border_width == 0 || dsc->border_post == true) has_border = false;
    else has_border = true;

    if(dsc->outline_opa <= LTD_OPA_MIN || dsc->outline_width == 0) has_outline = false;
    else has_outline = true;

    bool bg_cover = true;
    if(dsc->bg_opa < LTD_OPA_COVER) bg_cover = false;
    else if(dsc->bg_grad.dir != LTD_GRAD_DIR_NONE) {
        uint32_t s;
        for(s = 0; s < dsc->bg_grad.stops_count; s++) {
            if(dsc->bg_grad.stops[s].opa != LTD_OPA_COVER) {
                bg_cover = false;
                break;
            }
        }
    }

    ltd_draw_task_t * t;

    /*Shadow*/
    if(has_shadow) {
        /*Check whether the shadow is visible*/
        t = ltd_draw_add_task(layer, coords);
        ltd_draw_box_shadow_dsc_t * shadow_dsc = malloc(sizeof(ltd_draw_box_shadow_dsc_t));
        t->draw_dsc = shadow_dsc;
        ltd_area_increase(&t->_real_area, dsc->shadow_spread, dsc->shadow_spread);
        ltd_area_increase(&t->_real_area, dsc->shadow_width, dsc->shadow_width);
        ltd_area_move(&t->_real_area, dsc->shadow_offset_x, dsc->shadow_offset_y);
        shadow_dsc->base = dsc->base;
        shadow_dsc->base.dsc_size = sizeof(ltd_draw_box_shadow_dsc_t);
        shadow_dsc->radius = dsc->radius;
        shadow_dsc->color = dsc->shadow_color;
        shadow_dsc->width = dsc->shadow_width;
        shadow_dsc->spread = dsc->shadow_spread;
        shadow_dsc->opa = dsc->shadow_opa;
        shadow_dsc->ofs_x = dsc->shadow_offset_x;
        shadow_dsc->ofs_y = dsc->shadow_offset_y;
        shadow_dsc->bg_cover = bg_cover;
        t->type = LTD_DRAW_TASK_TYPE_BOX_SHADOW;
        ltd_draw_finalize_task_creation(layer, t);
    }

    /*Background*/
    if(has_fill) {
        ltd_area_t bg_coords = *coords;
        /*If the border fully covers make the bg area 1px smaller to avoid artifacts on the corners*/
        if(dsc->border_width > 1 && dsc->border_opa >= LTD_OPA_MAX && dsc->radius != 0) {
            bg_coords.x1 += (dsc->border_side & LTD_BORDER_SIDE_LEFT) ? 1 : 0;
            bg_coords.y1 += (dsc->border_side & LTD_BORDER_SIDE_TOP) ? 1 : 0;
            bg_coords.x2 -= (dsc->border_side & LTD_BORDER_SIDE_RIGHT) ? 1 : 0;
            bg_coords.y2 -= (dsc->border_side & LTD_BORDER_SIDE_BOTTOM) ? 1 : 0;
        }

        t = ltd_draw_add_task(layer, &bg_coords);
        ltd_draw_fill_dsc_t * bg_dsc = malloc(sizeof(ltd_draw_fill_dsc_t));
        ltd_draw_fill_dsc_init(bg_dsc);
        t->draw_dsc = bg_dsc;
        bg_dsc->base = dsc->base;
        bg_dsc->base.dsc_size = sizeof(ltd_draw_fill_dsc_t);
        bg_dsc->radius = dsc->radius;
        bg_dsc->color = dsc->bg_color;
        bg_dsc->grad = dsc->bg_grad;
        bg_dsc->opa = dsc->bg_opa;
        t->type = LTD_DRAW_TASK_TYPE_FILL;

        ltd_draw_finalize_task_creation(layer, t);
    }

    /*Background image*/
    if(has_bg_img) {
        ltd_image_src_t src_type = ltd_image_src_get_type(dsc->bg_image_src);
        bool res = true;
        ltd_image_header_t header;
        if(src_type == LTD_IMAGE_SRC_VARIABLE || src_type == LTD_IMAGE_SRC_FILE) {
            res  = ltd_image_decoder_get_info(dsc->bg_image_src, &header);
        }
        else if(src_type == LTD_IMAGE_SRC_UNKNOWN) {
            res = false;
        }
        else {
            memset(&header, 0, sizeof(header));
        }

        if(res == true) {
            if(src_type == LTD_IMAGE_SRC_VARIABLE || src_type == LTD_IMAGE_SRC_FILE) {

                if(dsc->bg_image_tiled) {
                    t = ltd_draw_add_task(layer, coords);
                }
                else {
                    ltd_area_t a = {0, 0, header.w - 1, header.h - 1};
                    ltd_area_align(coords, &a, LTD_ALIGN_CENTER, 0, 0);
                    t = ltd_draw_add_task(layer, &a);
                }

                ltd_draw_image_dsc_t * bg_image_dsc = malloc(sizeof(ltd_draw_image_dsc_t));
                ltd_draw_image_dsc_init(bg_image_dsc);
                t->draw_dsc = bg_image_dsc;
                bg_image_dsc->base = dsc->base;
                bg_image_dsc->base.dsc_size = sizeof(ltd_draw_image_dsc_t);
                bg_image_dsc->src = dsc->bg_image_src;
                bg_image_dsc->opa = dsc->bg_image_opa;
                bg_image_dsc->recolor = dsc->bg_image_recolor;
                bg_image_dsc->recolor_opa = dsc->bg_image_recolor_opa;
                bg_image_dsc->tile = dsc->bg_image_tiled;
                bg_image_dsc->header = header;
                t->type = LTD_DRAW_TASK_TYPE_IMAGE;
                ltd_draw_finalize_task_creation(layer, t);
            }
            else {
                ltd_point_t s;
                ltd_text_get_size(&s, dsc->bg_image_src, dsc->bg_image_symbol_font, 0, 0, LTD_COORD_MAX, LTD_TEXT_FLAG_NONE);

                ltd_area_t a = {0, 0, s.x - 1, s.y - 1};
                ltd_area_align(coords, &a, LTD_ALIGN_CENTER, 0, 0);
                t = ltd_draw_add_task(layer, &a);

                ltd_draw_label_dsc_t * bg_label_dsc = malloc(sizeof(ltd_draw_label_dsc_t));
                ltd_draw_label_dsc_init(bg_label_dsc);
                t->draw_dsc = bg_label_dsc;
                bg_label_dsc->base = dsc->base;
                bg_label_dsc->base.dsc_size = sizeof(ltd_draw_label_dsc_t);
                bg_label_dsc->color = dsc->bg_image_recolor;
                bg_label_dsc->font = dsc->bg_image_symbol_font;
                bg_label_dsc->text = dsc->bg_image_src;
                t->type = LTD_DRAW_TASK_TYPE_LABEL;
                ltd_draw_finalize_task_creation(layer, t);
            }
        }
    }

    /*Border*/
    if(has_border) {
        t = ltd_draw_add_task(layer, coords);
        ltd_draw_border_dsc_t * border_dsc = malloc(sizeof(ltd_draw_border_dsc_t));
        t->draw_dsc = border_dsc;
        border_dsc->base = dsc->base;
        border_dsc->base.dsc_size = sizeof(ltd_draw_border_dsc_t);
        border_dsc->radius = dsc->radius;
        border_dsc->color = dsc->border_color;
        border_dsc->opa = dsc->border_opa;
        border_dsc->width = dsc->border_width;
        border_dsc->side = dsc->border_side;
        t->type = LTD_DRAW_TASK_TYPE_BORDER;
        ltd_draw_finalize_task_creation(layer, t);
    }

    /*Outline*/
    if(has_outline) {
        ltd_area_t outline_coords = *coords;
        ltd_area_increase(&outline_coords, dsc->outline_width + dsc->outline_pad, dsc->outline_width + dsc->outline_pad);
        t = ltd_draw_add_task(layer, &outline_coords);
        ltd_draw_border_dsc_t * outline_dsc = malloc(sizeof(ltd_draw_border_dsc_t));
        t->draw_dsc = outline_dsc;
        ltd_area_increase(&t->_real_area, dsc->outline_width, dsc->outline_width);
        ltd_area_increase(&t->_real_area, dsc->outline_pad, dsc->outline_pad);
        outline_dsc->base = dsc->base;
        outline_dsc->base.dsc_size = sizeof(ltd_draw_border_dsc_t);
        outline_dsc->radius = dsc->radius == LTD_RADIUS_CIRCLE ? LTD_RADIUS_CIRCLE : dsc->radius + dsc->outline_width +
                              dsc->outline_pad;
        outline_dsc->color = dsc->outline_color;
        outline_dsc->opa = dsc->outline_opa;
        outline_dsc->width = dsc->outline_width;
        outline_dsc->side = LTD_BORDER_SIDE_FULL;
        t->type = LTD_DRAW_TASK_TYPE_BORDER;
        ltd_draw_finalize_task_creation(layer, t);
    }

    ;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/
