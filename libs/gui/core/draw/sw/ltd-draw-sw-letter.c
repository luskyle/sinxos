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

#include "sinxos/gui/core/draw/sw/ltd-draw-sw.h"

#ifdef CONFIG_USE_SW

#include "sinxos/math/math.h"
#include "sinxos/string.h"
#include "sinxos/assert.h"
#include "sinxos/gui/core/ltd-display.h"
#include "sinxos/gui/core/misc/ltd-area.h"
#include "sinxos/gui/core/misc/ltd-style.h"
#include "sinxos/gui/core/font/ltd-font.h"
#include "sinxos/gui/core/ltd-gui-refresh.h"


static void draw_letter_cb(ltd_draw_unit_t * draw_unit, ltd_draw_glyph_dsc_t * glyph_draw_dsc, ltd_draw_fill_dsc_t * fill_draw_dsc, const ltd_area_t * fill_area);


void ltd_draw_sw_label(ltd_draw_unit_t * draw_unit, const ltd_draw_label_dsc_t * dsc, const ltd_area_t * coords)
{
    if(dsc->opa <= LTD_OPA_MIN) return;

    ;
    ltd_draw_label_iterate_characters(draw_unit, dsc, coords, draw_letter_cb);
    ;
}


static void draw_letter_cb(ltd_draw_unit_t * draw_unit, ltd_draw_glyph_dsc_t * glyph_draw_dsc,
                                                 ltd_draw_fill_dsc_t * fill_draw_dsc, const ltd_area_t * fill_area)
{
    if(glyph_draw_dsc) {
        if(glyph_draw_dsc->format == LTD_DRAW_LETTER_BITMAP_FORMAT_INVALID) {
#ifdef CONFIG_USE_FONT_PLACEHOLDER
            /* Draw a placeholder rectangle*/
            ltd_draw_border_dsc_t border_draw_dsc;
            ltd_draw_border_dsc_init(&border_draw_dsc);
            border_draw_dsc.opa = glyph_draw_dsc->opa;
            border_draw_dsc.color = glyph_draw_dsc->color;
            border_draw_dsc.width = 1;
            ltd_draw_sw_border(draw_unit, &border_draw_dsc, glyph_draw_dsc->bg_coords);
#endif
        }
        else if(glyph_draw_dsc->format == LTD_DRAW_LETTER_BITMAP_FORMAT_A8) {
            ltd_area_t mask_area = *glyph_draw_dsc->letter_coords;
            mask_area.x2 = mask_area.x1 + ltd_draw_buf_width_to_stride(ltd_area_get_width(&mask_area), LTD_COLOR_FORMAT_A8) - 1;
            ltd_draw_sw_blend_dsc_t blend_dsc;
            memset(&blend_dsc, 0, sizeof(blend_dsc));
            blend_dsc.color = glyph_draw_dsc->color;
            blend_dsc.opa = glyph_draw_dsc->opa;
            ltd_draw_buf_t * draw_buf = glyph_draw_dsc->glyph_data;
            blend_dsc.mask_buf = draw_buf->data;
            blend_dsc.mask_area = &mask_area;
            blend_dsc.mask_stride = draw_buf->header.stride;
            blend_dsc.blend_area = glyph_draw_dsc->letter_coords;
            blend_dsc.mask_res = LTD_DRAW_SW_MASK_RES_CHANGED;

            ltd_draw_sw_blend(draw_unit, &blend_dsc);
        }
    }

    if(fill_draw_dsc && fill_area) {
        ltd_draw_sw_fill(draw_unit, fill_draw_dsc, fill_area);
    }
}

#endif /*CONFIG_USE_SW*/
