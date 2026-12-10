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

#include "sinxos/gui/core/font/ltd-font.h"
#include "sinxos/gui/core/misc/ltd-misc-text.h"
#include "sinxos/log/ltd-log.h"
#include "sinxos/string.h"
#include "sinxos/assert.h"

#ifdef CONFIG_USE_FREETYPE

#include "sinxos/gui/core/font/ft2/ltd-ft2.h"

static ltd_font_t* ltd_font_msyh = NULL;

static const char* msyh_ffpath = "fonts/msyh.ttf";

void ltd_font_init(const char* ffpath, int size)
{
    if(ltd_font_msyh != NULL)
    {
        ltd_freetype_font_delete(ltd_font_msyh);
    }

    ltd_font_msyh = ltd_freetype_font_create(ffpath == NULL ? msyh_ffpath : ffpath, LTD_FREETYPE_FONT_RENDER_MODE_BITMAP, size, LTD_FREETYPE_FONT_STYLE_NORMAL);
}

ltd_font_t* ltd_get_default_font()
{
    return ltd_font_msyh;
}

ltd_font_t* ltd_font_create(const char* ffpath, int fontsize)
{
    return ltd_freetype_font_create(ffpath == NULL ? msyh_ffpath : ffpath, LTD_FREETYPE_FONT_RENDER_MODE_BITMAP, fontsize, LTD_FREETYPE_FONT_STYLE_NORMAL);
}

#endif

const void * ltd_font_get_glyph_bitmap(ltd_font_glyph_dsc_t * g_dsc, uint32_t letter,
                                      ltd_draw_buf_t * draw_buf)
{
    const ltd_font_t * font_p = g_dsc->resolved_font;
    assert(font_p);
    return font_p->get_glyph_bitmap(g_dsc, letter, draw_buf);
}

bool ltd_font_get_glyph_dsc(const ltd_font_t * font_p, ltd_font_glyph_dsc_t * dsc_out, uint32_t letter, uint32_t letter_next)
{

    assert(font_p);
    assert(dsc_out);

#ifdef CONFIG_USE_FONT_PLACEHOLDER
    const ltd_font_t * placeholder_font = NULL;
#endif

    const ltd_font_t * f = font_p;

    dsc_out->resolved_font = NULL;

    while(f) {
        bool found = f->get_glyph_dsc(f, dsc_out, letter, f->kerning == LTD_FONT_KERNING_NONE ? 0 : letter_next);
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
                                        placeholder_font->kerning == LTD_FONT_KERNING_NONE ? 0 : letter_next);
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

uint16_t ltd_font_get_glyph_width(const ltd_font_t * font, uint32_t letter, uint32_t letter_next)
{
    assert(font);
    ltd_font_glyph_dsc_t g;

    /*Return zero if letter is marker*/
    if(_ltd_text_is_marker(letter)) return 0;

    ltd_font_get_glyph_dsc(font, &g, letter, letter_next);
    return g.adv_w;
}

void ltd_font_set_kerning(ltd_font_t * font, ltd_font_kerning_t kerning)
{
    assert(font);
    font->kerning = kerning;
}