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

#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#ifdef CONFIG_USE_FREETYPE

#ifdef CONFIG_ARCH_XTENSA
#include "esp_freetype/include/ft2build.h"
#endif

#include "sinxos/ft2/freetype/config/ftheader.h"
#include "sinxos/gui/core/font/ft2/sinxos-ft2.h"

#include FT_FREETYPE_H
#include FT_GLYPH_H
#include FT_CACHE_H
#include FT_SIZES_H
#include FT_IMAGE_H
#include FT_OUTLINE_H


#ifdef FT_CONFIG_OPTION_ERROR_STRINGS
#define FT_ERROR_MSG(msg, error_code) \
    SINXOS_LOG_ERROR(msg " error(0x%x): %s", (int)error_code, FT_Error_String(error_code))
#else
#define FT_ERROR_MSG(msg, error_code) \
    SINXOS_LOG_ERROR(msg " error(0x%x)", (int)error_code)
#endif

#if CONFIG_FREETYPE_CACHE_SIZE <= 0
#error "CONFIG_FREETYPE_CACHE_SIZE must > 0"
#endif

#define SINXOS_FREETYPE_FONT_DSC_MAGIC_NUM 0x5F5F4654 /* '__FT' */
#define SINXOS_FREETYPE_FONT_DSC_HAS_MAGIC_NUM(dsc) ((dsc)->magic_num == SINXOS_FREETYPE_FONT_DSC_MAGIC_NUM)
#define SINXOS_ASSERT_FREETYPE_FONT_DSC(dsc)                                                   \
    do {                                                                                   \
        assert(dsc);                                                               \
        assert(SINXOS_FREETYPE_FONT_DSC_HAS_MAGIC_NUM(dsc)); \
    } while (0)

#define FT_INT_TO_F26DOT6(x) ((x) << 6)
#define FT_F26DOT6_TO_INT(x) ((x) >> 6)

#define FT_INT_TO_F16DOT16(x) ((x) << 16)
#define FT_F16DOT16_TO_INT(x) ((x) >> 16)



typedef struct _sinxos_freetype_cache_node_t sinxos_freetype_cache_node_t;

struct _sinxos_freetype_cache_node_t {
    const char * pathname;
    sinxos_freetype_font_style_t style;
    sinxos_freetype_font_render_mode_t render_mode;

    uint32_t ref_size;                  /**< Reference size for calculating outline glyph's real size.*/

    FT_Face face;

    /*glyph cache*/
    sinxos_cache_t * glyph_cache;

    /*draw data cache*/
    sinxos_cache_t * draw_data_cache;
};

typedef struct _sinxos_freetype_context_t {
    FT_Library library;
    FTC_Manager cache_manager;
    FTC_CMapCache cmap_cache;
    sinxos_ll_t face_id_ll;
    sinxos_event_cb_t event_cb;

    sinxos_cache_t * cache_node_cache;
} sinxos_freetype_context_t;

typedef struct _sinxos_freetype_font_dsc_t {
    uint32_t magic_num;
    sinxos_font_t font;
    uint32_t size;
    sinxos_freetype_font_style_t style;
    sinxos_freetype_font_render_mode_t render_mode;
    sinxos_freetype_context_t * context;
    sinxos_freetype_cache_node_t * cache_node;
    sinxos_cache_entry_t * cache_node_entry;
    FTC_FaceID face_id;
} sinxos_freetype_font_dsc_t;


/**
 * Get the FreeType context.
 *
 * @return A pointer to the FreeType context used by LittlevGL.
 */
sinxos_freetype_context_t * sinxos_freetype_get_context(void);

/**
 * Look up a FreeType size object for a given font descriptor and size.
 *
 * @param dsc The font descriptor to use.
 * @param size The size of the font.
 * @return A pointer to the FreeType size object.
 */
FT_Size sinxos_freetype_lookup_size(const sinxos_freetype_font_dsc_t * dsc);

void sinxos_freetype_italic_transform(FT_Face face);

const char * sinxos_freetype_get_pathname(FTC_FaceID face_id);

sinxos_cache_t * sinxos_freetype_create_glyph_cache(void);
void sinxos_freetype_set_cbs_glyph(sinxos_freetype_font_dsc_t * dsc);

sinxos_cache_t * sinxos_freetype_create_draw_data_image(void);
void sinxos_freetype_set_cbs_image_font(sinxos_freetype_font_dsc_t * dsc);

sinxos_cache_t * sinxos_freetype_create_draw_data_outline(void);
void sinxos_freetype_set_cbs_outline_font(sinxos_freetype_font_dsc_t * dsc);


#endif /*CONFIG_USE_FREETYPE*/

#ifdef __cplusplus
} /*extern "C"*/
#endif
