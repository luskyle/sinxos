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
#include "sinxos/gui/core/draw/sinxos-draw-buf.h"
#include "sinxos/gui/core/misc/cache/sinxos-cache.h"
#include "sinxos/log/sinxos-log.h"
#include "sinxos/gui/core/misc/cache/sinxos-cache-private.h"

/*-------------------------------
 * Symbols from "normal" font
 *-----------------------------*/
#if !defined SINXOS_SYMBOL_BULLET
#define SINXOS_SYMBOL_BULLET          "\xE2\x80\xA2" /*20042, 0x2022*/
#endif

/*-------------------------------
 * Symbols from FontAwesome font
 *-----------------------------*/

/*In the font converter use this list as range:
      61441, 61448, 61451, 61452, 61453, 61457, 61459, 61461, 61465, 61468,
      61473, 61478, 61479, 61480, 61502, 61507, 61512, 61515, 61516, 61517,
      61521, 61522, 61523, 61524, 61543, 61544, 61550, 61552, 61553, 61556,
      61559, 61560, 61561, 61563, 61587, 61589, 61636, 61637, 61639, 61641,
      61664, 61671, 61674, 61683, 61724, 61732, 61787, 61931, 62016, 62017,
      62018, 62019, 62020, 62087, 62099, 62189, 62212, 62810, 63426, 63650
*/

/* These symbols can be prefined in the sinxos-gui.h file.
 * If they are not predefined, they will use the following values
 */

#define SINXOS_SYMBOL_AUDIO           "\xEF\x80\x81" /*61441, 0xF001*/

#define SINXOS_SYMBOL_VIDEO           "\xEF\x80\x88" /*61448, 0xF008*/

#define LV_SYMBOL_LIST            "\xEF\x80\x8B" /*61451, 0xF00B*/

#define SINXOS_SYMBOL_OK              "\xEF\x80\x8C" /*61452, 0xF00C*/

#define SINXOS_SYMBOL_CLOSE           "\xEF\x80\x8D" /*61453, 0xF00D*/

#define LV_SYMBOL_POWER           "\xEF\x80\x91" /*61457, 0xF011*/

#define LV_SYMBOL_SETTINGS        "\xEF\x80\x93" /*61459, 0xF013*/

#define SINXOS_SYMBOL_HOME            "\xEF\x80\x95" /*61461, 0xF015*/

#define LV_SYMBOL_DOWNLOAD        "\xEF\x80\x99" /*61465, 0xF019*/

#define SINXOS_SYMBOL_DRIVE           "\xEF\x80\x9C" /*61468, 0xF01C*/

#define LV_SYMBOL_REFRESH         "\xEF\x80\xA1" /*61473, 0xF021*/

#define LV_SYMBOL_MUTE            "\xEF\x80\xA6" /*61478, 0xF026*/

#define LV_SYMBOL_VOLUME_MID      "\xEF\x80\xA7" /*61479, 0xF027*/

#define LV_SYMBOL_VOLUME_MAX      "\xEF\x80\xA8" /*61480, 0xF028*/

#define SINXOS_SYMBOL_IMAGE           "\xEF\x80\xBE" /*61502, 0xF03E*/

#define LV_SYMBOL_TINT            "\xEF\x81\x83" /*61507, 0xF043*/

#define LV_SYMBOL_PREV            "\xEF\x81\x88" /*61512, 0xF048*/

#define LV_SYMBOL_PLAY            "\xEF\x81\x8B" /*61515, 0xF04B*/

#define LV_SYMBOL_PAUSE           "\xEF\x81\x8C" /*61516, 0xF04C*/

#define LV_SYMBOL_STOP            "\xEF\x81\x8D" /*61517, 0xF04D*/

#define LV_SYMBOL_NEXT            "\xEF\x81\x91" /*61521, 0xF051*/

#define LV_SYMBOL_EJECT           "\xEF\x81\x92" /*61522, 0xF052*/

#define SINXOS_SYMBOL_LEFT            "\xEF\x81\x93" /*61523, 0xF053*/

#define SINXOS_SYMBOL_RIGHT           "\xEF\x81\x94" /*61524, 0xF054*/

#define LV_SYMBOL_PLUS            "\xEF\x81\xA7" /*61543, 0xF067*/

#define LV_SYMBOL_MINUS           "\xEF\x81\xA8" /*61544, 0xF068*/

#define SINXOS_SYMBOL_EYE_OPEN        "\xEF\x81\xAE" /*61550, 0xF06E*/

#define LV_SYMBOL_EYE_CLOSE       "\xEF\x81\xB0" /*61552, 0xF070*/

#define LV_SYMBOL_WARNING         "\xEF\x81\xB1" /*61553, 0xF071*/

#define LV_SYMBOL_SHUFFLE         "\xEF\x81\xB4" /*61556, 0xF074*/

#define LV_SYMBOL_UP              "\xEF\x81\xB7" /*61559, 0xF077*/

#define SINXOS_SYMBOL_DOWN            "\xEF\x81\xB8" /*61560, 0xF078*/

#define LV_SYMBOL_LOOP            "\xEF\x81\xB9" /*61561, 0xF079*/

#define SINXOS_SYMBOL_DIRECTORY       "\xEF\x81\xBB" /*61563, 0xF07B*/

#define LV_SYMBOL_UPLOAD          "\xEF\x82\x93" /*61587, 0xF093*/

#define LV_SYMBOL_CALL            "\xEF\x82\x95" /*61589, 0xF095*/

#define LV_SYMBOL_CUT             "\xEF\x83\x84" /*61636, 0xF0C4*/

#define LV_SYMBOL_COPY            "\xEF\x83\x85" /*61637, 0xF0C5*/

#define LV_SYMBOL_SAVE            "\xEF\x83\x87" /*61639, 0xF0C7*/

#define LV_SYMBOL_BARS            "\xEF\x83\x89" /*61641, 0xF0C9*/

#define LV_SYMBOL_ENVELOPE        "\xEF\x83\xA0" /*61664, 0xF0E0*/

#define LV_SYMBOL_CHARGE          "\xEF\x83\xA7" /*61671, 0xF0E7*/

#define LV_SYMBOL_PASTE           "\xEF\x83\xAA" /*61674, 0xF0EA*/

#define LV_SYMBOL_BELL            "\xEF\x83\xB3" /*61683, 0xF0F3*/

#define SINXOS_SYMBOL_KEYBOARD        "\xEF\x84\x9C" /*61724, 0xF11C*/

#define LV_SYMBOL_GPS             "\xEF\x84\xA4" /*61732, 0xF124*/

#define SINXOS_SYMBOL_FILE            "\xEF\x85\x9B" /*61787, 0xF158*/

#define LV_SYMBOL_WIFI            "\xEF\x87\xAB" /*61931, 0xF1EB*/

#define LV_SYMBOL_BATTERY_FULL    "\xEF\x89\x80" /*62016, 0xF240*/

#define LV_SYMBOL_BATTERY_3       "\xEF\x89\x81" /*62017, 0xF241*/

#define LV_SYMBOL_BATTERY_2       "\xEF\x89\x82" /*62018, 0xF242*/

#define LV_SYMBOL_BATTERY_1       "\xEF\x89\x83" /*62019, 0xF243*/

#define LV_SYMBOL_BATTERY_EMPTY   "\xEF\x89\x84" /*62020, 0xF244*/

#define LV_SYMBOL_USB             "\xEF\x8a\x87" /*62087, 0xF287*/

#define LV_SYMBOL_BLUETOOTH       "\xEF\x8a\x93" /*62099, 0xF293*/

#define LV_SYMBOL_TRASH           "\xEF\x8B\xAD" /*62189, 0xF2ED*/

#define LV_SYMBOL_EDIT            "\xEF\x8C\x84" /*62212, 0xF304*/

#define SINXOS_SYMBOL_BACKSPACE       "\xEF\x95\x9A" /*62810, 0xF55A*/

#define LV_SYMBOL_SD_CARD         "\xEF\x9F\x82" /*63426, 0xF7C2*/

#define SINXOS_SYMBOL_NEW_LINE        "\xEF\xA2\xA2" /*63650, 0xF8A2*/

/** Invalid symbol at (U+F8FF). If written before a string then `lv_img` will show it as a label*/
#define SINXOS_SYMBOL_DUMMY           "\xEF\xA3\xBF"


/* imgfont identifier */
#define SINXOS_IMGFONT_BPP 9
#define SINXOS_VECFONT_BPP 10

/** Describes the properties of a glyph.*/
typedef struct {
    const sinxos_font_t *
    resolved_font; /**< Pointer to a font where the glyph was actually found after handling fallbacks*/
    uint16_t adv_w; /**< The glyph needs this space. Draw the next glyph after this width.*/
    uint16_t box_w; /**< Width of the glyph's bounding box*/
    uint16_t box_h; /**< Height of the glyph's bounding box*/
    int16_t ofs_x;  /**< x offset of the bounding box*/
    int16_t ofs_y;  /**< y offset of the bounding box*/
    uint8_t bpp: 4;  /**< Bit-per-pixel: 1, 2, 4, 8*/
    uint8_t is_placeholder: 1; /** Glyph is missing. But placeholder will still be displayed */

    uint32_t glyph_index; /**< The index of the glyph in the font file. Used by the font cache*/
    sinxos_cache_entry_t * entry; /**< The cache entry of the glyph draw data. Used by the font cache*/
} sinxos_font_glyph_dsc_t;

/** The bitmaps might be upscaled by 3 to achieve subpixel rendering.*/
enum _sinxos_font_subpx_t {
    SINXOS_FONT_SUBPX_NONE,
    SINXOS_FONT_SUBPX_HOR,
    SINXOS_FONT_SUBPX_VER,
    SINXOS_FONT_SUBPX_BOTH,
};

typedef uint8_t sinxos_font_subpx_t;

/** Adjust letter spacing for specific character pairs.*/
enum _sinxos_font_kerning_t {
    SINXOS_FONT_KERNING_NORMAL,
    SINXOS_FONT_KERNING_NONE,
};

typedef uint8_t sinxos_font_kerning_t;


/** Describe the properties of a font*/
struct _sinxos_font_t {
    /** Get a glyph's descriptor from a font*/
    bool (*get_glyph_dsc)(const sinxos_font_t *, sinxos_font_glyph_dsc_t *, uint32_t letter, uint32_t letter_next);

    /** Get a glyph's bitmap from a font*/
    const void * (*get_glyph_bitmap)(sinxos_font_glyph_dsc_t *, uint32_t, sinxos_draw_buf_t *);

    /** Release a glyph*/
    void (*release_glyph)(const sinxos_font_t *, sinxos_font_glyph_dsc_t *);

    /*Pointer to the font in a font pack (must have the same line height)*/
    int32_t line_height;         /**< The real line height where any text fits*/
    int32_t base_line;           /**< Base line measured from the top of the line_height*/
    uint8_t subpx   : 2;            /**< An element of `sinxos_font_subpx_t`*/
    uint8_t kerning : 1;            /**< An element of `sinxos_font_kerning_t`*/

    int8_t underline_position;      /**< Distance between the top of the underline and base line (< 0 means below the base line)*/
    int8_t underline_thickness;     /**< Thickness of the underline*/

    const void * dsc;               /**< Store implementation specific or run_time data or caching here*/
    const sinxos_font_t * fallback;   /**< Fallback font for missing glyph. Resolved recursively */
    void * user_data;               /**< Custom user data for font.*/
};

#ifdef CONFIG_USE_FREETYPE

void sinxos_font_init(const char* ffpath, int size);

sinxos_font_t* sinxos_get_default_font(void);

sinxos_font_t* sinxos_font_create(const char* ffpath, int fontsize);

#endif

/**
 * Return with the bitmap of a font.
 * @param g_dsc         the glyph descriptor including which font to use etc.
 * @param letter        a UNICODE character code
 * @param draw_buf      a draw buffer that can be used to store the bitmap of the glyph, it's OK not to use it.
 * @return pointer to the glyph's data. It can be a draw buffer for bitmap fonts or an image source for imgfonts.
 */
const void * sinxos_font_get_glyph_bitmap(sinxos_font_glyph_dsc_t * g_dsc, uint32_t letter, sinxos_draw_buf_t * draw_buf);

/**
 * Get the descriptor of a glyph
 * @param font          pointer to font
 * @param dsc_out       store the result descriptor here
 * @param letter        a UNICODE letter code
 * @param letter_next   the next letter after `letter`. Used for kerning
 * @return true: descriptor is successfully loaded into `dsc_out`.
 *         false: the letter was not found, no data is loaded to `dsc_out`
 */
bool sinxos_font_get_glyph_dsc(const sinxos_font_t * font, sinxos_font_glyph_dsc_t * dsc_out, uint32_t letter, uint32_t letter_next);

/**
 * Get the width of a glyph with kerning
 * @param font          pointer to a font
 * @param letter        a UNICODE letter
 * @param letter_next   the next letter after `letter`. Used for kerning
 * @return the width of the glyph
 */
uint16_t sinxos_font_get_glyph_width(const sinxos_font_t * font, uint32_t letter, uint32_t letter_next);

/**
 * Get the line height of a font. All characters fit into this height
 * @param font      pointer to a font
 * @return the height of a font
 */
static inline int32_t sinxos_font_get_line_height(const sinxos_font_t * font)
{
    return font->line_height;
}

/**
 * Configure the use of kerning information stored in a font
 * @param font    pointer to a font
 * @param kerning `SINXOS_FONT_KERNING_NORMAL` (default) or `SINXOS_FONT_KERNING_NONE`
 */
void sinxos_font_set_kerning(sinxos_font_t * font, sinxos_font_kerning_t kerning);


#define SINXOS_FONT_DECLARE(font_name)  extern sinxos_font_t* font_name;

#ifdef __cplusplus
} /*extern "C"*/
#endif
