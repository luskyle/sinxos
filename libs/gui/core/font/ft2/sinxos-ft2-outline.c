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

#include "sinxos/gui/core/font/ft2/sinxos-ft2.h"
#include "sinxos/gui/core/font/ft2/sinxos-ft2-private.h"
#include "sinxos/stdbool.h"
#include "sinxos/sys/types.h"
#include "sinxos/assert.h"
#include "sinxos/log/sinxos-log.h"
#include "sinxos/gui/events/sinxos-base-event.h"

#ifdef CONFIG_USE_FREETYPE


typedef struct _sinxos_freetype_outline_node_t {
    FT_UInt glyph_index;
    sinxos_freetype_outline_t outline;
} sinxos_freetype_outline_node_t;

static sinxos_freetype_outline_t outline_create(sinxos_freetype_context_t * ctx, FT_Face face, FT_UInt glyph_index, uint32_t size, uint32_t strength);

static bool outline_delete(sinxos_freetype_context_t * ctx, sinxos_freetype_outline_t outline);

static const void * freetype_get_glyph_bitmap_cb(sinxos_font_glyph_dsc_t * g_dsc, uint32_t unicode_letter, sinxos_draw_buf_t * draw_buf);

static void freetype_release_glyph_cb(const sinxos_font_t * font, sinxos_font_glyph_dsc_t * g_dsc);

static sinxos_cache_entry_t * sinxos_freetype_outline_lookup(sinxos_freetype_font_dsc_t * dsc, uint32_t unicode_letter);

/*glyph dsc cache lru callbacks*/
static bool freetype_glyph_outline_create_cb(sinxos_freetype_outline_node_t * node, sinxos_freetype_font_dsc_t * dsc);

static void freetype_glyph_outline_free_cb(sinxos_freetype_outline_node_t * node, sinxos_freetype_font_dsc_t * dsc);

static sinxos_cache_compare_res_t freetype_glyph_outline_cmp_cb(const sinxos_freetype_outline_node_t * node_a, const sinxos_freetype_outline_node_t * node_b);


sinxos_cache_t * sinxos_freetype_create_draw_data_outline(void)
{
    sinxos_cache_ops_t glyph_outline_cache_ops = {
        .create_cb = (sinxos_cache_create_cb_t)freetype_glyph_outline_create_cb,
        .free_cb = (sinxos_cache_free_cb_t)freetype_glyph_outline_free_cb,
        .compare_cb = (sinxos_cache_compare_cb_t)freetype_glyph_outline_cmp_cb,
    };

    sinxos_cache_t * draw_data_cache = sinxos_cache_create(&sinxos_cache_class_lru_rb_count, sizeof(sinxos_freetype_outline_node_t),
                                                   CONFIG_FREETYPE_CACHE_FT_GLYPH_CNT,
                                                   glyph_outline_cache_ops);

    return draw_data_cache;
}

void sinxos_freetype_set_cbs_outline_font(sinxos_freetype_font_dsc_t * dsc)
{
    SINXOS_ASSERT_FREETYPE_FONT_DSC(dsc);
    dsc->font.get_glyph_bitmap = freetype_get_glyph_bitmap_cb;
    dsc->font.release_glyph = freetype_release_glyph_cb;
}

void sinxos_freetype_outline_add_event(sinxos_event_cb_t event_cb, sinxos_gui_event_code_t filter, void * user_data)
{
    sinxos_freetype_context_t * ctx = sinxos_freetype_get_context();

    ctx->event_cb = event_cb;
}

uint32_t sinxos_freetype_outline_get_scale(const sinxos_font_t * font)
{
    assert(font);
    const sinxos_freetype_font_dsc_t * dsc = font->dsc;
    SINXOS_ASSERT_FREETYPE_FONT_DSC(dsc);

    return FT_INT_TO_F26DOT6(dsc->size) / dsc->cache_node->ref_size;
}

bool sinxos_freetype_is_outline_font(const sinxos_font_t * font)
{
    assert(font);
    const sinxos_freetype_font_dsc_t * dsc = font->dsc;
    if(!SINXOS_FREETYPE_FONT_DSC_HAS_MAGIC_NUM(dsc)) {
        return false;
    }

    return dsc->render_mode == SINXOS_FREETYPE_FONT_RENDER_MODE_OUTLINE;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

/*-------------------
 *   OUTLINE CACHE
 *------------------*/

static bool freetype_glyph_outline_create_cb(sinxos_freetype_outline_node_t * node, sinxos_freetype_font_dsc_t * dsc)
{
    sinxos_freetype_outline_t outline;
    outline = outline_create(dsc->context,
                             dsc->cache_node->face,
                             node->glyph_index,
                             dsc->cache_node->ref_size,
                             dsc->style & SINXOS_FREETYPE_FONT_STYLE_BOLD ? 1 : 0);

    if(!outline) {
        return false;
    }

    SINXOS_LOG_INFO("glyph_index = 0x%" PRIx32, (uint32_t)node->glyph_index);

    node->outline = outline;
    return true;
}

static void freetype_glyph_outline_free_cb(sinxos_freetype_outline_node_t * node, sinxos_freetype_font_dsc_t * dsc)
{
    sinxos_freetype_outline_t outline = node->outline;
    sinxos_freetype_context_t * ctx = sinxos_freetype_get_context();
    outline_delete(ctx, outline);
}

static sinxos_cache_compare_res_t freetype_glyph_outline_cmp_cb(const sinxos_freetype_outline_node_t * node_a,
                                                            const sinxos_freetype_outline_node_t * node_b)
{
    if(node_a->glyph_index == node_b->glyph_index) {
        return 0;
    }
    return node_a->glyph_index > node_b->glyph_index ? 1 : -1;
}

static const void * freetype_get_glyph_bitmap_cb(sinxos_font_glyph_dsc_t * g_dsc,
                                                 uint32_t unicode_letter,
                                                 sinxos_draw_buf_t * draw_buf)
{
    const sinxos_font_t * font = g_dsc->resolved_font;
    sinxos_freetype_font_dsc_t * dsc = (sinxos_freetype_font_dsc_t *)font->dsc;
    SINXOS_ASSERT_FREETYPE_FONT_DSC(dsc);
    sinxos_cache_entry_t * entry = sinxos_freetype_outline_lookup(dsc, unicode_letter);
    if(entry == NULL) {
        return NULL;
    }
    sinxos_freetype_outline_node_t * node = sinxos_cache_entry_get_data(entry);

    g_dsc->entry = entry;

    return node ? node->outline : NULL;
}

static void freetype_release_glyph_cb(const sinxos_font_t * font, sinxos_font_glyph_dsc_t * g_dsc)
{
    assert(font);
    sinxos_freetype_font_dsc_t * dsc = (sinxos_freetype_font_dsc_t *)font->dsc;

    if(g_dsc->entry == NULL) {
        return;
    }
    sinxos_cache_release(dsc->cache_node->draw_data_cache, g_dsc->entry, NULL);
    g_dsc->entry = NULL;
}

static sinxos_cache_entry_t * sinxos_freetype_outline_lookup(sinxos_freetype_font_dsc_t * dsc, uint32_t unicode_letter)
{
    sinxos_freetype_cache_node_t * cache_node = dsc->cache_node;

    FT_UInt charmap_index = FT_Get_Charmap_Index(cache_node->face->charmap);
    FT_UInt glyph_index = FTC_CMapCache_Lookup(dsc->context->cmap_cache, dsc->face_id, charmap_index, unicode_letter);

    sinxos_freetype_outline_node_t tmp_node;
    tmp_node.glyph_index = glyph_index;

    sinxos_cache_entry_t * entry = sinxos_cache_acquire_or_create(cache_node->draw_data_cache, &tmp_node, dsc);
    if(!entry) {
        SINXOS_LOG_ERROR("glyph outline lookup failed for glyph_index = 0x%" PRIx32, (uint32_t)glyph_index);
        return NULL;
    }
    return entry;
}

static void ft_vector_to_sinxos_vector(sinxos_freetype_outline_vector_t * dest, const FT_Vector * src)
{
    dest->x = src ? src->x : 0;
    dest->y = src ? src->y : 0;
}

static bool outline_send_event(sinxos_freetype_context_t * ctx, sinxos_gui_event_code_t code,
                                      sinxos_freetype_outline_event_param_t * param)
{
    if(!ctx->event_cb) {
        SINXOS_LOG_ERROR("event_cb is not set");
        return false;
    }

    sinxos_event_t e;
    memset(&e, 0, sizeof(e));
    e.code = code;
    e.param = param;
    e.user_data = NULL;

    ctx->event_cb(&e);

    return true;
}

static bool outline_push_point(
    sinxos_freetype_outline_t outline,
    sinxos_freetype_outline_type_t type,
    const FT_Vector * control1,
    const FT_Vector * control2,
    const FT_Vector * to)
{
    sinxos_freetype_context_t * ctx = sinxos_freetype_get_context();

    sinxos_freetype_outline_event_param_t param;
    memset(&param, 0, sizeof(param));
    param.outline = outline;
    param.type = type;
    ft_vector_to_sinxos_vector(&param.control1, control1);
    ft_vector_to_sinxos_vector(&param.control2, control2);
    ft_vector_to_sinxos_vector(&param.to, to);

    return outline_send_event(ctx, GUI_EVENT_INSERT, &param);
}

static int outline_move_to_cb(
    const FT_Vector * to,
    void * user)
{
    sinxos_freetype_outline_t outline = user;
    outline_push_point(outline, SINXOS_FREETYPE_OUTLINE_MOVE_TO, NULL, NULL, to);
    return FT_Err_Ok;
}

static int outline_line_to_cb(
    const FT_Vector * to,
    void * user)
{
    sinxos_freetype_outline_t outline = user;
    outline_push_point(outline, SINXOS_FREETYPE_OUTLINE_LINE_TO, NULL, NULL, to);
    return FT_Err_Ok;
}

static int outline_conic_to_cb(
    const FT_Vector * control,
    const FT_Vector * to,
    void * user)
{
    sinxos_freetype_outline_t outline = user;
    outline_push_point(outline, SINXOS_FREETYPE_OUTLINE_CONIC_TO, control, NULL, to);
    return FT_Err_Ok;
}

static int outline_cubic_to_cb(
    const FT_Vector * control1,
    const FT_Vector * control2,
    const FT_Vector * to,
    void * user)
{
    sinxos_freetype_outline_t outline = user;
    outline_push_point(outline, SINXOS_FREETYPE_OUTLINE_CUBIC_TO, control1, control2, to);
    return FT_Err_Ok;
}

static sinxos_freetype_outline_t outline_create(
    sinxos_freetype_context_t * ctx,
    FT_Face face,
    FT_UInt glyph_index,
    uint32_t size,
    uint32_t strength)
{
    assert(ctx);
    FT_Error error;

    error = FT_Set_Pixel_Sizes(face, 0, size);
    if(error) {
        FT_ERROR_MSG("FT_Set_Char_Size", error);
        return NULL;
    }

    /* Load glyph */
    error = FT_Load_Glyph(face, glyph_index, FT_LOAD_DEFAULT | FT_LOAD_NO_BITMAP);
    if(error) {
        FT_ERROR_MSG("FT_Load_Glyph", error);
        return NULL;
    }

    if(strength > 0) {
        error = FT_Outline_Embolden(&face->glyph->outline, FT_INT_TO_F26DOT6(strength));
        if(error) {
            FT_ERROR_MSG("FT_Outline_Embolden", error);
        }
    }

    bool res;
    sinxos_freetype_outline_event_param_t param;

    memset(&param, 0, sizeof(param));
    res = outline_send_event(ctx, GUI_EVENT_CREATE, &param);

    sinxos_freetype_outline_t outline = param.outline;

    if(res != true || !outline) {
        SINXOS_LOG_ERROR("Outline object create failed");
        return NULL;
    }

    FT_Outline_Funcs outline_funcs = {
        .move_to = outline_move_to_cb,
        .line_to = outline_line_to_cb,
        .conic_to = outline_conic_to_cb,
        .cubic_to = outline_cubic_to_cb,
        .shift = 0,
        .delta = 0
    };

    /* Run outline decompose again to fill outline data */
    error = FT_Outline_Decompose(&face->glyph->outline, &outline_funcs, outline);
    if(error) {
        FT_ERROR_MSG("FT_Outline_Decompose", error);
        outline_delete(ctx, outline);
        return NULL;
    }

    /* close outline */
    res = outline_push_point(outline, SINXOS_FREETYPE_OUTLINE_END, NULL, NULL, NULL);
    if(res != true) {
        SINXOS_LOG_ERROR("Outline object close failed");
        outline_delete(ctx, outline);
        return NULL;
    }

    return outline;
}

static bool outline_delete(sinxos_freetype_context_t * ctx, sinxos_freetype_outline_t outline)
{
    sinxos_freetype_outline_event_param_t param;
    memset(&param, 0, sizeof(param));
    param.outline = outline;

    return outline_send_event(ctx, GUI_EVENT_DELETE, &param);
}

#endif /*CONFIG_USE_FREETYPE*/
