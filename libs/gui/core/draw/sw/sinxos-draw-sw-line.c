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

#include "sinxos/stdbool.h"
#include "sinxos/gui/core/draw/sw/ltd-draw-sw.h"

#ifdef CONFIG_USE_SW

#include "sinxos/math/math.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/ltd-gui-refresh.h"
#include "sinxos/stdlib.h"

static void draw_line_skew(ltd_draw_unit_t * draw_unit, const ltd_draw_line_dsc_t * dsc);
static void draw_line_hor(ltd_draw_unit_t * draw_unit, const ltd_draw_line_dsc_t * dsc);
static void draw_line_ver(ltd_draw_unit_t * draw_unit, const ltd_draw_line_dsc_t * dsc);


void ltd_draw_sw_line(ltd_draw_unit_t * draw_unit, const ltd_draw_line_dsc_t * dsc)
{
    if(dsc->width == 0) return;
    if(dsc->opa <= LTD_OPA_MIN) return;

    if(dsc->p1.x == dsc->p2.x && dsc->p1.y == dsc->p2.y) return;

    ltd_area_t clip_line;
    clip_line.x1 = (int32_t)MIN2(dsc->p1.x, dsc->p2.x) - dsc->width / 2;
    clip_line.x2 = (int32_t)MAX2(dsc->p1.x, dsc->p2.x) + dsc->width / 2;
    clip_line.y1 = (int32_t)MIN2(dsc->p1.y, dsc->p2.y) - dsc->width / 2;
    clip_line.y2 = (int32_t)MAX2(dsc->p1.y, dsc->p2.y) + dsc->width / 2;

    bool is_common;
    is_common = _ltd_area_intersect(&clip_line, &clip_line, draw_unit->clip_area);
    if(!is_common) return;

    ;
    if(dsc->p1.y == dsc->p2.y) draw_line_hor(draw_unit, dsc);
    else if(dsc->p1.x == dsc->p2.x) draw_line_ver(draw_unit, dsc);
    else draw_line_skew(draw_unit, dsc);

    if(dsc->round_end || dsc->round_start) {
        ltd_draw_fill_dsc_t cir_dsc;
        ltd_draw_fill_dsc_init(&cir_dsc);
        cir_dsc.color = dsc->color;
        cir_dsc.radius = LTD_RADIUS_CIRCLE;
        cir_dsc.opa = dsc->opa;

        int32_t r = (dsc->width >> 1);
        int32_t r_corr = (dsc->width & 1) ? 0 : 1;
        ltd_area_t cir_area;

        if(dsc->round_start) {
            cir_area.x1 = (int32_t)dsc->p1.x - r;
            cir_area.y1 = (int32_t)dsc->p1.y - r;
            cir_area.x2 = (int32_t)dsc->p1.x + r - r_corr;
            cir_area.y2 = (int32_t)dsc->p1.y + r - r_corr ;
            ltd_draw_sw_fill(draw_unit, &cir_dsc, &cir_area);
        }

        if(dsc->round_end) {
            cir_area.x1 = (int32_t)dsc->p2.x - r;
            cir_area.y1 = (int32_t)dsc->p2.y - r;
            cir_area.x2 = (int32_t)dsc->p2.x + r - r_corr;
            cir_area.y2 = (int32_t)dsc->p2.y + r - r_corr ;
            ltd_draw_sw_fill(draw_unit, &cir_dsc, &cir_area);
        }
    }
    ;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/
static void draw_line_hor(ltd_draw_unit_t * draw_unit, const ltd_draw_line_dsc_t * dsc)
{
    int32_t w = dsc->width - 1;
    int32_t w_half0 = w >> 1;
    int32_t w_half1 = w_half0 + (w & 0x1); /*Compensate rounding error*/

    ltd_area_t blend_area;
    blend_area.x1 = (int32_t)MIN2(dsc->p1.x, dsc->p2.x);
    blend_area.x2 = (int32_t)MAX2(dsc->p1.x, dsc->p2.x)  - 1;
    blend_area.y1 = (int32_t)dsc->p1.y - w_half1;
    blend_area.y2 = (int32_t)dsc->p1.y + w_half0;

    bool is_common;
    is_common = _ltd_area_intersect(&blend_area, &blend_area, draw_unit->clip_area);
    if(!is_common) return;

    bool dashed = dsc->dash_gap && dsc->dash_width;

    ltd_draw_sw_blend_dsc_t blend_dsc;
    memset(&blend_dsc, 0, sizeof(blend_dsc));
    blend_dsc.blend_area = &blend_area;
    blend_dsc.color = dsc->color;
    blend_dsc.opa = dsc->opa;

    /*If there is no mask then simply draw a rectangle*/
    if(!dashed) {
        ltd_draw_sw_blend(draw_unit, &blend_dsc);
    }
#ifdef CONFIG_SW_COMPLEX
    /*If there other mask apply it*/
    else {

        int32_t blend_area_w = ltd_area_get_width(&blend_area);

        int32_t y2 = blend_area.y2;
        blend_area.y2 = blend_area.y1;

        int32_t dash_start = blend_area.x1 % (dsc->dash_gap + dsc->dash_width);

        ltd_opa_t * mask_buf = malloc(blend_area_w);
        blend_dsc.mask_buf = mask_buf;
        blend_dsc.mask_area = &blend_area;
        blend_dsc.mask_res = LTD_DRAW_SW_MASK_RES_CHANGED;
        int32_t h;
        for(h = blend_area.y1; h <= y2; h++) {
            memset(mask_buf, 0xff, blend_area_w);

            int32_t dash_cnt = dash_start;
            int32_t i;
            for(i = 0; i < blend_area_w; i++, dash_cnt++) {
                if(dash_cnt <= dsc->dash_width) {
                    int16_t diff = dsc->dash_width - dash_cnt;
                    i += diff;
                    dash_cnt += diff;
                }
                else if(dash_cnt >= dsc->dash_gap + dsc->dash_width) {
                    dash_cnt = 0;
                }
                else {
                    mask_buf[i] = 0x00;
                }

                blend_dsc.mask_res = LTD_DRAW_SW_MASK_RES_CHANGED;
            }

            ltd_draw_sw_blend(draw_unit, &blend_dsc);

            blend_area.y1++;
            blend_area.y2++;
        }
        free(mask_buf);
    }
#endif /*CONFIG_SW_COMPLEX*/
}

static void draw_line_ver(ltd_draw_unit_t * draw_unit, const ltd_draw_line_dsc_t * dsc)
{
    int32_t w = dsc->width - 1;
    int32_t w_half0 = w >> 1;
    int32_t w_half1 = w_half0 + (w & 0x1); /*Compensate rounding error*/

    ltd_area_t blend_area;
    blend_area.x1 = (int32_t)dsc->p1.x - w_half1;
    blend_area.x2 = (int32_t)dsc->p1.x + w_half0;
    blend_area.y1 = (int32_t)MIN2(dsc->p1.y, dsc->p2.y);
    blend_area.y2 = (int32_t)MAX2(dsc->p1.y, dsc->p2.y) - 1;

    bool is_common;
    is_common = _ltd_area_intersect(&blend_area, &blend_area, draw_unit->clip_area);
    if(!is_common) return;

    bool dashed = dsc->dash_gap && dsc->dash_width;

    ltd_draw_sw_blend_dsc_t blend_dsc;
    memset(&blend_dsc, 0, sizeof(blend_dsc));
    blend_dsc.blend_area = &blend_area;
    blend_dsc.color = dsc->color;
    blend_dsc.opa = dsc->opa;

    /*If there is no mask then simply draw a rectangle*/
    if(!dashed) {
        ltd_draw_sw_blend(draw_unit, &blend_dsc);
    }

#ifdef CONFIG_SW_COMPLEX
    /*If there other mask apply it*/
    else {
        int32_t draw_area_w = ltd_area_get_width(&blend_area);

        int32_t y2 = blend_area.y2;
        blend_area.y2 = blend_area.y1;

        ltd_opa_t * mask_buf = malloc(draw_area_w);
        blend_dsc.mask_buf = mask_buf;
        blend_dsc.mask_area = &blend_area;
        blend_dsc.mask_res = LTD_DRAW_SW_MASK_RES_CHANGED;
        int32_t dash_start = (blend_area.y1) % (dsc->dash_gap + dsc->dash_width);

        int32_t dash_cnt = dash_start;

        int32_t h;
        for(h = blend_area.y1; h <= y2; h++) {
            memset(mask_buf, 0xff, draw_area_w);

            if(dash_cnt > dsc->dash_width) {
                blend_dsc.mask_res = LTD_DRAW_SW_MASK_RES_TRANSP;
            }
            else {
                blend_dsc.mask_res = LTD_DRAW_SW_MASK_RES_FULL_COVER;
            }

            if(dash_cnt >= dsc->dash_gap + dsc->dash_width) {
                dash_cnt = 0;
            }
            dash_cnt ++;

            ltd_draw_sw_blend(draw_unit, &blend_dsc);

            blend_area.y1++;
            blend_area.y2++;
        }
        free(mask_buf);
    }
#endif /*CONFIG_SW_COMPLEX*/
}

static void draw_line_skew(ltd_draw_unit_t * draw_unit, const ltd_draw_line_dsc_t * dsc)
{
#ifdef CONFIG_SW_COMPLEX
    /*Keep the great y in p1*/
    ltd_point_t p1;
    ltd_point_t p2;
    if(dsc->p1.y < dsc->p2.y) {
        p1 = ltd_point_from_precise(&dsc->p1);
        p2 = ltd_point_from_precise(&dsc->p2);
    }
    else {
        p1 = ltd_point_from_precise(&dsc->p2);
        p2 = ltd_point_from_precise(&dsc->p1);
    }

    int32_t xdiff = p2.x - p1.x;
    int32_t ydiff = p2.y - p1.y;
    bool flat = abs(xdiff) > abs(ydiff);

    static const uint8_t wcorr[] = {
        128, 128, 128, 129, 129, 130, 130, 131,
        132, 133, 134, 135, 137, 138, 140, 141,
        143, 145, 147, 149, 151, 153, 155, 158,
        160, 162, 165, 167, 170, 173, 175, 178,
        181,
    };

    int32_t w = dsc->width;
    int32_t wcorr_i = 0;
    if(flat) wcorr_i = (abs(ydiff) << 5) / abs(xdiff);
    else wcorr_i = (abs(xdiff) << 5) / abs(ydiff);

    w = (w * wcorr[wcorr_i] + 63) >> 7;     /*+ 63 for rounding*/
    int32_t w_half0 = w >> 1;
    int32_t w_half1 = w_half0 + (w & 0x1); /*Compensate rounding error*/

    ltd_area_t blend_area;
    blend_area.x1 = MIN2(p1.x, p2.x) - w;
    blend_area.x2 = MAX2(p1.x, p2.x) + w;
    blend_area.y1 = MIN2(p1.y, p2.y) - w;
    blend_area.y2 = MAX2(p1.y, p2.y) + w;

    /*Get the union of `coords` and `clip`*/
    /*`clip` is already truncated to the `draw_buf` size
     *in 'ltd_refr_area' function*/
    bool is_common = _ltd_area_intersect(&blend_area, &blend_area, draw_unit->clip_area);
    if(is_common == false) return;

    ltd_draw_sw_mask_line_param_t mask_left_param;
    ltd_draw_sw_mask_line_param_t mask_right_param;
    ltd_draw_sw_mask_line_param_t mask_top_param;
    ltd_draw_sw_mask_line_param_t mask_bottom_param;

    void * masks[5] = {&mask_left_param, & mask_right_param, NULL, NULL, NULL};

    if(flat) {
        if(xdiff > 0) {
            ltd_draw_sw_mask_line_points_init(&mask_left_param, p1.x, p1.y - w_half0, p2.x, p2.y - w_half0,
                                             LTD_DRAW_SW_MASK_LINE_SIDE_LEFT);
            ltd_draw_sw_mask_line_points_init(&mask_right_param, p1.x, p1.y + w_half1, p2.x, p2.y + w_half1,
                                             LTD_DRAW_SW_MASK_LINE_SIDE_RIGHT);
        }
        else {
            ltd_draw_sw_mask_line_points_init(&mask_left_param, p1.x, p1.y + w_half1, p2.x, p2.y + w_half1,
                                             LTD_DRAW_SW_MASK_LINE_SIDE_LEFT);
            ltd_draw_sw_mask_line_points_init(&mask_right_param, p1.x, p1.y - w_half0, p2.x, p2.y - w_half0,
                                             LTD_DRAW_SW_MASK_LINE_SIDE_RIGHT);
        }
    }
    else {
        ltd_draw_sw_mask_line_points_init(&mask_left_param, p1.x + w_half1, p1.y, p2.x + w_half1, p2.y,
                                         LTD_DRAW_SW_MASK_LINE_SIDE_LEFT);
        ltd_draw_sw_mask_line_points_init(&mask_right_param, p1.x - w_half0, p1.y, p2.x - w_half0, p2.y,
                                         LTD_DRAW_SW_MASK_LINE_SIDE_RIGHT);

    }

    /*Use the normal vector for the endings*/

    if(!dsc->raw_end) {
        ltd_draw_sw_mask_line_points_init(&mask_top_param, p1.x, p1.y, p1.x - ydiff, p1.y + xdiff,
                                         LTD_DRAW_SW_MASK_LINE_SIDE_BOTTOM);
        ltd_draw_sw_mask_line_points_init(&mask_bottom_param, p2.x, p2.y, p2.x - ydiff, p2.y + xdiff,
                                         LTD_DRAW_SW_MASK_LINE_SIDE_TOP);
        masks[2] = &mask_top_param;
        masks[3] = &mask_bottom_param;
    }

    /*The real draw area is around the line.
     *It's easy to calculate with steep lines, but the area can be very wide with very flat lines.
     *So deal with it only with steep lines.*/
    int32_t draw_area_w = ltd_area_get_width(&blend_area);

    /*Draw the background line by line*/
    int32_t h;
    uint32_t hor_res = (uint32_t)ltd_display_get_horizontal_resolution(ltd_refresh_get_display());
    size_t mask_buf_size = MIN2(ltd_area_get_size(&blend_area), hor_res);
    ltd_opa_t * mask_buf = malloc(mask_buf_size);

    int32_t y2 = blend_area.y2;
    blend_area.y2 = blend_area.y1;

    uint32_t mask_p = 0;
    memset(mask_buf, 0xff, mask_buf_size);

    ltd_draw_sw_blend_dsc_t blend_dsc;
    memset(&blend_dsc, 0, sizeof(blend_dsc));
    blend_dsc.blend_area = &blend_area;
    blend_dsc.color = dsc->color;
    blend_dsc.opa = dsc->opa;
    blend_dsc.mask_buf = mask_buf;
    blend_dsc.mask_area = &blend_area;

    /*Fill the first row with 'color'*/
    for(h = blend_area.y1; h <= y2; h++) {
        blend_dsc.mask_res = ltd_draw_sw_mask_apply(masks, &mask_buf[mask_p], blend_area.x1, h, draw_area_w);
        if(blend_dsc.mask_res == LTD_DRAW_SW_MASK_RES_TRANSP) {
            memset(&mask_buf[mask_p], 0, draw_area_w);
        }

        mask_p += draw_area_w;
        if((uint32_t) mask_p + draw_area_w < mask_buf_size) {
            blend_area.y2 ++;
        }
        else {
            blend_dsc.mask_res = LTD_DRAW_SW_MASK_RES_CHANGED;
            ltd_draw_sw_blend(draw_unit, &blend_dsc);

            blend_area.y1 = blend_area.y2 + 1;
            blend_area.y2 = blend_area.y1;
            mask_p = 0;
            memset(mask_buf, 0xff, mask_buf_size);
        }
    }

    /*Flush the last part*/
    if(blend_area.y1 != blend_area.y2) {
        blend_area.y2--;
        blend_dsc.mask_res = LTD_DRAW_SW_MASK_RES_CHANGED;
        ltd_draw_sw_blend(draw_unit, &blend_dsc);
    }

    free(mask_buf);

    ltd_draw_sw_mask_free_param(&mask_left_param);
    ltd_draw_sw_mask_free_param(&mask_right_param);
    if(!dsc->raw_end) {
        ltd_draw_sw_mask_free_param(&mask_top_param);
        ltd_draw_sw_mask_free_param(&mask_bottom_param);
    }
#else
    LTD_LOG_WARN("Can't draw skewed line with CONFIG_SW_COMPLEX == 0");
#endif /*CONFIG_SW_COMPLEX*/
}

#endif /*CONFIG_USE_SW*/
