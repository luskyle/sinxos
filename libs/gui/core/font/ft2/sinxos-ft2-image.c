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
#include "sinxos/gui/core/draw/sinxos-draw-buf.h"
#include "sinxos/gui/core/misc/sinxos-color.h"

#ifdef CONFIG_USE_FREETYPE

typedef struct _sinxos_freetype_image_cache_data_t
{
    FT_UInt glyph_index;
    uint32_t size;

    sinxos_draw_buf_t *draw_buf;
} sinxos_freetype_image_cache_data_t;


static const void *freetype_get_glyph_bitmap_cb(sinxos_font_glyph_dsc_t *g_dsc, uint32_t unicode_letter, sinxos_draw_buf_t *draw_buf);

static bool freetype_image_create_cb(sinxos_freetype_image_cache_data_t *data, void *user_data);

static void freetype_image_free_cb(sinxos_freetype_image_cache_data_t *node, void *user_data);

static sinxos_cache_compare_res_t freetype_image_compare_cb(const sinxos_freetype_image_cache_data_t *lhs, const sinxos_freetype_image_cache_data_t *rhs);

static void freetype_image_release_cb(const sinxos_font_t *font, sinxos_font_glyph_dsc_t *g_dsc);

sinxos_cache_t *sinxos_freetype_create_draw_data_image(void)
{
    sinxos_cache_ops_t ops = {
        .compare_cb = (sinxos_cache_compare_cb_t)freetype_image_compare_cb,
        .create_cb = (sinxos_cache_create_cb_t)freetype_image_create_cb,
        .free_cb = (sinxos_cache_free_cb_t)freetype_image_free_cb,
    };

    sinxos_cache_t *draw_data_cache = sinxos_cache_create(&sinxos_cache_class_lru_rb_count, sizeof(sinxos_freetype_image_cache_data_t),
                                                  CONFIG_FREETYPE_CACHE_FT_GLYPH_CNT, ops);

    return draw_data_cache;
}

void sinxos_freetype_set_cbs_image_font(sinxos_freetype_font_dsc_t *dsc)
{
    SINXOS_ASSERT_FREETYPE_FONT_DSC(dsc);
    dsc->font.get_glyph_bitmap = freetype_get_glyph_bitmap_cb;
    dsc->font.release_glyph = freetype_image_release_cb;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static const void *freetype_get_glyph_bitmap_cb(sinxos_font_glyph_dsc_t *g_dsc,
                                                uint32_t unicode_letter,
                                                sinxos_draw_buf_t *draw_buf)
{
    const sinxos_font_t *font = g_dsc->resolved_font;
    sinxos_freetype_font_dsc_t *dsc = (sinxos_freetype_font_dsc_t *)font->dsc;
    SINXOS_ASSERT_FREETYPE_FONT_DSC(dsc);

    FT_Face face = dsc->cache_node->face;
    FT_UInt charmap_index = FT_Get_Charmap_Index(face->charmap);
    FT_UInt glyph_index = FTC_CMapCache_Lookup(dsc->context->cmap_cache, dsc->face_id, charmap_index, unicode_letter);

    sinxos_cache_t *cache = dsc->cache_node->draw_data_cache;

    sinxos_freetype_image_cache_data_t search_key = {
        .glyph_index = glyph_index,
        .size = dsc->size,
    };

    sinxos_cache_entry_t *entry = sinxos_cache_acquire_or_create(cache, &search_key, dsc);

    g_dsc->entry = entry;
    sinxos_freetype_image_cache_data_t *cache_node = sinxos_cache_entry_get_data(entry);

    return cache_node->draw_buf;
}

static void freetype_image_release_cb(const sinxos_font_t *font, sinxos_font_glyph_dsc_t *g_dsc)
{
    assert(font);
    sinxos_freetype_font_dsc_t *dsc = (sinxos_freetype_font_dsc_t *)font->dsc;
    sinxos_cache_release(dsc->cache_node->draw_data_cache, g_dsc->entry, NULL);
    g_dsc->entry = NULL;
}

/*-----------------
 * Cache Callbacks
 *----------------*/

static bool freetype_image_create_cb(sinxos_freetype_image_cache_data_t *data, void *user_data)
{
    sinxos_freetype_font_dsc_t *dsc = (sinxos_freetype_font_dsc_t *)user_data;

    FT_Error error;

    FT_Face face = dsc->cache_node->face;
    FT_Set_Pixel_Sizes(face, 0, dsc->size);
    error = FT_Load_Glyph(face, data->glyph_index, FT_LOAD_RENDER | FT_LOAD_TARGET_NORMAL);
    if (error)
    {
        FT_ERROR_MSG("FT_Load_Glyph", error);
        return FALSE;
    }
    error = FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL);
    if (error)
    {
        FT_ERROR_MSG("FT_Render_Glyph", error);
        return FALSE;
    }

    FT_Glyph glyph;
    error = FT_Get_Glyph(face->glyph, &glyph);
    if (error)
    {
        FT_ERROR_MSG("FT_Get_Glyph", error);
        return FALSE;
    }

    FT_BitmapGlyph glyph_bitmap = (FT_BitmapGlyph)glyph;

    uint16_t box_h = glyph_bitmap->bitmap.rows;  /*Height of the bitmap in [px]*/
    uint16_t box_w = glyph_bitmap->bitmap.width; /*Width of the bitmap in [px]*/

    uint32_t stride = sinxos_draw_buf_width_to_stride(box_w, SINXOS_COLOR_FORMAT_A8);
    data->draw_buf = sinxos_draw_buf_create(box_w, box_h, SINXOS_COLOR_FORMAT_A8, stride);

    // if (data->draw_buf != NULL)
    // {
    //     for (int y = 0; y < box_h; ++y)
    //     {
    //         memcpy((uint8_t *)(data->draw_buf->data) + y * stride, glyph_bitmap->bitmap.buffer + y * box_w,
    //                   box_w);
    //     }
    // }

    for (int y = 0; y < box_h; ++y)
    {
        memcpy((uint8_t *)(data->draw_buf->data) + y * stride, glyph_bitmap->bitmap.buffer + y * box_w,
                    box_w);
    }

    FT_Done_Glyph(glyph);

    return TRUE;
}
static void freetype_image_free_cb(sinxos_freetype_image_cache_data_t *data, void *user_data)
{
    sinxos_draw_buf_destroy(data->draw_buf);
}
static sinxos_cache_compare_res_t freetype_image_compare_cb(const sinxos_freetype_image_cache_data_t *lhs,
                                                        const sinxos_freetype_image_cache_data_t *rhs)
{
    if (lhs->glyph_index != rhs->glyph_index)
    {
        return lhs->glyph_index > rhs->glyph_index ? 1 : -1;
    }
    if (lhs->size != rhs->size)
    {
        return lhs->size > rhs->size ? 1 : -1;
    }
    return 0;
}

#endif /*CONFIG_USE_FREETYPE*/
