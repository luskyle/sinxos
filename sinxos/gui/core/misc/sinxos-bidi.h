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
#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"
#include "sinxos/gui/core/misc/sinxos-misc-text.h"

#ifdef CONFIG_USE_BIDI

/*Special non printable strong characters.
 *They can be inserted to texts to affect the run's direction*/
#define SINXOS_BIDI_LRO  "\xE2\x80\xAD" /*U+202D*/
#define SINXOS_BIDI_RLO  "\xE2\x80\xAE" /*U+202E*/

/**********************
 *      TYPEDEFS
 **********************/
enum _sinxos_base_dir_t {
    SINXOS_BASE_DIR_LTR      = 0x00,
    SINXOS_BASE_DIR_RTL      = 0x01,
    SINXOS_BASE_DIR_AUTO     = 0x02,

    SINXOS_BASE_DIR_NEUTRAL  = 0x20,
    SINXOS_BASE_DIR_WEAK     = 0x21,
};

typedef uint8_t sinxos_base_dir_t;

/**
 * Convert a text to get the characters in the correct visual order according to
 * Unicode Bidirectional Algorithm
 * @param str_in the text to process
 * @param str_out store the result here. Has the be `strlen(str_in)` length
 * @param base_dir `SINXOS_BASE_DIR_LTR` or `SINXOS_BASE_DIR_RTL`
 */
void _sinxos_bidi_process(const char * str_in, char * str_out, sinxos_base_dir_t base_dir);

/**
 * Auto-detect the direction of a text based on the first strong character
 * @param txt the text to process
 * @return `SINXOS_BASE_DIR_LTR` or `SINXOS_BASE_DIR_RTL`
 */
sinxos_base_dir_t _sinxos_bidi_detect_base_dir(const char * txt);

/**
 * Get the logical position of a character in a line
 * @param str_in the input string. Can be only one line.
 * @param bidi_txt internally the text is bidi processed which buffer can be get here.
 * If not required anymore has to freed with `free()`
 * Can be `NULL` is unused
 * @param len length of the line in character count
 * @param base_dir base direction of the text: `SINXOS_BASE_DIR_LTR` or `SINXOS_BASE_DIR_RTL`
 * @param visual_pos the visual character position which logical position should be get
 * @param is_rtl tell the char at `visual_pos` is RTL or LTR context
 * @return the logical character position
 */
uint16_t _sinxos_bidi_get_logical_pos(const char * str_in, char ** bidi_txt, uint32_t len, sinxos_base_dir_t base_dir, uint32_t visual_pos, bool * is_rtl);

/**
 * Get the visual position of a character in a line
 * @param str_in the input string. Can be only one line.
 * @param bidi_txt internally the text is bidi processed which buffer can be get here.
 * If not required anymore has to freed with `free()`
 * Can be `NULL` is unused
 * @param len length of the line in character count
 * @param base_dir base direction of the text: `SINXOS_BASE_DIR_LTR` or `SINXOS_BASE_DIR_RTL`
 * @param logical_pos the logical character position which visual position should be get
 * @param is_rtl tell the char at `logical_pos` is RTL or LTR context
 * @return the visual character position
 */
uint16_t _sinxos_bidi_get_visual_pos(const char * str_in, char ** bidi_txt, uint16_t len, sinxos_base_dir_t base_dir, uint32_t logical_pos, bool * is_rtl);

/**
 * Bidi process a paragraph of text
 * @param str_in the string to process
 * @param str_out store the result here
 * @param len length of the text
 * @param base_dir base dir of the text
 * @param pos_conv_out an `uint16_t` array to store the related logical position of the character.
 * Can be `NULL` is unused
 * @param pos_conv_len length of `pos_conv_out` in element count
 */
void _sinxos_bidi_process_paragraph(const char * str_in, char * str_out, uint32_t len, sinxos_base_dir_t base_dir, uint16_t * pos_conv_out, uint16_t pos_conv_len);

/**
 * Get the real text alignment from the a text alignment, base direction and a text.
 * @param align     LV_TEXT_ALIGN_..., write back the calculated align here (SINXOS_TEXT_ALIGN_LEFT/RIGHT/CENTER)
 * @param base_dir  LV_BASE_DIR_..., write the calculated base dir here (SINXOS_BASE_DIR_LTR/RTL)
 * @param txt       a text, used with SINXOS_BASE_DIR_AUTO to determine the base direction
 */
void sinxos_bidi_calculate_align(sinxos_text_align_t * align, sinxos_base_dir_t * base_dir, const char * txt);

#else

/**
 * For compatibility if CONFIG_USE_BIDI = 0
 * Get the real text alignment from the a text alignment, base direction and a text.
 * @param align     For SINXOS_TEXT_ALIGN_AUTO give SINXOS_TEXT_ALIGN_LEFT else leave unchanged, write back the calculated align here
 * @param base_dir  Unused
 * @param txt       Unused
 */
static inline void sinxos_bidi_calculate_align(sinxos_text_align_t * align, sinxos_base_dir_t * base_dir, const char * txt)
{
    if(*align == SINXOS_TEXT_ALIGN_AUTO) * align = SINXOS_TEXT_ALIGN_LEFT;
}

#endif

#ifdef __cplusplus
} /*extern "C"*/
#endif
