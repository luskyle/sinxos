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

#include "sinxos/gui/core/font/sinxos-font.h"
#include "sinxos/gui/core/misc/sinxos-misc-text.h"
#include "sinxos/log/sinxos-log.h"
#include "sinxos/string.h"
#include "sinxos/assert.h"

#ifdef CONFIG_USE_FREETYPE

#include "sinxos/gui/core/font/ft2/sinxos-ft2.h"

static sinxos_font_t* sinxos_font_msyh = NULL;

static const char* msyh_ffpath = "fonts/msyh.ttf";

void sinxos_font_init(const char* ffpath, int size)
{
    if(sinxos_font_msyh != NULL)
    {
        sinxos_freetype_font_delete(sinxos_font_msyh);
    }

    sinxos_font_msyh = sinxos_freetype_font_create(ffpath == NULL ? msyh_ffpath : ffpath, SINXOS_FREETYPE_FONT_RENDER_MODE_BITMAP, size, SINXOS_FREETYPE_FONT_STYLE_NORMAL);
}

sinxos_font_t* sinxos_get_default_font()
{
    return sinxos_font_msyh;
}

sinxos_font_t* sinxos_font_create(const char* ffpath, int fontsize)
{
    return sinxos_freetype_font_create(ffpath == NULL ? msyh_ffpath : ffpath, SINXOS_FREETYPE_FONT_RENDER_MODE_BITMAP, fontsize, SINXOS_FREETYPE_FONT_STYLE_NORMAL);
}

#endif

const void * sinxos_font_get_glyph_bitmap(sinxos_font_glyph_dsc_t * g_dsc, uint32_t letter,
                                      sinxos_draw_buf_t * draw_buf)
{
    const sinxos_font_t * font_p = g_dsc->resolved_font;
    assert(font_p);
    return font_p->get_glyph_bitmap(g_dsc, letter, draw_buf);
}

bool sinxos_font_get_glyph_dsc(const sinxos_font_t * font_p, sinxos_font_glyph_dsc_t * dsc_out, uint32_t letter, uint32_t letter_next)
{

    assert(font_p);
    assert(dsc_out);

#ifdef CONFIG_USE_FONT_PLACEHOLDER
    const sinxos_font_t * placeholder_font = NULL;
#endif

    const sinxos_font_t * f = font_p;

    dsc_out->resolved_font = NULL;

    while(f) {
        bool found = f->get_glyph_dsc(f, dsc_out, letter, f->kerning == SINXOS_FONT_KERNING_NONE ? 0 : letter_next);
        if(found) {
            if(!dsc_out->is_placeholder) {
                dsc_out->resolved_font = f;
                return true;
            }
#ifdef CONFIG_USE_FONT_PLACEHOLDER
            else if(placeholder_font == NULL) {
                placeholder_font = f;
            }
#endif
        }
        f = f->fallback;
    }

#ifdef CONFIG_USE_FONT_PLACEHOLDER
    if(placeholder_font != NULL) {
        placeholder_font->get_glyph_dsc(placeholder_font, dsc_out, letter,
                                        placeholder_font->kerning == SINXOS_FONT_KERNING_NONE ? 0 : letter_next);
        dsc_out->resolved_font = placeholder_font;
        return true;
    }
#endif

#ifdef CONFIG_USE_FONT_PLACEHOLDER
    dsc_out->box_w = font_p->line_height / 2;
    dsc_out->adv_w = dsc_out->box_w + 2;
#else
    dsc_out->box_w = 0;
    dsc_out->adv_w = 0;
#endif

    dsc_out->resolved_font = NULL;
    dsc_out->box_h = font_p->line_height;
    dsc_out->ofs_x = 0;
    dsc_out->ofs_y = 0;
    dsc_out->bpp   = 1;
    dsc_out->is_placeholder = true;

    return false;
}

uint16_t sinxos_font_get_glyph_width(const sinxos_font_t * font, uint32_t letter, uint32_t letter_next)
{
    assert(font);
    sinxos_font_glyph_dsc_t g;

    /*Return zero if letter is marker*/
    if(_sinxos_text_is_marker(letter)) return 0;

    sinxos_font_get_glyph_dsc(font, &g, letter, letter_next);
    return g.adv_w;
}

void sinxos_font_set_kerning(sinxos_font_t * font, sinxos_font_kerning_t kerning)
{
    assert(font);
    font->kerning = kerning;
}