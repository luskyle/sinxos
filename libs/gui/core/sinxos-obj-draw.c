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

#include "sinxos/gui/core/sinxos-obj-draw.h"
#include "sinxos/gui/core/sinxos-display.h"
#include "sinxos/string.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/stdlib.h"
#include "sinxos/gui/core/sinxos-obj.h"


#define MY_CLASS &sinxos_obj_class


void sinxos_obj_init_draw_rect_dsc(sinxos_obj_t * obj, uint32_t part, sinxos_draw_rect_dsc_t * draw_dsc)
{
    draw_dsc->base.obj = obj;
    draw_dsc->base.part = part;

    sinxos_opa_t opa = sinxos_obj_get_style_opa_recursive(obj, part);
    if(part != SINXOS_PART_MAIN) {
        if(opa <= SINXOS_OPA_MIN) {
            draw_dsc->bg_opa = SINXOS_OPA_TRANSP;
            draw_dsc->bg_image_opa = SINXOS_OPA_TRANSP;
            draw_dsc->border_opa = SINXOS_OPA_TRANSP;
            draw_dsc->outline_opa = SINXOS_OPA_TRANSP;
            draw_dsc->shadow_opa = SINXOS_OPA_TRANSP;
            return;
        }
    }

    draw_dsc->radius = sinxos_obj_get_style_radius(obj, part);

    if(draw_dsc->bg_opa != SINXOS_OPA_TRANSP) {
        draw_dsc->bg_opa = sinxos_obj_get_style_bg_opa(obj, part);
        if(draw_dsc->bg_opa > SINXOS_OPA_MIN) {
            draw_dsc->bg_color = sinxos_obj_get_style_bg_color_filtered(obj, part);
            const sinxos_grad_dsc_t * grad = sinxos_obj_get_style_bg_grad(obj, part);
            if(grad && grad->dir != SINXOS_GRAD_DIR_NONE) {
                memcpy(&draw_dsc->bg_grad, grad, sizeof(*grad));
            }
            else {
                draw_dsc->bg_grad.dir = sinxos_obj_get_style_bg_grad_dir(obj, part);
                if(draw_dsc->bg_grad.dir != SINXOS_GRAD_DIR_NONE) {
                    draw_dsc->bg_grad.stops[0].color = sinxos_obj_get_style_bg_color_filtered(obj, part);
                    draw_dsc->bg_grad.stops[1].color = sinxos_obj_get_style_bg_grad_color_filtered(obj, part);
                    draw_dsc->bg_grad.stops[0].frac = sinxos_obj_get_style_bg_main_stop(obj, part);
                    draw_dsc->bg_grad.stops[1].frac = sinxos_obj_get_style_bg_grad_stop(obj, part);
                    draw_dsc->bg_grad.stops[0].opa = sinxos_obj_get_style_bg_main_opa(obj, part);
                    draw_dsc->bg_grad.stops[1].opa = sinxos_obj_get_style_bg_grad_opa(obj, part);
                }
            }
        }
    }

    if(draw_dsc->border_opa != SINXOS_OPA_TRANSP) {
        draw_dsc->border_width = sinxos_obj_get_style_border_width(obj, part);
        if(draw_dsc->border_width) {
            draw_dsc->border_opa = sinxos_obj_get_style_border_opa(obj, part);
            if(draw_dsc->border_opa > SINXOS_OPA_MIN) {
                draw_dsc->border_side = sinxos_obj_get_style_border_side(obj, part);
                draw_dsc->border_color = sinxos_obj_get_style_border_color_filtered(obj, part);
            }
        }
    }

    if(draw_dsc->outline_opa != SINXOS_OPA_TRANSP) {
        draw_dsc->outline_width = sinxos_obj_get_style_outline_width(obj, part);
        if(draw_dsc->outline_width) {
            draw_dsc->outline_opa = sinxos_obj_get_style_outline_opa(obj, part);
            if(draw_dsc->outline_opa > SINXOS_OPA_MIN) {
                draw_dsc->outline_pad = sinxos_obj_get_style_outline_pad(obj, part);
                draw_dsc->outline_color = sinxos_obj_get_style_outline_color_filtered(obj, part);
            }
        }
    }

    if(draw_dsc->bg_image_opa != SINXOS_OPA_TRANSP) {
        draw_dsc->bg_image_src = sinxos_obj_get_style_bg_image_src(obj, part);
        if(draw_dsc->bg_image_src) {
            draw_dsc->bg_image_opa = sinxos_obj_get_style_bg_image_opa(obj, part);
            if(draw_dsc->bg_image_opa > SINXOS_OPA_MIN) {
                if(sinxos_image_src_get_type(draw_dsc->bg_image_src) == SINXOS_IMAGE_SRC_SYMBOL) {
                    draw_dsc->bg_image_symbol_font = sinxos_obj_get_style_text_font(obj, part);
                    draw_dsc->bg_image_recolor = sinxos_obj_get_style_text_color_filtered(obj, part);
                }
                else {
                    draw_dsc->bg_image_recolor = sinxos_obj_get_style_bg_image_recolor_filtered(obj, part);
                    draw_dsc->bg_image_recolor_opa = sinxos_obj_get_style_bg_image_recolor_opa(obj, part);
                    draw_dsc->bg_image_tiled = sinxos_obj_get_style_bg_image_tiled(obj, part);
                }
            }
        }
    }

    if(draw_dsc->shadow_opa) {
        draw_dsc->shadow_width = sinxos_obj_get_style_shadow_width(obj, part);
        if(draw_dsc->shadow_width) {
            if(draw_dsc->shadow_opa > SINXOS_OPA_MIN) {
                draw_dsc->shadow_opa = sinxos_obj_get_style_shadow_opa(obj, part);
                if(draw_dsc->shadow_opa > SINXOS_OPA_MIN) {
                    draw_dsc->shadow_offset_x = sinxos_obj_get_style_shadow_offset_x(obj, part);
                    draw_dsc->shadow_offset_y = sinxos_obj_get_style_shadow_offset_y(obj, part);
                    draw_dsc->shadow_spread = sinxos_obj_get_style_shadow_spread(obj, part);
                    draw_dsc->shadow_color = sinxos_obj_get_style_shadow_color_filtered(obj, part);
                }
            }
        }
    }

    if(opa < SINXOS_OPA_MAX) {
        draw_dsc->bg_opa = SINXOS_OPA_MIX2(draw_dsc->bg_opa, opa);
        draw_dsc->bg_image_opa = SINXOS_OPA_MIX2(draw_dsc->bg_image_opa, opa);
        draw_dsc->border_opa = SINXOS_OPA_MIX2(draw_dsc->border_opa, opa);
        draw_dsc->shadow_opa = SINXOS_OPA_MIX2(draw_dsc->shadow_opa, opa);
        draw_dsc->outline_opa = SINXOS_OPA_MIX2(draw_dsc->outline_opa, opa);
    }
}

void sinxos_obj_init_draw_label_dsc(sinxos_obj_t * obj, uint32_t part, sinxos_draw_label_dsc_t * draw_dsc)
{
    draw_dsc->base.obj = obj;
    draw_dsc->base.part = part;

    draw_dsc->opa = sinxos_obj_get_style_text_opa(obj, part);
    if(draw_dsc->opa <= SINXOS_OPA_MIN) return;

    sinxos_opa_t opa = sinxos_obj_get_style_opa_recursive(obj, part);
    if(opa < SINXOS_OPA_MAX) {
        draw_dsc->opa = SINXOS_OPA_MIX2(draw_dsc->opa, opa);
    }
    if(draw_dsc->opa <= SINXOS_OPA_MIN) return;

    draw_dsc->color = sinxos_obj_get_style_text_color_filtered(obj, part);
    draw_dsc->letter_space = sinxos_obj_get_style_text_letter_space(obj, part);
    draw_dsc->line_space = sinxos_obj_get_style_text_line_space(obj, part);
    draw_dsc->decor = sinxos_obj_get_style_text_decor(obj, part);
    if(part != SINXOS_PART_MAIN) draw_dsc->blend_mode = sinxos_obj_get_style_blend_mode(obj, part);

    draw_dsc->font = sinxos_obj_get_style_text_font(obj, part);

#ifdef CONFIG_USE_BIDI
    draw_dsc->bidi_dir = sinxos_obj_get_style_base_dir(obj, SINXOS_PART_MAIN);
#endif

    draw_dsc->align = sinxos_obj_get_style_text_align(obj, part);
}

void sinxos_obj_init_draw_image_dsc(sinxos_obj_t * obj, uint32_t part, sinxos_draw_image_dsc_t * draw_dsc)
{
    draw_dsc->base.obj = obj;
    draw_dsc->base.part = part;

    draw_dsc->opa = sinxos_obj_get_style_image_opa(obj, part);
    if(draw_dsc->opa <= SINXOS_OPA_MIN) return;

    sinxos_opa_t opa = sinxos_obj_get_style_opa_recursive(obj, part);
    if(opa < SINXOS_OPA_MAX) {
        draw_dsc->opa = SINXOS_OPA_MIX2(draw_dsc->opa, opa);
    }
    if(draw_dsc->opa <= SINXOS_OPA_MIN) return;

    draw_dsc->rotation = 0;
    draw_dsc->scale_x = SINXOS_SCALE_NONE;
    draw_dsc->scale_y = SINXOS_SCALE_NONE;
    draw_dsc->pivot.x = sinxos_area_get_width(&obj->coords) / 2;
    draw_dsc->pivot.y = sinxos_area_get_height(&obj->coords) / 2;

    draw_dsc->recolor_opa = sinxos_obj_get_style_image_recolor_opa(obj, part);
    draw_dsc->recolor = sinxos_obj_get_style_image_recolor_filtered(obj, part);

    if(part != SINXOS_PART_MAIN) draw_dsc->blend_mode = sinxos_obj_get_style_blend_mode(obj, part);
}

void sinxos_obj_init_draw_line_dsc(sinxos_obj_t * obj, uint32_t part, sinxos_draw_line_dsc_t * draw_dsc)
{
    draw_dsc->base.obj = obj;
    draw_dsc->base.part = part;

    draw_dsc->opa = sinxos_obj_get_style_line_opa(obj, part);
    if(draw_dsc->opa <= SINXOS_OPA_MIN)  return;

    sinxos_opa_t opa = sinxos_obj_get_style_opa_recursive(obj, part);
    if(opa < SINXOS_OPA_MAX) {
        draw_dsc->opa = SINXOS_OPA_MIX2(draw_dsc->opa, opa);
    }
    if(draw_dsc->opa <= SINXOS_OPA_MIN) return;

    draw_dsc->width = sinxos_obj_get_style_line_width(obj, part);
    if(draw_dsc->width == 0) return;

    draw_dsc->color = sinxos_obj_get_style_line_color_filtered(obj, part);

    draw_dsc->dash_width = sinxos_obj_get_style_line_dash_width(obj, part);
    if(draw_dsc->dash_width) {
        draw_dsc->dash_gap = sinxos_obj_get_style_line_dash_gap(obj, part);
    }

    draw_dsc->round_start = sinxos_obj_get_style_line_rounded(obj, part);
    draw_dsc->round_end = draw_dsc->round_start;

    if(part != SINXOS_PART_MAIN) draw_dsc->blend_mode = sinxos_obj_get_style_blend_mode(obj, part);
}

void sinxos_obj_init_draw_arc_dsc(sinxos_obj_t * obj, uint32_t part, sinxos_draw_arc_dsc_t * draw_dsc)
{
    draw_dsc->base.obj = obj;
    draw_dsc->base.part = part;

    draw_dsc->width = sinxos_obj_get_style_arc_width(obj, part);
    if(draw_dsc->width == 0) return;

    draw_dsc->opa = sinxos_obj_get_style_arc_opa(obj, part);
    if(draw_dsc->opa <= SINXOS_OPA_MIN)  return;

    sinxos_opa_t opa = sinxos_obj_get_style_opa_recursive(obj, part);
    if(opa < SINXOS_OPA_MAX) {
        draw_dsc->opa = SINXOS_OPA_MIX2(draw_dsc->opa, opa);
    }
    if(draw_dsc->opa <= SINXOS_OPA_MIN) return;

    draw_dsc->color = sinxos_obj_get_style_arc_color_filtered(obj, part);
    draw_dsc->img_src = sinxos_obj_get_style_arc_image_src(obj, part);

    draw_dsc->rounded = sinxos_obj_get_style_arc_rounded(obj, part);
}

int32_t sinxos_obj_calculate_ext_draw_size(sinxos_obj_t * obj, uint32_t part)
{
    int32_t s = 0;

    int32_t sh_width = sinxos_obj_get_style_shadow_width(obj, part);
    if(sh_width) {
        sinxos_opa_t sh_opa = sinxos_obj_get_style_shadow_opa(obj, part);
        if(sh_opa > SINXOS_OPA_MIN) {
            sh_width = sh_width / 2 + 1;    /*The blur adds only half width*/
            sh_width += sinxos_obj_get_style_shadow_spread(obj, part);
            int32_t sh_ofs_x = sinxos_obj_get_style_shadow_offset_x(obj, part);
            int32_t sh_ofs_y = sinxos_obj_get_style_shadow_offset_y(obj, part);
            sh_width += MAX2(abs(sh_ofs_x), abs(sh_ofs_y));
            s = MAX2(s, sh_width);
        }
    }

    int32_t outline_width = sinxos_obj_get_style_outline_width(obj, part);
    if(outline_width) {
        sinxos_opa_t outline_opa = sinxos_obj_get_style_outline_opa(obj, part);
        if(outline_opa > SINXOS_OPA_MIN) {
            int32_t outline_pad = sinxos_obj_get_style_outline_pad(obj, part);
            s = MAX2(s, outline_pad + outline_width);
        }
    }

    int32_t w = sinxos_obj_get_style_transform_width(obj, part);
    int32_t h = sinxos_obj_get_style_transform_height(obj, part);
    int32_t wh = MAX2(w, h);
    if(wh > 0) s += wh;

    return s;
}

void sinxos_obj_refresh_ext_draw_size(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    int32_t s_old = _sinxos_obj_get_ext_draw_size(obj);
    int32_t s_new = 0;
    sinxos_obj_send_event(obj, GUI_EVENT_REFR_EXT_DRAW_SIZE, &s_new);

    if(s_new != s_old) sinxos_obj_invalidate(obj);

    /*Store the result if the special attrs already allocated*/
    if(obj->spec_attr) {
        obj->spec_attr->ext_draw_size = s_new;
    }
    /*Allocate spec. attrs. only if the result is not zero.
     *Zero is the default value if the spec. attr. are not defined.*/
    else if(s_new != 0) {
        sinxos_obj_allocate_spec_attr(obj);
        obj->spec_attr->ext_draw_size = s_new;
    }

    if(s_new != s_old) sinxos_obj_invalidate(obj);
}

int32_t _sinxos_obj_get_ext_draw_size(const sinxos_obj_t * obj)
{
    if(obj->spec_attr) return obj->spec_attr->ext_draw_size;
    else return 0;
}

sinxos_layer_type_t _sinxos_obj_get_layer_type(const sinxos_obj_t * obj)
{

    if(obj->spec_attr) return (sinxos_layer_type_t)obj->spec_attr->layer_type;
    else return SINXOS_LAYER_TYPE_NONE;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/
