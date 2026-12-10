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
#include "sinxos/assert.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/draw/sw/sinxos-draw-sw-blend.h"
#include "sinxos/gui/core/draw/sw/sinxos-draw-sw-gradient.h"
#include "sinxos/gui/core/sinxos-gui-refresh.h"
#include "sinxos/gui/core/misc/sinxos-misc-text.h"
#include "sinxos/gui/core/draw/sinxos-draw-mask.h"


void sinxos_draw_sw_fill(sinxos_draw_unit_t * draw_unit, const sinxos_draw_fill_dsc_t * dsc, const sinxos_area_t * coords)
{
    if(dsc->opa <= SINXOS_OPA_MIN) return;

    sinxos_area_t bg_coords;
    sinxos_area_copy(&bg_coords, coords);

    sinxos_area_t clipped_coords;
    if(!_sinxos_area_intersect(&clipped_coords, &bg_coords, draw_unit->clip_area)) return;

    sinxos_grad_dir_t grad_dir = dsc->grad.dir;
    sinxos_color_t bg_color    = grad_dir == SINXOS_GRAD_DIR_NONE ? dsc->color : dsc->grad.stops[0].color;

    sinxos_draw_sw_blend_dsc_t blend_dsc = {0};
    blend_dsc.color = bg_color;

    /*Most simple case: just a plain rectangle*/
    if(dsc->radius == 0 && (grad_dir == SINXOS_GRAD_DIR_NONE)) {
        blend_dsc.blend_area = &bg_coords;
        blend_dsc.opa = dsc->opa;
        sinxos_draw_sw_blend(draw_unit, &blend_dsc);
        return;
    }

    /*Complex case: there is gradient, mask, or radius*/
#if !defined(CONFIG_SW_COMPLEX)
    SINXOS_LOG_WARN("Can't draw complex rectangle because CONFIG_SW_COMPLEX = 0");
#else
    sinxos_opa_t opa = dsc->opa >= SINXOS_OPA_MAX ? SINXOS_OPA_COVER : dsc->opa;

    /*Get the real radius. Can't be larger than the half of the shortest side */
    int32_t coords_bg_w = sinxos_area_get_width(&bg_coords);
    int32_t coords_bg_h = sinxos_area_get_height(&bg_coords);
    int32_t short_side = MIN2(coords_bg_w, coords_bg_h);
    int32_t rout = MIN2(dsc->radius, short_side >> 1);

    /*Add a radius mask if there is a radius*/
    int32_t clipped_w = sinxos_area_get_width(&clipped_coords);
    sinxos_opa_t * mask_buf = NULL;
    sinxos_draw_sw_mask_radius_param_t mask_rout_param;
    void * mask_list[2] = {NULL, NULL};
    if(rout > 0) {
        mask_buf = malloc(clipped_w);
        sinxos_draw_sw_mask_radius_init(&mask_rout_param, &bg_coords, rout, false);
        mask_list[0] = &mask_rout_param;
    }

    int32_t h;

    sinxos_area_t blend_area;
    blend_area.x1 = clipped_coords.x1;
    blend_area.x2 = clipped_coords.x2;

    blend_dsc.mask_buf = mask_buf;
    blend_dsc.blend_area = &blend_area;
    blend_dsc.mask_area = &blend_area;
    blend_dsc.opa = SINXOS_OPA_COVER;

    /*Get gradient if appropriate*/
    sinxos_grad_t * grad = sinxos_gradient_get(&dsc->grad, coords_bg_w, coords_bg_h);
    sinxos_opa_t * grad_opa_map = NULL;
    if(grad && grad_dir == SINXOS_GRAD_DIR_HOR) {
        blend_dsc.src_area = &blend_area;
        blend_dsc.src_buf = grad->color_map + clipped_coords.x1 - bg_coords.x1;
        bool transp = false;
        uint32_t s;
        for(s = 0; s < dsc->grad.stops_count; s++) {
            if(dsc->grad.stops[s].opa != SINXOS_OPA_COVER) {
                transp = true;
                break;
            }
        }

        if(transp) grad_opa_map = grad->opa_map + clipped_coords.x1 - bg_coords.x1;

        blend_dsc.src_color_format = SINXOS_COLOR_FORMAT_RGB888;
    }

    /* Draw the top of the rectangle line by line and mirror it to the bottom. */
    for(h = 0; h < rout; h++) {
        int32_t top_y = bg_coords.y1 + h;
        int32_t bottom_y = bg_coords.y2 - h;
        if(top_y < clipped_coords.y1 && bottom_y > clipped_coords.y2) continue;   /*This line is clipped now*/

        /* Initialize the mask to opa instead of 0xFF and blend with SINXOS_OPA_COVER.
         * It saves calculating the final opa in sinxos_draw_sw_blend*/
        memset(mask_buf, opa, clipped_w);
        blend_dsc.mask_res = sinxos_draw_sw_mask_apply(mask_list, mask_buf, blend_area.x1, top_y, clipped_w);
        if(blend_dsc.mask_res == SINXOS_DRAW_SW_MASK_RES_FULL_COVER) blend_dsc.mask_res = SINXOS_DRAW_SW_MASK_RES_CHANGED;

        bool hor_grad_processed = false;
        if(top_y >= clipped_coords.y1) {
            blend_area.y1 = top_y;
            blend_area.y2 = top_y;

            if(grad_dir == SINXOS_GRAD_DIR_VER) {
                blend_dsc.color = grad->color_map[top_y - bg_coords.y1];
                blend_dsc.opa = grad->opa_map[top_y - bg_coords.y1];
            }
            else if(grad_dir == SINXOS_GRAD_DIR_HOR) {
                hor_grad_processed = true;
                if(grad_opa_map) {
                    int32_t i;
                    for(i = 0; i < clipped_w; i++) {
                        if(grad_opa_map[i] < SINXOS_OPA_MAX) mask_buf[i] = (mask_buf[i] * grad_opa_map[i]) >> 8;
                    }
                    blend_dsc.mask_res = SINXOS_DRAW_SW_MASK_RES_CHANGED;
                }
            }
            sinxos_draw_sw_blend(draw_unit, &blend_dsc);
        }

        if(bottom_y <= clipped_coords.y2) {
            blend_area.y1 = bottom_y;
            blend_area.y2 = bottom_y;

            if(grad_dir == SINXOS_GRAD_DIR_VER) {
                blend_dsc.color = grad->color_map[bottom_y - bg_coords.y1];
                blend_dsc.opa = grad->opa_map[bottom_y - bg_coords.y1];
            }
            else if(hor_grad_processed == false && grad_dir == SINXOS_GRAD_DIR_HOR) {
                if(grad_opa_map) {
                    int32_t i;
                    for(i = 0; i < clipped_w; i++) {
                        if(grad_opa_map[i] < SINXOS_OPA_MAX) mask_buf[i] = (mask_buf[i] * grad_opa_map[i]) >> 8;
                    }
                    blend_dsc.mask_res = SINXOS_DRAW_SW_MASK_RES_CHANGED;
                }
            }
            sinxos_draw_sw_blend(draw_unit, &blend_dsc);
        }
    }

    /* Draw the center of the rectangle.*/

    /*If no gradient, the center is a simple rectangle*/
    if(grad_dir == SINXOS_GRAD_DIR_NONE) {
        blend_area.y1 = bg_coords.y1 + rout;
        blend_area.y2 = bg_coords.y2 - rout;
        blend_dsc.opa = opa;
        blend_dsc.mask_buf = NULL;
        sinxos_draw_sw_blend(draw_unit, &blend_dsc);
    }
    /*With gradient draw line by line*/
    else {
        blend_dsc.opa = opa;
        if(grad_dir == SINXOS_GRAD_DIR_VER) {
            blend_dsc.mask_res = SINXOS_DRAW_SW_MASK_RES_FULL_COVER;
        }
        else if(grad_dir == SINXOS_GRAD_DIR_HOR) {
            blend_dsc.mask_res = SINXOS_DRAW_SW_MASK_RES_CHANGED;
            blend_dsc.mask_buf = grad_opa_map;
        }

        int32_t h_end = bg_coords.y2 - rout;
        for(h = bg_coords.y1 + rout; h <= h_end; h++) {
            blend_area.y1 = h;
            blend_area.y2 = h;

            if(grad_dir == SINXOS_GRAD_DIR_VER) {
                blend_dsc.color = grad->color_map[h - bg_coords.y1];
                if(opa >= SINXOS_OPA_MAX) blend_dsc.opa = grad->opa_map[h - bg_coords.y1];
                else blend_dsc.opa = SINXOS_OPA_MIX2(grad->opa_map[h - bg_coords.y1], opa);
            }
            sinxos_draw_sw_blend(draw_unit, &blend_dsc);
        }
    }

    if(mask_buf) {
        free(mask_buf);
        sinxos_draw_sw_mask_free_param(&mask_rout_param);
    }
    if(grad) {
        sinxos_gradient_cleanup(grad);
    }

#endif
}

#endif /*CONFIG_USE_SW*/
