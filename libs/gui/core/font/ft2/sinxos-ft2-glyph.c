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

#include "sinxos/gui/core/font/ft2/sinxos-ft2-private.h"
#include "sinxos/stdbool.h"

#ifdef CONFIG_USE_FREETYPE

#define SINXOS_FREETYPE_GLYPH_DSC_CACHE_SIZE (CONFIG_FREETYPE_CACHE_FT_GLYPH_CNT * 2)

typedef struct _sinxos_freetype_glyph_cache_data_t {
    uint32_t unicode;
    uint32_t size;

    sinxos_font_glyph_dsc_t glyph_dsc;
} sinxos_freetype_glyph_cache_data_t;


static bool freetype_get_glyph_dsc_cb(const sinxos_font_t * font, sinxos_font_glyph_dsc_t * g_dsc, uint32_t unicode_letter, uint32_t unicode_letter_next);

static bool freetype_glyph_create_cb(sinxos_freetype_glyph_cache_data_t * data, void * user_data);

static void freetype_glyph_free_cb(sinxos_freetype_glyph_cache_data_t * data, void * user_data);

static sinxos_cache_compare_res_t freetype_glyph_compare_cb(const sinxos_freetype_glyph_cache_data_t * lhs, const sinxos_freetype_glyph_cache_data_t * rhs);

sinxos_cache_t * sinxos_freetype_create_glyph_cache(void)
{
    sinxos_cache_ops_t ops = {
        .create_cb = (sinxos_cache_create_cb_t)freetype_glyph_create_cb,
        .free_cb = (sinxos_cache_free_cb_t)freetype_glyph_free_cb,
        .compare_cb = (sinxos_cache_compare_cb_t)freetype_glyph_compare_cb,
    };

    sinxos_cache_t * glyph_cache = sinxos_cache_create(&sinxos_cache_class_lru_rb_count, sizeof(sinxos_freetype_glyph_cache_data_t), SINXOS_FREETYPE_GLYPH_DSC_CACHE_SIZE, ops);

    return glyph_cache;
}

void sinxos_freetype_set_cbs_glyph(sinxos_freetype_font_dsc_t * dsc)
{
    SINXOS_ASSERT_FREETYPE_FONT_DSC(dsc);
    dsc->font.get_glyph_dsc = freetype_get_glyph_dsc_cb;
}

static bool freetype_get_glyph_dsc_cb(const sinxos_font_t * font, sinxos_font_glyph_dsc_t * g_dsc, uint32_t unicode_letter, uint32_t unicode_letter_next)
{
    assert(font);
    assert(g_dsc);

    if(unicode_letter < 0x20) {
        g_dsc->adv_w = 0;
        g_dsc->box_h = 0;
        g_dsc->box_w = 0;
        g_dsc->ofs_x = 0;
        g_dsc->ofs_y = 0;
        g_dsc->bpp = 0;
        return TRUE;
    }

    sinxos_freetype_font_dsc_t * dsc = (sinxos_freetype_font_dsc_t *)font->dsc;
    SINXOS_ASSERT_FREETYPE_FONT_DSC(dsc);

    sinxos_freetype_glyph_cache_data_t search_key = {
        .unicode = unicode_letter,
        .size = dsc->size,
    };

    sinxos_cache_t * glyph_cache = dsc->cache_node->glyph_cache;

    sinxos_cache_entry_t * entry = sinxos_cache_acquire_or_create(glyph_cache, &search_key, dsc);
    if(entry == NULL) {
        SINXOS_LOG_ERROR("glyph lookup failed for unicode = 0x%" PRIx32, unicode_letter);
        return FALSE;
    }
    sinxos_freetype_glyph_cache_data_t * data = sinxos_cache_entry_get_data(entry);
    *g_dsc = data->glyph_dsc;

    if((dsc->style & SINXOS_FREETYPE_FONT_STYLE_ITALIC) && (unicode_letter_next == '\0')) {
        g_dsc->adv_w = g_dsc->box_w + g_dsc->ofs_x;
    }

    g_dsc->entry = NULL;

    sinxos_cache_release(glyph_cache, entry, NULL);
    return TRUE;
}

/*-----------------
 * Cache Callbacks
 *----------------*/

static bool freetype_glyph_create_cb(sinxos_freetype_glyph_cache_data_t * data, void * user_data)
{
    sinxos_freetype_font_dsc_t * dsc = (sinxos_freetype_font_dsc_t *)user_data;

    FT_Error error;

    sinxos_font_glyph_dsc_t * dsc_out = &data->glyph_dsc;

    FT_Face face = dsc->cache_node->face;
    FT_UInt charmap_index = FT_Get_Charmap_Index(face->charmap);
    FT_UInt glyph_index = FTC_CMapCache_Lookup(dsc->context->cmap_cache, dsc->face_id, charmap_index, data->unicode);

    FT_Set_Pixel_Sizes(face, 0, dsc->size);
    error = FT_Load_Glyph(face, glyph_index,  FT_LOAD_COMPUTE_METRICS | FT_LOAD_NO_BITMAP);
    if(error) {
        FT_ERROR_MSG("FT_Load_Glyph", error);
        return FALSE;
    }

    FT_GlyphSlot glyph = face->glyph;

    if(dsc->render_mode == SINXOS_FREETYPE_FONT_RENDER_MODE_OUTLINE) {
        dsc_out->adv_w = FT_F26DOT6_TO_INT(glyph->metrics.horiAdvance);
        dsc_out->box_h = FT_F26DOT6_TO_INT(glyph->metrics.height);          /*Height of the bitmap in [px]*/
        dsc_out->box_w = FT_F26DOT6_TO_INT(glyph->metrics.width);           /*Width of the bitmap in [px]*/
        dsc_out->ofs_x = FT_F26DOT6_TO_INT(glyph->metrics.horiBearingX);    /*X offset of the bitmap in [pf]*/
        dsc_out->ofs_y = FT_F26DOT6_TO_INT(glyph->metrics.horiBearingY -
                                           glyph->metrics.height);          /*Y offset of the bitmap measured from the as line*/
        dsc_out->bpp = SINXOS_VECFONT_BPP; /*Bit per pixel: 1/2/4/8*/
    }
    else if(dsc->render_mode == SINXOS_FREETYPE_FONT_RENDER_MODE_BITMAP) {
        FT_Bitmap * glyph_bitmap = &face->glyph->bitmap;

        dsc_out->adv_w = FT_F26DOT6_TO_INT(glyph->advance.x);        /*Width of the glyph in [pf]*/
        dsc_out->box_h = glyph_bitmap->rows;                         /*Height of the bitmap in [px]*/
        dsc_out->box_w = glyph_bitmap->width;                        /*Width of the bitmap in [px]*/
        dsc_out->ofs_x = glyph->bitmap_left;                         /*X offset of the bitmap in [pf]*/
        dsc_out->ofs_y = glyph->bitmap_top -
                         dsc_out->box_h;                             /*Y offset of the bitmap measured from the as line*/
        dsc_out->bpp = 8; /*Bit per pixel: 1/2/4/8*/
    }

    dsc_out->is_placeholder = glyph_index == 0;
    dsc_out->glyph_index = glyph_index;

    return TRUE;
}
static void freetype_glyph_free_cb(sinxos_freetype_glyph_cache_data_t * data, void * user_data)
{
}
static sinxos_cache_compare_res_t freetype_glyph_compare_cb(const sinxos_freetype_glyph_cache_data_t * lhs,
                                                        const sinxos_freetype_glyph_cache_data_t * rhs)
{
    if(lhs->unicode != rhs->unicode) {
        return lhs->unicode > rhs->unicode ? 1 : -1;
    }
    if(lhs->size != rhs->size) {
        return lhs->size > rhs->size ? 1 : -1;
    }
    return 0;
}

#endif /*CONFIG_USE_FREETYPE*/
