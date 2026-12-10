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
#include "sinxos/gui/core/misc/sinxos-bidi.h"
#include "sinxos/gui/core/misc/sinxos-misc-text.h"
#include "sinxos/gui/core/misc/sinxos-color.h"
#include "sinxos/gui/core/misc/sinxos-style.h"
#include "sinxos/gui/core/draw/sinxos-draw.h"

/*********************
 *      DEFINES
 *********************/
#define SINXOS_DRAW_LABEL_NO_TXT_SEL (0xFFFF)

/**********************
 *      TYPEDEFS
 **********************/

/** Store some info to speed up drawing of very large texts
 * It takes a lot of time to get the first visible character because
 * all the previous characters needs to be checked to calculate the positions.
 * This structure stores an earlier (e.g. at -1000 px) coordinate and the index of that line.
 * Therefore the calculations can start from here.*/
typedef struct _sinxos_draw_label_hint_t {
    /** Index of the line at `y` coordinate*/
    int32_t line_start;

    /** Give the `y` coordinate of the first letter at `line start` index. Relative to the label's coordinates*/
    int32_t y;

    /** The 'y1' coordinate of the label when the hint was saved.
     * Used to invalidate the hint if the label has moved too much.*/
    int32_t coord_y;
} sinxos_draw_label_hint_t;

typedef struct{
    sinxos_draw_dsc_base_t base;

    const char * text;
    const sinxos_font_t * font;
    uint32_t sel_start;
    uint32_t sel_end;
    sinxos_color_t color;
    sinxos_color_t sel_color;
    sinxos_color_t sel_bg_color;
    int32_t line_space;
    int32_t letter_space;
    int32_t ofs_x;
    int32_t ofs_y;
    sinxos_opa_t opa;
    sinxos_base_dir_t bidi_dir;
    sinxos_text_align_t align;
    sinxos_text_flag_t flag;
    sinxos_text_decor_t decor : 3;
    sinxos_blend_mode_t blend_mode : 3;
    /**
     * < 1: malloc buffer and copy `text` there.
     * 0: `text` is const and it's pointer will be valid during rendering.*/
    uint8_t text_local : 1;
    sinxos_draw_label_hint_t * hint;
} sinxos_draw_label_dsc_t;

typedef enum {
    SINXOS_DRAW_LETTER_BITMAP_FORMAT_INVALID,
    SINXOS_DRAW_LETTER_BITMAP_FORMAT_A8,
    SINXOS_DRAW_LETTER_VECTOR_FORMAT,
} sinxos_draw_glyph_bitmap_format_t;

typedef struct {
    void * glyph_data;  /*Depends on `format` field, it could be image source or draw buf of bitmap or vector data.*/
    sinxos_draw_glyph_bitmap_format_t format;
    const sinxos_area_t * letter_coords;
    const sinxos_area_t * bg_coords;
    const sinxos_font_glyph_dsc_t * g;
    sinxos_color_t color;
    sinxos_opa_t opa;
    sinxos_draw_buf_t * _draw_buf; /*a shared draw buf for get_bitmap, do not use it directly, use glyph_data instead*/
} sinxos_draw_glyph_dsc_t;

/**
 * Passed as a parameter to `sinxos_draw_label_iterate_characters` to
 * draw the characters one by one
 * @param draw_unit     pointer to a draw unit
 * @param dsc           pointer to `sinxos_draw_glyph_dsc_t` to describe the character to draw
 *                      if NULL don't draw character
 * @param fill_dsc      pointer to a fill descriptor to draw a background for the character or
 *                      underline or strike through
 *                      if NULL do not fill anything
 * @param fill_area     the area to fill
 *                      if NULL do not fill anything
 */
typedef void(*sinxos_draw_glyph_cb_t)(sinxos_draw_unit_t * draw_unit, sinxos_draw_glyph_dsc_t * dsc, sinxos_draw_fill_dsc_t * fill_dsc, const sinxos_area_t * fill_area);

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Initialize a label draw descriptor
 * @param dsc       pointer to a draw descriptor
 */
void sinxos_draw_label_dsc_init(sinxos_draw_label_dsc_t * dsc);

/**
 * Initialize a glyph draw descriptor.
 * Used internally.
 * @param dsc       pointer to a draw descriptor
 */
void sinxos_draw_glyph_dsc_init(sinxos_draw_glyph_dsc_t * dsc);

/**
 * Crate a draw task to render a text
 * @param layer         pointer to a layer
 * @param dsc           pointer to draw descriptor
 * @param coords        coordinates of the character
 */
void sinxos_draw_label(sinxos_layer_t * layer, const sinxos_draw_label_dsc_t * dsc, const sinxos_area_t * coords);

/**
 * Crate a draw task to render a single character
 * @param layer          pointer to a layer
 * @param dsc            pointer to draw descriptor
 * @param point          position of the label
 * @param unicode_letter the letter to draw
 */
void sinxos_draw_character(sinxos_layer_t * layer, sinxos_draw_label_dsc_t * dsc, const sinxos_point_t * point, uint32_t unicode_letter);

/**
 * Should be used during rendering the characters to get the position and other
 * parameters of the characters
 * @param draw_unit     pointer to a draw unit
 * @param dsc           pointer to draw descriptor
 * @param coords        coordinates of the label
 * @param cb            a callback to call to draw each glyphs one by one
 */
void sinxos_draw_label_iterate_characters(sinxos_draw_unit_t * draw_unit, const sinxos_draw_label_dsc_t * dsc, const sinxos_area_t * coords, sinxos_draw_glyph_cb_t cb);


#ifdef __cplusplus
} /*extern "C"*/
#endif
