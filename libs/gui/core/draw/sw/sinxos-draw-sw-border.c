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
#include "sinxos/gui/core/misc/sinxos-misc-text.h"
#include "sinxos/gui/core/sinxos-gui-refresh.h"
#include "sinxos/gui/core/draw/sinxos-draw-mask.h"


#define SPLIT_LIMIT             50

static void draw_border_complex(sinxos_draw_unit_t * draw_unit, const sinxos_area_t * outer_area, const sinxos_area_t * inner_area, int32_t rout, int32_t rin, sinxos_color_t color, sinxos_opa_t opa);

static void draw_border_simple(sinxos_draw_unit_t * draw_unit, const sinxos_area_t * outer_area, const sinxos_area_t * inner_area, sinxos_color_t color, sinxos_opa_t opa);


void sinxos_draw_sw_border(sinxos_draw_unit_t * draw_unit, const sinxos_draw_border_dsc_t * dsc, const sinxos_area_t * coords)
{
    if(dsc->opa <= SINXOS_OPA_MIN) return;
    if(dsc->width == 0) return;
    if(dsc->side == SINXOS_BORDER_SIDE_NONE) return;

    int32_t coords_w = sinxos_area_get_width(coords);
    int32_t coords_h = sinxos_area_get_height(coords);
    int32_t rout = dsc->radius;
    int32_t short_side = MIN2(coords_w, coords_h);
    if(rout > short_side >> 1) rout = short_side >> 1;

    /*Get the inner area*/
    sinxos_area_t area_inner;
    sinxos_area_copy(&area_inner, coords);
    area_inner.x1 += ((dsc->side & SINXOS_BORDER_SIDE_LEFT) ? dsc->width : - (dsc->width + rout));
    area_inner.x2 -= ((dsc->side & SINXOS_BORDER_SIDE_RIGHT) ? dsc->width : - (dsc->width + rout));
    area_inner.y1 += ((dsc->side & SINXOS_BORDER_SIDE_TOP) ? dsc->width : - (dsc->width + rout));
    area_inner.y2 -= ((dsc->side & SINXOS_BORDER_SIDE_BOTTOM) ? dsc->width : - (dsc->width + rout));

    int32_t rin = rout - dsc->width;
    if(rin < 0) rin = 0;

    if(rout == 0 && rin == 0) {
        draw_border_simple(draw_unit, coords, &area_inner, dsc->color, dsc->opa);
    }
    else {
        draw_border_complex(draw_unit, coords, &area_inner, rout, rin, dsc->color, dsc->opa);
    }

}

/**********************
 *   STATIC FUNCTIONS
 **********************/

void draw_border_complex(sinxos_draw_unit_t * draw_unit, const sinxos_area_t * outer_area, const sinxos_area_t * inner_area,
                         int32_t rout, int32_t rin, sinxos_color_t color, sinxos_opa_t opa)
{
#ifdef CONFIG_SW_COMPLEX
    /*Get clipped draw area which is the real draw area.
     *It is always the same or inside `coords`*/
    sinxos_area_t draw_area;
    if(!_sinxos_area_intersect(&draw_area, outer_area, draw_unit->clip_area)) return;
    int32_t draw_area_w = sinxos_area_get_width(&draw_area);

    sinxos_draw_sw_blend_dsc_t blend_dsc;
    memset(&blend_dsc, 0, sizeof(blend_dsc));
    sinxos_opa_t * mask_buf = malloc(draw_area_w);
    blend_dsc.mask_buf = mask_buf;

    void * mask_list[3] = {0};

    /*Create mask for the inner mask*/
    sinxos_draw_sw_mask_radius_param_t mask_rin_param;
    sinxos_draw_sw_mask_radius_init(&mask_rin_param, inner_area, rin, true);
    mask_list[0] = &mask_rin_param;

    /*Create mask for the outer area*/
    sinxos_draw_sw_mask_radius_param_t mask_rout_param;
    if(rout > 0) {
        sinxos_draw_sw_mask_radius_init(&mask_rout_param, outer_area, rout, false);
        mask_list[1] = &mask_rout_param;
    }

    int32_t h;
    sinxos_area_t blend_area;
    blend_dsc.blend_area = &blend_area;
    blend_dsc.mask_area = &blend_area;
    blend_dsc.color = color;
    blend_dsc.opa = opa;

    /*Calculate the x and y coordinates where the straight parts area is*/
    sinxos_area_t core_area;
    core_area.x1 = MAX2(outer_area->x1 + rout, inner_area->x1);
    core_area.x2 = MIN2(outer_area->x2 - rout, inner_area->x2);
    core_area.y1 = MAX2(outer_area->y1 + rout, inner_area->y1);
    core_area.y2 = MIN2(outer_area->y2 - rout, inner_area->y2);
    int32_t core_w = sinxos_area_get_width(&core_area);

    bool top_side = outer_area->y1 <= inner_area->y1;
    bool bottom_side = outer_area->y2 >= inner_area->y2;

    /*No masks*/
    bool left_side = outer_area->x1 <= inner_area->x1;
    bool right_side = outer_area->x2 >= inner_area->x2;

    bool split_hor = true;
    if(left_side && right_side && top_side && bottom_side &&
       core_w < SPLIT_LIMIT) {
        split_hor = false;
    }

    blend_dsc.mask_res = SINXOS_DRAW_SW_MASK_RES_FULL_COVER;
    /*Draw the straight lines first if they are long enough*/
    if(top_side && split_hor) {
        blend_area.x1 = core_area.x1;
        blend_area.x2 = core_area.x2;
        blend_area.y1 = outer_area->y1;
        blend_area.y2 = inner_area->y1 - 1;
        sinxos_draw_sw_blend(draw_unit, &blend_dsc);
    }

    if(bottom_side && split_hor) {
        blend_area.x1 = core_area.x1;
        blend_area.x2 = core_area.x2;
        blend_area.y1 = inner_area->y2 + 1;
        blend_area.y2 = outer_area->y2;
        sinxos_draw_sw_blend(draw_unit, &blend_dsc);
    }

    /*If the border is very thick and the vertical sides overlap horizontally draw a single rectangle*/
    if(inner_area->x1 >= inner_area->x2 && left_side && right_side) {
        blend_area.x1 = outer_area->x1;
        blend_area.x2 = outer_area->x2;
        blend_area.y1 = core_area.y1;
        blend_area.y2 = core_area.y2;
        sinxos_draw_sw_blend(draw_unit, &blend_dsc);
    }
    else {
        if(left_side) {
            blend_area.x1 = outer_area->x1;
            blend_area.x2 = inner_area->x1 - 1;
            blend_area.y1 = core_area.y1;
            blend_area.y2 = core_area.y2;
            sinxos_draw_sw_blend(draw_unit, &blend_dsc);
        }

        if(right_side) {
            blend_area.x1 = inner_area->x2 + 1;
            blend_area.x2 = outer_area->x2;
            blend_area.y1 = core_area.y1;
            blend_area.y2 = core_area.y2;
            sinxos_draw_sw_blend(draw_unit, &blend_dsc);
        }
    }

    /*Draw the corners*/
    int32_t blend_w;

    /*Left and right corner together if they are close to each other*/
    if(!split_hor) {
        /*Calculate the top corner and mirror it to the bottom*/
        blend_area.x1 = draw_area.x1;
        blend_area.x2 = draw_area.x2;
        int32_t max_h = MAX2(rout, inner_area->y1 - outer_area->y1);
        for(h = 0; h < max_h; h++) {
            int32_t top_y = outer_area->y1 + h;
            int32_t bottom_y = outer_area->y2 - h;
            if(top_y < draw_area.y1 && bottom_y > draw_area.y2) continue;   /*This line is clipped now*/

            memset(mask_buf, 0xff, draw_area_w);
            blend_dsc.mask_res = sinxos_draw_sw_mask_apply(mask_list, mask_buf, blend_area.x1, top_y, draw_area_w);

            if(top_y >= draw_area.y1) {
                blend_area.y1 = top_y;
                blend_area.y2 = top_y;
                sinxos_draw_sw_blend(draw_unit, &blend_dsc);
            }

            if(bottom_y <= draw_area.y2) {
                blend_area.y1 = bottom_y;
                blend_area.y2 = bottom_y;
                sinxos_draw_sw_blend(draw_unit, &blend_dsc);
            }
        }
    }
    else {
        /*Left corners*/
        blend_area.x1 = draw_area.x1;
        blend_area.x2 = MIN2(draw_area.x2, core_area.x1 - 1);
        blend_w = sinxos_area_get_width(&blend_area);
        if(blend_w > 0) {
            if(left_side || top_side) {
                for(h = draw_area.y1; h < core_area.y1; h++) {
                    blend_area.y1 = h;
                    blend_area.y2 = h;

                    memset(mask_buf, 0xff, blend_w);
                    blend_dsc.mask_res = sinxos_draw_sw_mask_apply(mask_list, mask_buf, blend_area.x1, h, blend_w);
                    sinxos_draw_sw_blend(draw_unit, &blend_dsc);
                }
            }

            if(left_side || bottom_side) {
                for(h = core_area.y2 + 1; h <= draw_area.y2; h++) {
                    blend_area.y1 = h;
                    blend_area.y2 = h;

                    memset(mask_buf, 0xff, blend_w);
                    blend_dsc.mask_res = sinxos_draw_sw_mask_apply(mask_list, mask_buf, blend_area.x1, h, blend_w);
                    sinxos_draw_sw_blend(draw_unit, &blend_dsc);
                }
            }
        }

        /*Right corners*/
        blend_area.x1 = MAX2(draw_area.x1, blend_area.x2 + 1);    /*To not overlap with the left side*/
        blend_area.x1 = MAX2(draw_area.x1, core_area.x2 + 1);

        blend_area.x2 = draw_area.x2;
        blend_w = sinxos_area_get_width(&blend_area);

        if(blend_w > 0) {
            if(right_side || top_side) {
                for(h = draw_area.y1; h < core_area.y1; h++) {
                    blend_area.y1 = h;
                    blend_area.y2 = h;

                    memset(mask_buf, 0xff, blend_w);
                    blend_dsc.mask_res = sinxos_draw_sw_mask_apply(mask_list, mask_buf, blend_area.x1, h, blend_w);
                    sinxos_draw_sw_blend(draw_unit, &blend_dsc);
                }
            }

            if(right_side || bottom_side) {
                for(h = core_area.y2 + 1; h <= draw_area.y2; h++) {
                    blend_area.y1 = h;
                    blend_area.y2 = h;

                    memset(mask_buf, 0xff, blend_w);
                    blend_dsc.mask_res = sinxos_draw_sw_mask_apply(mask_list, mask_buf, blend_area.x1, h, blend_w);
                    sinxos_draw_sw_blend(draw_unit, &blend_dsc);
                }
            }
        }
    }

    sinxos_draw_sw_mask_free_param(&mask_rin_param);
    if(rout > 0) sinxos_draw_sw_mask_free_param(&mask_rout_param);
    free(mask_buf);

#endif /*CONFIG_SW_COMPLEX*/
}
static void draw_border_simple(sinxos_draw_unit_t * draw_unit, const sinxos_area_t * outer_area, const sinxos_area_t * inner_area,
                               sinxos_color_t color, sinxos_opa_t opa)
{
    sinxos_area_t a;
    sinxos_draw_sw_blend_dsc_t blend_dsc;
    memset(&blend_dsc, 0, sizeof(sinxos_draw_sw_blend_dsc_t));
    blend_dsc.blend_area = &a;
    blend_dsc.color = color;
    blend_dsc.opa = opa;

    bool top_side = outer_area->y1 <= inner_area->y1;
    bool bottom_side = outer_area->y2 >= inner_area->y2;
    bool left_side = outer_area->x1 <= inner_area->x1;
    bool right_side = outer_area->x2 >= inner_area->x2;

    /*Top*/
    a.x1 = outer_area->x1;
    a.x2 = outer_area->x2;
    a.y1 = outer_area->y1;
    a.y2 = inner_area->y1 - 1;
    if(top_side) {
        sinxos_draw_sw_blend(draw_unit, &blend_dsc);
    }

    /*Bottom*/
    a.y1 = inner_area->y2 + 1;
    a.y2 = outer_area->y2;
    if(bottom_side) {
        sinxos_draw_sw_blend(draw_unit, &blend_dsc);
    }

    /*Left*/
    a.x1 = outer_area->x1;
    a.x2 = inner_area->x1 - 1;
    a.y1 = (top_side) ? inner_area->y1 : outer_area->y1;
    a.y2 = (bottom_side) ? inner_area->y2 : outer_area->y2;
    if(left_side) {
        sinxos_draw_sw_blend(draw_unit, &blend_dsc);
    }

    /*Right*/
    a.x1 = inner_area->x2 + 1;
    a.x2 = outer_area->x2;
    if(right_side) {
        sinxos_draw_sw_blend(draw_unit, &blend_dsc);
    }
}

#endif /*CONFIG_USE_SW*/
