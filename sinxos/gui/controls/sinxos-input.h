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
#include "sinxos/gui/controls/sinxos-text.h"


#define SINXOS_INPUT_CURSOR_LAST (0x7FFF) /*Put the cursor after the last character*/

SINXOS_EXPORT_CONST_INT(SINXOS_INPUT_CURSOR_LAST);

/**********************
 *      TYPEDEFS
 **********************/

/*Data of text */
typedef struct {
    sinxos_obj_t obj;
    sinxos_obj_t * label;            /*Label of the text */
    char * placeholder_txt;      /*Place holder label. only visible if text is an empty string*/
    char * pwd_tmp;              /*Used to store the original text in password mode*/
    char * pwd_bullet;           /*Replacement characters displayed in password mode*/
    const char * accepted_chars; /*Only these characters will be accepted. NULL: accept all*/
    uint32_t max_length;         /*The max. number of characters. 0: no limit*/
    uint32_t pwd_show_time;      /*Time to show characters in password mode before change them to '*'*/
    struct {
        int32_t valid_x;        /*Used when stepping up/down to a shorter line.
                                    *(Used by the library)*/
        uint32_t pos;              /*The current cursor position
                                    *(0: before 1st letter; 1: before 2nd letter ...)*/
        sinxos_area_t area;            /*Cursor  relative to the Text */
        uint32_t txt_byte_pos;     /*Byte index of the letter after (on) the cursor*/
        uint8_t show : 1;          /*Cursor is visible now or not (Handled by the library)*/
        uint8_t click_pos : 1;     /*1: Enable positioning the cursor by clicking the text */
    } cursor;
#if CONFIG_LABEL_TEXT_SELECTION
    uint32_t sel_start;  /*Temporary values for text selection*/
    uint32_t sel_end;
    uint8_t text_sel_in_prog : 1; /*User is in process of selecting*/
    uint8_t text_sel_en : 1;      /*Text can be selected on this text */
#endif
    uint8_t pwd_mode : 1; /*Replace characters with '*'*/
    uint8_t one_line : 1; /*One line mode (ignore line breaks)*/
} sinxos_input_t;

 extern const sinxos_obj_class_t sinxos_input_class;

enum {
    SINXOS_PART_INPUT_PLACEHOLDER = SINXOS_PART_CUSTOM_FIRST,
};

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create a text  object
 * @param parent    pointer to an object, it will be the parent of the new text 
 * @return          pointer to the created text 
 */
sinxos_obj_t * sinxos_input_create(sinxos_obj_t * parent);

/*======================
 * Add/remove functions
 *=====================*/

/**
 * Insert a character to the current cursor position.
 * To add a wide char, e.g. 'Á' use `_sinxos_text_encoded_conv_wc('Á')`
 * @param obj       pointer to a text  object
 * @param c         a character (e.g. 'a')
 */
void sinxos_input_add_char(sinxos_obj_t * obj, uint32_t c);

/**
 * Insert a text to the current cursor position
 * @param obj       pointer to a text  object
 * @param txt       a '\0' terminated string to insert
 */
void sinxos_input_add_text(sinxos_obj_t * obj, const char * txt);

/**
 * Delete a the left character from the current cursor position
 * @param obj       pointer to a text  object
 */
void sinxos_input_delete_char(sinxos_obj_t * obj);

/**
 * Delete the right character from the current cursor position
 * @param obj       pointer to a text  object
 */
void sinxos_input_delete_char_forward(sinxos_obj_t * obj);

/*=====================
 * Setter functions
 *====================*/

/**
 * Set the text of a text 
 * @param obj       pointer to a text  object
 * @param txt       pointer to the text
 */
void sinxos_input_set_text(sinxos_obj_t * obj, const char * txt);

/**
 * Set the placeholder text of a text 
 * @param obj       pointer to a text  object
 * @param txt       pointer to the text
 */
void sinxos_input_set_placeholder_text(sinxos_obj_t * obj, const char * txt);

/**
 * Set the cursor position
 * @param obj       pointer to a text  object
 * @param pos       the new cursor position in character index
 *                  < 0 : index from the end of the text
 *                  lv_input_CURSOR_LAST: go after the last character
 */
void sinxos_input_set_cursor_pos(sinxos_obj_t * obj, int32_t pos);

/**
 * Enable/Disable the positioning of the cursor by clicking the text on the text .
 * @param obj       pointer to a text  object
 * @param en        true: enable click positions; false: disable
 */
void sinxos_input_set_cursor_click_pos(sinxos_obj_t * obj, bool en);

/**
 * Enable/Disable password mode
 * @param obj       pointer to a text  object
 * @param en        true: enable, false: disable
 */
void sinxos_input_set_password_mode(sinxos_obj_t * obj, bool en);

/**
 * Set the replacement characters to show in password mode
 * @param obj       pointer to a text  object
 * @param bullet    pointer to the replacement text
 */
void sinxos_input_set_password_bullet(sinxos_obj_t * obj, const char * bullet);

/**
 * Configure the text  to one line or back to normal
 * @param obj       pointer to a text  object
 * @param en        true: one line, false: normal
 */
void sinxos_input_set_one_line(sinxos_obj_t * obj, bool en);

/**
 * Set a list of characters. Only these characters will be accepted by the text 
 * @param obj       pointer to a text  object
 * @param list      list of characters. Only the pointer is saved. E.g. "+-.,0123456789"
 */
void sinxos_input_set_accepted_chars(sinxos_obj_t * obj, const char * list);

/**
 * Set max length of a Text .
 * @param obj       pointer to a text  object
 * @param num       the maximal number of characters can be added (`sinxos_input_set_text` ignores it)
 */
void sinxos_input_set_max_length(sinxos_obj_t * obj, uint32_t num);

/**
 * In `GUI_EVENT_INSERT` the text which planned to be inserted can be replaced by an other text.
 * It can be used to add automatic formatting to the text .
 * @param obj       pointer to a text  object
 * @param txt       pointer to a new string to insert. If `""` no text will be added.
 *                  The variable must be live after the `event_cb` exists. (Should be `global` or `static`)
 */
void sinxos_input_set_insert_replace(sinxos_obj_t * obj, const char * txt);

/**
 * Enable/disable selection mode.
 * @param obj       pointer to a text  object
 * @param en        true or false to enable/disable selection mode
 */
void sinxos_input_set_text_selection(sinxos_obj_t * obj, bool en);

/**
 * Set how long show the password before changing it to '*'
 * @param obj       pointer to a text  object
 * @param time      show time in milliseconds. 0: hide immediately.
 */
void sinxos_input_set_password_show_time(sinxos_obj_t * obj, uint32_t time);

/**
 * Deprecated: use the normal text_align style property instead
 * Set the label's alignment.
 * It sets where the label is aligned (in one line mode it can be smaller than the text )
 * and how the lines of the  align in case of multiline text 
 * @param obj       pointer to a text  object
 * @param align     the align mode from ::sinxos_text_align_t
 */
void sinxos_input_set_align(sinxos_obj_t * obj, sinxos_text_align_t align);

/*=====================
 * Getter functions
 *====================*/

/**
 * Get the text of a text . In password mode it gives the real text (not '*'s).
 * @param obj       pointer to a text  object
 * @return          pointer to the text
 */
const char * sinxos_input_get_text(const sinxos_obj_t * obj);

/**
 * Get the placeholder text of a text 
 * @param obj       pointer to a text  object
 * @return          pointer to the text
 */
const char * sinxos_input_get_placeholder_text(sinxos_obj_t * obj);

/**
 * Get the label of a text 
 * @param obj       pointer to a text  object
 * @return          pointer to the label object
 */
sinxos_obj_t * sinxos_input_get_label(const sinxos_obj_t * obj);

/**
 * Get the current cursor position in character index
 * @param obj       pointer to a text  object
 * @return          the cursor position
 */
uint32_t sinxos_input_get_cursor_pos(const sinxos_obj_t * obj);

/**
 * Get whether the cursor click positioning is enabled or not.
 * @param obj       pointer to a text  object
 * @return          true: enable click positions; false: disable
 */
bool sinxos_input_get_cursor_click_pos(sinxos_obj_t * obj);

/**
 * Get the password mode attribute
 * @param obj       pointer to a text  object
 * @return          true: password mode is enabled, false: disabled
 */
bool sinxos_input_get_password_mode(const sinxos_obj_t * obj);

/**
 * Get the replacement characters to show in password mode
 * @param obj       pointer to a text  object
 * @return          pointer to the replacement text
 */
const char * sinxos_input_get_password_bullet(sinxos_obj_t * obj);

/**
 * Get the one line configuration attribute
 * @param obj       pointer to a text  object
 * @return          true: one line configuration is enabled, false: disabled
 */
bool sinxos_input_get_one_line(const sinxos_obj_t * obj);

/**
 * Get a list of accepted characters.
 * @param obj       pointer to a text  object
 * @return          list of accented characters.
 */
const char * sinxos_input_get_accepted_chars(sinxos_obj_t * obj);

/**
 * Get max length of a Text .
 * @param obj       pointer to a text  object
 * @return          the maximal number of characters to be add
 */
uint32_t sinxos_input_get_max_length(sinxos_obj_t * obj);

/**
 * Find whether text is selected or not.
 * @param obj       pointer to a text  object
 * @return          whether text is selected or not
 */
bool sinxos_input_text_is_selected(const sinxos_obj_t * obj);

/**
 * Find whether selection mode is enabled.
 * @param obj       pointer to a text  object
 * @return          true: selection mode is enabled, false: disabled
 */
bool sinxos_input_get_text_selection(sinxos_obj_t * obj);

/**
 * Set how long show the password before changing it to '*'
 * @param obj       pointer to a text  object
 * @return          show time in milliseconds. 0: hide immediately.
 */
uint32_t sinxos_input_get_password_show_time(sinxos_obj_t * obj);

/**
 * Get a the character from the current cursor position
 * @param obj       pointer to a text  object
 * @return          a the character or 0
 */
uint32_t sinxos_input_get_current_char(sinxos_obj_t * obj);

/*=====================
 * Other functions
 *====================*/

/**
 * Clear the selection on the text .
 * @param obj       pointer to a text  object
 */
void sinxos_input_clear_selection(sinxos_obj_t * obj);

/**
 * Move the cursor one character right
 * @param obj       pointer to a text  object
 */
void sinxos_input_cursor_right(sinxos_obj_t * obj);

/**
 * Move the cursor one character left
 * @param obj       pointer to a text  object
 */
void sinxos_input_cursor_left(sinxos_obj_t * obj);

/**
 * Move the cursor one line down
 * @param obj       pointer to a text  object
 */
void sinxos_input_cursor_down(sinxos_obj_t * obj);

/**
 * Move the cursor one line up
 * @param obj       pointer to a text  object
 */
void sinxos_input_cursor_up(sinxos_obj_t * obj);


#ifdef __cplusplus
} /*extern "C"*/
#endif