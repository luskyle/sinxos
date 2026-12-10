/*************************************************************************************
* 
* LGPL Licence
* 
* Copyright (C) 2024-2029 luzhanhui, BOE. All right reserved.
*
* sinxos-ext-gui is free software: you can redistribute it and/or modify
* it under the terms of the GNU Lesser General Public License as published by 
* the Free Software Foundation, either version 3 of the License, or 
* (at your option) any later version.
*
* This program is distributed in the hope that it will be useful, but
* WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY 
* or FITNESS FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License for 
* more details.
*
* You should have received a copy of the GNU Lesser General Public License along 
* with sinxos-ext-gui. If not, see <https://www.gnu.org/licenses/>.
*
*************************************************************************************/

#pragma once

#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/gui/controls/sinxos-text.h"


#define SINXOS_LABEL_DOT_NUM 3
#define SINXOS_LABEL_POS_LAST 0xFFFF
#define CONFIG_LABEL_TEXT_SELECTION_OFF SINXOS_DRAW_LABEL_NO_TXT_SEL
#if CONFIG_CONTROLS_HAS_DEFAULT_VALUE
#define SINXOS_LABEL_DEFAULT_TEXT "Text"
#else
#define SINXOS_LABEL_DEFAULT_TEXT ""
#endif

SINXOS_EXPORT_CONST_INT(SINXOS_LABEL_DOT_NUM);
SINXOS_EXPORT_CONST_INT(SINXOS_LABEL_POS_LAST);
SINXOS_EXPORT_CONST_INT(CONFIG_LABEL_TEXT_SELECTION_OFF);

typedef struct _sinxos_text_t{
    sinxos_obj_t obj;
    char * text;
    union {
        char * tmp_ptr; /*Pointer to the allocated memory containing the character replaced by dots*/
        char tmp[SINXOS_LABEL_DOT_NUM + 1]; /*Directly store the characters if <=4 characters*/
    } dot;
    uint32_t dot_end;  /*The real text length, used in dot mode*/

#if CONFIG_LABEL_LONG_TXT_HINT
    sinxos_draw_label_hint_t hint;
#endif

#if CONFIG_LABEL_TEXT_SELECTION
    uint32_t sel_start;
    uint32_t sel_end;
#endif

    sinxos_point_t size_cache; /*Text size cache*/
    sinxos_point_t offset; /*Text draw position offset*/
    sinxos_text_long_mode_t long_mode : 3; /*Determine what to do with the long texts*/
    uint8_t static_txt : 1;             /*Flag to indicate the text is static*/
    uint8_t expand : 1;                 /*Ignore real width (used by the library with SINXOS_LABEL_LONG_SCROLL)*/
    uint8_t dot_tmp_alloc : 1;          /*1: dot is allocated, 0: dot directly holds up to 4 chars*/
    uint8_t invalid_size_cache : 1;     /*1: Recalculate size and update cache*/
} sinxos_text_t;


/**
 * Set a static text. It will not be saved by the label so the 'text' variable
 * has to be 'alive' while the label exists.
 * @param obj           pointer to a label object
 * @param text          pointer to a text. NULL to refresh with the current text.
 */
void sinxos_text_set_text_static(sinxos_obj_t * obj, const char * text);

/**
 * Set the behavior of the label with text longer than the object size
 * @param obj           pointer to a label object
 * @param long_mode     the new mode from 'lv_label_long_mode' enum.
 *                      In LV_LONG_WRAP/DOT/SCROLL/SCROLL_CIRC the size of the label should be set AFTER this function
 */
void sinxos_text_set_long_mode(sinxos_obj_t * obj, sinxos_text_long_mode_t long_mode);

/**
 * Set where text selection should start
 * @param obj       pointer to a label object
 * @param index     character index from where selection should start. `CONFIG_LABEL_TEXT_SELECTION_OFF` for no selection
 */
void sinxos_text_set_text_selection_start(sinxos_obj_t * obj, uint32_t index);

/**
 * Set where text selection should end
 * @param obj       pointer to a label object
 * @param index     character index where selection should end. `CONFIG_LABEL_TEXT_SELECTION_OFF` for no selection
 */
void sinxos_text_set_text_selection_end(sinxos_obj_t * obj, uint32_t index);

/**
 * Get the long mode of a label
 * @param obj       pointer to a label object
 * @return          the current long mode
 */
sinxos_text_long_mode_t sinxos_text_get_long_mode(const sinxos_obj_t * obj);

/**
 * Get the relative x and y coordinates of a letter
 * @param obj       pointer to a label object
 * @param char_id   index of the character [0 ... text length - 1].
 *                  Expressed in character index, not byte index (different in UTF-8)
 * @param pos       store the result here (E.g. index = 0 gives 0;0 coordinates if the text if aligned to the left)
 */
void sinxos_text_get_letter_pos(const sinxos_obj_t * obj, uint32_t char_id, sinxos_point_t * pos);

/**
 * Get the index of letter on a relative point of a label.
 * @param obj       pointer to label object
 * @param pos_in    pointer to point with coordinates on a the label
 * @param bidi      whether to use bidi processed
 * @return          The index of the letter on the 'pos_p' point (E.g. on 0;0 is the 0. letter if aligned to the left)
 *                  Expressed in character index and not byte index (different in UTF-8)
 */
uint32_t sinxos_text_get_letter_on(const sinxos_obj_t * obj, sinxos_point_t * pos_in, bool bidi);

/**
 * Check if a character is drawn under a point.
 * @param obj       pointer to a label object
 * @param pos       Point to check for character under
 * @return          whether a character is drawn under the point
 */
bool sinxos_text_is_char_under_pos(const sinxos_obj_t * obj, sinxos_point_t * pos);

/**
 * @brief Get the selection start index.
 * @param obj       pointer to a label object.
 * @return          selection start index. `CONFIG_LABEL_TEXT_SELECTION_OFF` if nothing is selected.
 */
uint32_t sinxos_text_get_text_selection_start(const sinxos_obj_t * obj);

/**
 * @brief Get the selection end index.
 * @param obj       pointer to a label object.
 * @return          selection end index. `sinxos_text_tXT_SEL_OFF` if nothing is selected.
 */
uint32_t sinxos_text_get_text_selection_end(const sinxos_obj_t * obj);


/**
 * Insert a text to a label. The label text can not be static.
 * @param obj       pointer to a label object
 * @param pos       character index to insert. Expressed in character index and not byte index.
 *                  0: before first char. SINXOS_LABEL_POS_LAST: after last char.
 * @param txt       pointer to the text to insert
 */
void sinxos_text_ins_text(sinxos_obj_t * obj, uint32_t pos, const char * txt);

/**
 * Delete characters from a label. The label text can not be static.
 * @param obj       pointer to a label object
 * @param pos       character index from where to cut. Expressed in character index and not byte index.
 *                  0: start in from of the first character
 * @param cnt       number of characters to cut
 */
void sinxos_text_cut_text(sinxos_obj_t * obj, uint32_t pos, uint32_t cnt);