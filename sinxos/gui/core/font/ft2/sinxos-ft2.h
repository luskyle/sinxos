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

#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/core/sinxos-obj.h"

#ifdef CONFIG_USE_FREETYPE

#include "sinxos/ft2/ft2build.h"


#define SINXOS_FREETYPE_F26DOT6_TO_INT(x)   ((x) >> 6)
#define SINXOS_FREETYPE_F26DOT6_TO_FLOAT(x) ((float)(x) / 64)

#define FT_FONT_STYLE_NORMAL SINXOS_FREETYPE_FONT_STYLE_NORMAL
#define FT_FONT_STYLE_ITALIC SINXOS_FREETYPE_FONT_STYLE_ITALIC
#define FT_FONT_STYLE_BOLD   SINXOS_FREETYPE_FONT_STYLE_BOLD


enum {
    SINXOS_FREETYPE_FONT_STYLE_NORMAL = 0,
    SINXOS_FREETYPE_FONT_STYLE_ITALIC = 1 << 0,
    SINXOS_FREETYPE_FONT_STYLE_BOLD = 1 << 1,
};

typedef uint16_t sinxos_freetype_font_style_t;
typedef sinxos_freetype_font_style_t SINXOS_FT_FONT_STYLE;

enum {
    SINXOS_FREETYPE_FONT_RENDER_MODE_BITMAP = 0,
    SINXOS_FREETYPE_FONT_RENDER_MODE_OUTLINE = 1,
};

typedef uint16_t sinxos_freetype_font_render_mode_t;

typedef void * sinxos_freetype_outline_t;

typedef enum {
    SINXOS_FREETYPE_OUTLINE_END,
    SINXOS_FREETYPE_OUTLINE_MOVE_TO,
    SINXOS_FREETYPE_OUTLINE_LINE_TO,
    SINXOS_FREETYPE_OUTLINE_CUBIC_TO,
    SINXOS_FREETYPE_OUTLINE_CONIC_TO,
} sinxos_freetype_outline_type_t;

typedef struct {
    int32_t x;
    int32_t y;
} sinxos_freetype_outline_vector_t;

typedef struct {
    sinxos_freetype_outline_t outline;
    sinxos_freetype_outline_type_t type;
    sinxos_freetype_outline_vector_t to;
    sinxos_freetype_outline_vector_t control1;
    sinxos_freetype_outline_vector_t control2;
} sinxos_freetype_outline_event_param_t;


/**
 * Initialize the freetype library.
 * @param max_faces Maximum number of opened FT_Face objects managed by this cache instance. Use 0 for defaults.
 * @param max_sizes Maximum number of opened FT_Size objects managed by this cache instance. Use 0 for defaults.
 * @param max_kilobytes Maximum number of kilobytes to use for cached data nodes. Use 0 for defaults.
 *                  Note that this value does not account for managed FT_Face and FT_Size objects.
 * @return true on success, otherwise false.
 */
bool sinxos_freetype_init(uint32_t max_faces, uint32_t max_sizes, uint32_t max_kilobytes);

/**
 * Uninitialize the freetype library
 */
void sinxos_freetype_uninit(void);

/**
 * Create a freetype font.
 * @param pathname font file path.
 * @param render_mode font render mode(see @sinxos_freetype_font_render_mode_t for details).
 * @param size font size.
 * @param style font style(see sinxos_freetype_font_style_t for details).
 * @return Created font, or NULL on failure.
 */
sinxos_font_t * sinxos_freetype_font_create(const char * pathname, sinxos_freetype_font_render_mode_t render_mode, uint32_t size, sinxos_freetype_font_style_t style);


void sinxos_freetype_set_font_size(sinxos_font_t* font, int fontsize);


/**
 * Delete a freetype font.
 * @param font freetype font to be deleted.
 */
void sinxos_freetype_font_delete(sinxos_font_t * font);

/**
 * Register a callback function to generate outlines for FreeType fonts.
 *
 * @param cb The callback function to be registered.
 * @param user_data User data to be passed to the callback function.
 * @return The ID of the registered callback function, or a negative value on failure.
 */
void sinxos_freetype_outline_add_event(sinxos_event_cb_t event_cb, sinxos_gui_event_code_t filter, void * user_data);

/**
 * Get the scale of a FreeType font.
 *
 * @param font The FreeType font to get the scale of.
 * @return The scale of the FreeType font.
 */
uint32_t sinxos_freetype_outline_get_scale(const sinxos_font_t * font);

/**
 * Check if the font is an outline font.
 *
 * @param font The FreeType font.
 * @return Is outline font on success, otherwise false.
 */
bool sinxos_freetype_is_outline_font(const sinxos_font_t * font);


#endif /*CONFIG_USE_FREETYPE*/

#ifdef __cplusplus
} /* extern "C" */
#endif
