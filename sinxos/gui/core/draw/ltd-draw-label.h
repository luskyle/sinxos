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

#include "sinxos/gui/ltd-gui.h"
#include "sinxos/gui/core/misc/ltd-bidi.h"
#include "sinxos/gui/core/misc/ltd-misc-text.h"
#include "sinxos/gui/core/misc/ltd-color.h"
#include "sinxos/gui/core/misc/ltd-style.h"
#include "sinxos/gui/core/draw/ltd-draw.h"

/*********************
 *      DEFINES
 *********************/
#define LTD_DRAW_LABEL_NO_TXT_SEL (0xFFFF)

/**********************
 *      TYPEDEFS
 **********************/

/** Store some info to speed up drawing of very large texts
 * It takes a lot of time to get the first visible character because
 * all the previous characters needs to be checked to calculate the positions.
 * This structure stores an earlier (e.g. at -1000 px) coordinate and the index of that line.
 * Therefore the calculations can start from here.*/
typedef struct _ltd_draw_label_hint_t {
    /** Index of the line at `y` coordinate*/
    int32_t line_start;

    /** Give the `y` coordinate of the first letter at `line start` index. Relative to the label's coordinates*/
    int32_t y;

    /** The 'y1' coordinate of the label when the hint was saved.
     * Used to invalidate the hint if the label has moved too much.*/
    int32_t coord_y;
} ltd_draw_label_hint_t;

typedef struct{
    ltd_draw_dsc_base_t base;

    const char * text;
    const ltd_font_t * font;
    uint32_t sel_start;
    uint32_t sel_end;
    ltd_color_t color;
    ltd_color_t sel_color;
    ltd_color_t sel_bg_color;
    int32_t line_space;
    int32_t letter_space;
    int32_t ofs_x;
    int32_t ofs_y;
    ltd_opa_t opa;
    ltd_base_dir_t bidi_dir;
    ltd_text_align_t align;
    ltd_text_flag_t flag;
    ltd_text_decor_t decor : 3;
    ltd_blend_mode_t blend_mode : 3;
    /**
     * < 1: malloc buffer and copy `text` there.
     * 0: `text` is const and it's pointer will be valid during rendering.*/
    uint8_t text_local : 1;
    ltd_draw_label_hint_t * hint;
} ltd_draw_label_dsc_t;

typedef enum {
    LTD_DRAW_LETTER_BITMAP_FORMAT_INVALID,
    LTD_DRAW_LETTER_BITMAP_FORMAT_A8,
    LTD_DRAW_LETTER_VECTOR_FORMAT,
} ltd_draw_glyph_bitmap_format_t;

typedef struct {
    void * glyph_data;  /*Depends on `format` field, it could be image source or draw buf of bitmap or vector data.*/
    ltd_draw_glyph_bitmap_format_t format;
    const ltd_area_t * letter_coords;
    const ltd_area_t * bg_coords;
    const ltd_font_glyph_dsc_t * g;
    ltd_color_t color;
    ltd_opa_t opa;
    ltd_draw_buf_t * _draw_buf; /*a shared draw buf for get_bitmap, do not use it directly, use glyph_data instead*/
} ltd_draw_glyph_dsc_t;

/**
 * Passed as a parameter to `ltd_draw_label_iterate_characters` to
 * draw the characters one by one
 * @param draw_unit     pointer to a draw unit
 * @param dsc           pointer to `ltd_draw_glyph_dsc_t` to describe the character to draw
 *                      if NULL don't draw character
 * @param fill_dsc      pointer to a fill descriptor to draw a background for the character or
 *                      underline or strike through
 *                      if NULL do not fill anything
 * @param fill_area     the area to fill
 *                      if NULL do not fill anything
 */
typedef void(*ltd_draw_glyph_cb_t)(ltd_draw_unit_t * draw_unit, ltd_draw_glyph_dsc_t * dsc, ltd_draw_fill_dsc_t * fill_dsc, const ltd_area_t * fill_area);

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Initialize a label draw descriptor
 * @param dsc       pointer to a draw descriptor
 */
void ltd_draw_label_dsc_init(ltd_draw_label_dsc_t * dsc);

/**
 * Initialize a glyph draw descriptor.
 * Used internally.
 * @param dsc       pointer to a draw descriptor
 */
void ltd_draw_glyph_dsc_init(ltd_draw_glyph_dsc_t * dsc);

/**
 * Crate a draw task to render a text
 * @param layer         pointer to a layer
 * @param dsc           pointer to draw descriptor
 * @param coords        coordinates of the character
 */
void ltd_draw_label(ltd_layer_t * layer, const ltd_draw_label_dsc_t * dsc, const ltd_area_t * coords);

/**
 * Crate a draw task to render a single character
 * @param layer          pointer to a layer
 * @param dsc            pointer to draw descriptor
 * @param point          position of the label
 * @param unicode_letter the letter to draw
 */
void ltd_draw_character(ltd_layer_t * layer, ltd_draw_label_dsc_t * dsc, const ltd_point_t * point, uint32_t unicode_letter);

/**
 * Should be used during rendering the characters to get the position and other
 * parameters of the characters
 * @param draw_unit     pointer to a draw unit
 * @param dsc           pointer to draw descriptor
 * @param coords        coordinates of the label
 * @param cb            a callback to call to draw each glyphs one by one
 */
void ltd_draw_label_iterate_characters(ltd_draw_unit_t * draw_unit, const ltd_draw_label_dsc_t * dsc, const ltd_area_t * coords, ltd_draw_glyph_cb_t cb);


#ifdef __cplusplus
} /*extern "C"*/
#endif
