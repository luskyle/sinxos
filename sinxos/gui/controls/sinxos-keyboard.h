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
#include "sinxos/gui/core/ltd-obj.h"
#include "sinxos/gui/controls/ltd-buttonmatrix.h"


#define LTD_KEYBOARD_CTRL_BUTTON_FLAGS (LTD_BUTTONMATRIX_CTRL_NO_REPEAT | LTD_BUTTONMATRIX_CTRL_CLICK_TRIG | LTD_BUTTONMATRIX_CTRL_CHECKED)


/** Current keyboard mode.*/
enum _ltd_keyboard_mode_t {
    LTD_KEYBOARD_MODE_TEXT_LOWER,
    LTD_KEYBOARD_MODE_TEXT_UPPER,
    LTD_KEYBOARD_MODE_SPECIAL,
    LTD_KEYBOARD_MODE_NUMBER,
    LTD_KEYBOARD_MODE_USER_1,
    LTD_KEYBOARD_MODE_USER_2,
    LTD_KEYBOARD_MODE_USER_3,
    LTD_KEYBOARD_MODE_USER_4,
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    LTD_KEYBOARD_MODE_TEXT_ARABIC
#endif
};

typedef uint8_t ltd_keyboard_mode_t;

/*Data of keyboard*/
typedef struct {
    ltd_buttonmatrix_t btnm;
    ltd_obj_t * ta;              /*Pointer to the assigned text area*/
    ltd_keyboard_mode_t mode;    /*Key map type*/
    uint8_t popovers : 1;       /*Show button titles in popovers on press*/
} ltd_keyboard_t;

 extern const ltd_obj_class_t ltd_keyboard_class;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create a Keyboard object
 * @param parent    pointer to an object, it will be the parent of the new keyboard
 * @return          pointer to the created keyboard
 */
ltd_obj_t * ltd_keyboard_create(ltd_obj_t * parent);

/*=====================
 * Setter functions
 *====================*/

/**
 * Assign a Text Area to the Keyboard. The pressed characters will be put there.
 * @param kb        pointer to a Keyboard object
 * @param ta        pointer to a Text Area object to write there
 */
void ltd_keyboard_set_textarea(ltd_obj_t * kb, ltd_obj_t * ta);

/**
 * Set a new a mode (text or number map)
 * @param kb        pointer to a Keyboard object
 * @param mode      the mode from 'ltd_keyboard_mode_t'
 */
void ltd_keyboard_set_mode(ltd_obj_t * kb, ltd_keyboard_mode_t mode);

/**
 * Show the button title in a popover when pressed.
 * @param kb        pointer to a Keyboard object
 * @param en        whether "popovers" mode is enabled
 */
void ltd_keyboard_set_popovers(ltd_obj_t * kb, bool en);

/**
 * Set a new map for the keyboard
 * @param kb        pointer to a Keyboard object
 * @param mode      keyboard map to alter 'ltd_keyboard_mode_t'
 * @param map       pointer to a string array to describe the map.
 *                  See 'ltd_buttonmatrix_set_map()' for more info.
 * @param ctrl_map  See 'ltd_buttonmatrix_set_ctrl_map()' for more info.

 */
void ltd_keyboard_set_map(ltd_obj_t * kb, ltd_keyboard_mode_t mode, const char * map[], const ltd_buttonmatrix_ctrl_t ctrl_map[]);


/**
 * Assign a Text Area to the Keyboard. The pressed characters will be put there.
 * @param kb        pointer to a Keyboard object
 * @return          pointer to the assigned Text Area object
 */
ltd_obj_t * ltd_keyboard_get_textarea(const ltd_obj_t * kb);

/**
 * Set a new a mode (text or number map)
 * @param kb        pointer to a Keyboard object
 * @return          the current mode from 'ltd_keyboard_mode_t'
 */
ltd_keyboard_mode_t ltd_keyboard_get_mode(const ltd_obj_t * kb);

/**
 * Tell whether "popovers" mode is enabled or not.
 * @param obj       pointer to a Keyboard object
 * @return          true: "popovers" mode is enabled; false: disabled
 */
bool ltd_buttonmatrix_get_popovers(const ltd_obj_t * obj);

/**
 * Get the current map of a keyboard
 * @param kb        pointer to a keyboard object
 * @return          the current map
 */
static inline const char ** ltd_keyboard_get_map_array(const ltd_obj_t * kb)
{
    return ltd_buttonmatrix_get_map(kb);
}

/**
 * Get the index of the lastly "activated" button by the user (pressed, released, focused etc)
 * Useful in the `event_cb` to get the text of the button, check if hidden etc.
 * @param obj       pointer to button matrix object
 * @return          index of the last released button (LTD_BUTTONMATRIX_BUTTON_NONE: if unset)
 */
static inline uint32_t ltd_keyboard_get_selected_button(const ltd_obj_t * obj)
{
    return ltd_buttonmatrix_get_selected_button(obj);
}

/**
 * Get the button's text
 * @param obj       pointer to button matrix object
 * @param btn_id    the index a button not counting new line characters.
 * @return          text of btn_index` button
 */
static inline const char * ltd_keyboard_get_button_text(const ltd_obj_t * obj, uint32_t btn_id)
{
    return ltd_buttonmatrix_get_button_text(obj, btn_id);
}

/*=====================
 * Other functions
 *====================*/

/**
 * Default keyboard event to add characters to the Text area and change the map.
 * If a custom `event_cb` is added to the keyboard this function can be called from it to handle the
 * button clicks
 * @param e the triggering event
 */
void ltd_keyboard_def_event_cb(ltd_event_t * e);

#ifdef __cplusplus
} /*extern "C"*/
#endif
