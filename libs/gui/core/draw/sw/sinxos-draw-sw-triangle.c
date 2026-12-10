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

#include "sinxos/gui/core/draw/sw/sinxos-draw-sw.h"

#ifdef CONFIG_USE_SW

#include "sinxos/math/math.h"
#include "sinxos/string.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/misc/sinxos-area.h"
#include "sinxos/gui/core/misc/sinxos-color.h"
#include "sinxos/gui/core/draw/sinxos-draw-triangle.h"
#include "sinxos/gui/core/draw/sw/sinxos-draw-sw-gradient.h"

void sinxos_draw_sw_triangle(sinxos_draw_unit_t * draw_unit, const sinxos_draw_triangle_dsc_t * dsc)
{
#ifdef CONFIG_SW_COMPLEX
    sinxos_area_t tri_area;
    tri_area.x1 = (int32_t)MIN3(dsc->p[0].x, dsc->p[1].x, dsc->p[2].x);
    tri_area.y1 = (int32_t)MIN3(dsc->p[0].y, dsc->p[1].y, dsc->p[2].y);
    tri_area.x2 = (int32_t)MAX3(dsc->p[0].x, dsc->p[1].x, dsc->p[2].x);
    tri_area.y2 = (int32_t)MAX3(dsc->p[0].y, dsc->p[1].y, dsc->p[2].y);

    bool is_common;
    sinxos_area_t draw_area;
    is_common = _sinxos_area_intersect(&draw_area, &tri_area, draw_unit->clip_area);
    if(!is_common) return;

    sinxos_point_t p[3];
    /*If there is a vertical side use it as p[0] and p[1]*/
    if(dsc->p[0].x == dsc->p[1].x) {
        p[0] = sinxos_point_from_precise(&dsc->p[0]);
        p[1] = sinxos_point_from_precise(&dsc->p[1]);
        p[2] = sinxos_point_from_precise(&dsc->p[2]);
    }
    else if(dsc->p[0].x == dsc->p[2].x) {
        p[0] = sinxos_point_from_precise(&dsc->p[0]);
        p[1] = sinxos_point_from_precise(&dsc->p[2]);
        p[2] = sinxos_point_from_precise(&dsc->p[1]);
    }
    else if(dsc->p[1].x == dsc->p[2].x) {
        p[0] = sinxos_point_from_precise(&dsc->p[1]);
        p[1] = sinxos_point_from_precise(&dsc->p[2]);
        p[2] = sinxos_point_from_precise(&dsc->p[0]);
    }
    else {
        p[0] = sinxos_point_from_precise(&dsc->p[0]);
        p[1] = sinxos_point_from_precise(&dsc->p[1]);
        p[2] = sinxos_point_from_precise(&dsc->p[2]);

        /*Set the smallest y as p[0]*/
        if(p[0].y > p[1].y) sinxos_point_swap(&p[0], &p[1]);
        if(p[0].y > p[2].y) sinxos_point_swap(&p[0], &p[2]);

        /*Set the greatest y as p[1]*/
        if(p[1].y < p[2].y) sinxos_point_swap(&p[1], &p[2]);
    }

    /*Be sure p[0] is on the top*/
    if(p[0].y > p[1].y) sinxos_point_swap(&p[0], &p[1]);

    /*If right == true p[2] is on the right side of the p[0] p[1] line*/
    bool right = ((p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[1].y - p[0].y) * (p[2].x - p[0].x)) < 0;

    void * masks[4] = {0};
    sinxos_draw_sw_mask_line_param_t mask_left;
    sinxos_draw_sw_mask_line_param_t mask_right;
    sinxos_draw_sw_mask_line_param_t mask_bottom;

    sinxos_draw_sw_mask_line_points_init(&mask_left, p[0].x, p[0].y,
                                     p[1].x, p[1].y,
                                     right ? SINXOS_DRAW_SW_MASK_LINE_SIDE_RIGHT : SINXOS_DRAW_SW_MASK_LINE_SIDE_LEFT);

    sinxos_draw_sw_mask_line_points_init(&mask_right, p[0].x, p[0].y,
                                     p[2].x, p[2].y,
                                     right ? SINXOS_DRAW_SW_MASK_LINE_SIDE_LEFT : SINXOS_DRAW_SW_MASK_LINE_SIDE_RIGHT);

    if(p[1].y == p[2].y) {
        sinxos_draw_sw_mask_line_points_init(&mask_bottom, p[1].x, p[1].y,
                                         p[2].x, p[2].y, SINXOS_DRAW_SW_MASK_LINE_SIDE_TOP);
    }
    else {
        sinxos_draw_sw_mask_line_points_init(&mask_bottom, p[1].x, p[1].y,
                                         p[2].x, p[2].y,
                                         right ? SINXOS_DRAW_SW_MASK_LINE_SIDE_LEFT  : SINXOS_DRAW_SW_MASK_LINE_SIDE_RIGHT);
    }

    masks[0] = &mask_left;
    masks[1] = &mask_right;
    masks[2] = &mask_bottom;
    int32_t area_w = sinxos_area_get_width(&draw_area);
    sinxos_opa_t * mask_buf = malloc(area_w);

    sinxos_area_t blend_area = draw_area;
    blend_area.y2 = blend_area.y1;
    sinxos_draw_sw_blend_dsc_t blend_dsc;
    blend_dsc.color = dsc->bg_color;
    blend_dsc.opa = dsc->bg_opa;
    blend_dsc.mask_buf = mask_buf;
    blend_dsc.blend_area = &blend_area;
    blend_dsc.mask_area = &blend_area;
    blend_dsc.blend_mode = SINXOS_BLEND_MODE_NORMAL;
    blend_dsc.src_buf = NULL;

    sinxos_grad_dir_t grad_dir = dsc->bg_grad.dir;

    sinxos_grad_t * grad = sinxos_gradient_get(&dsc->bg_grad, sinxos_area_get_width(&tri_area), sinxos_area_get_height(&tri_area));
    sinxos_opa_t * grad_opa_map = NULL;
    if(grad && grad_dir == SINXOS_GRAD_DIR_HOR) {
        blend_dsc.src_area = &blend_area;
        blend_dsc.src_buf = grad->color_map + draw_area.x1 - tri_area.x1;
        grad_opa_map = grad->opa_map + draw_area.x1 - tri_area.x1;
        blend_dsc.src_color_format = SINXOS_COLOR_FORMAT_RGB888;
    }

    int32_t y;
    for(y = draw_area.y1; y <= draw_area.y2; y++) {
        blend_area.y1 = y;
        blend_area.y2 = y;
        memset(mask_buf, 0xff, area_w);
        blend_dsc.mask_res = sinxos_draw_sw_mask_apply(masks, mask_buf, draw_area.x1, y, area_w);
        if(grad_dir == SINXOS_GRAD_DIR_VER) {
            blend_dsc.color = grad->color_map[y - tri_area.y1];
            blend_dsc.opa = grad->opa_map[y - tri_area.y1];
            if(dsc->bg_opa < SINXOS_OPA_MAX) blend_dsc.opa = SINXOS_OPA_MIX2(blend_dsc.opa, dsc->bg_opa);
        }
        else if(grad_dir == SINXOS_GRAD_DIR_HOR) {
            if(grad_opa_map) {
                int32_t i;
                if(blend_dsc.mask_res == SINXOS_DRAW_SW_MASK_RES_CHANGED) {
                    blend_dsc.mask_buf = mask_buf;
                    for(i = 0; i < area_w; i++) {
                        if(grad_opa_map[i] < SINXOS_OPA_MAX) mask_buf[i] = SINXOS_OPA_MIX2(mask_buf[i], grad_opa_map[i]);
                    }
                }
                else if(blend_dsc.mask_res == SINXOS_DRAW_SW_MASK_RES_FULL_COVER) {
                    blend_dsc.mask_buf = grad_opa_map;
                    blend_dsc.mask_res = SINXOS_DRAW_SW_MASK_RES_CHANGED;
                }
                else if(blend_dsc.mask_res == SINXOS_DRAW_SW_MASK_RES_TRANSP) {
                    continue;
                }
            }
        }
        sinxos_draw_sw_blend(draw_unit, &blend_dsc);
    }

    free(mask_buf);
    sinxos_draw_sw_mask_free_param(&mask_bottom);
    sinxos_draw_sw_mask_free_param(&mask_left);
    sinxos_draw_sw_mask_free_param(&mask_right);

    if(grad) {
        sinxos_gradient_cleanup(grad);
    }

#else
    SINXOS_LOG_WARN("Can't draw triangles with CONFIG_SW_COMPLEX == 0");
#endif /*CONFIG_SW_COMPLEX*/
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

#endif /*CONFIG_USE_SW*/
