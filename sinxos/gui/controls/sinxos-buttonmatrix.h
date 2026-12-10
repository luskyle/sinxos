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


/*********************
 *      DEFINES
 *********************/
#define SINXOS_BUTTONMATRIX_BUTTON_NONE 0xFFFF
SINXOS_EXPORT_CONST_INT(SINXOS_BUTTONMATRIX_BUTTON_NONE);

/**********************
 *      TYPEDEFS
 **********************/

typedef uint32_t sinxos_buttonmatrix_ctrl_t;

typedef bool (*sinxos_buttonmatrix_button_draw_cb_t)(sinxos_obj_t * btnm, uint32_t btn_id, const sinxos_area_t * draw_area,
                                                 const sinxos_area_t * clip_area);

/*Data of button matrix*/
typedef struct {
    sinxos_obj_t obj;
    const char ** map_p;                              /*Pointer to the current map*/
    sinxos_area_t * button_areas;                         /*Array of areas of buttons*/
    sinxos_buttonmatrix_ctrl_t * ctrl_bits;                       /*Array of control bytes*/
    uint32_t btn_cnt;                                 /*Number of button in 'map_p'(Handled by the library)*/
    uint32_t row_cnt;                                 /*Number of rows in 'map_p'(Handled by the library)*/
    uint32_t btn_id_sel;    /*Index of the active button (being pressed/released etc) or SINXOS_BUTTONMATRIX_BUTTON_NONE*/
    uint32_t one_check : 1;  /*Single button toggled at once*/
} sinxos_buttonmatrix_t;

/** Type to store button control bits (disabled, hidden etc.)
 * The first 3 bits are used to store the width*/
enum _sinxos_buttonmatrix_ctrl_t {
    SINXOS_BUTTONMATRIX_WIDTH            = 0x000F, /**< Reserved to store the size units*/
    SINXOS_BUTTONMATRIX_CTRL_HIDDEN       = 0x0010, /**< Button hidden*/
    SINXOS_BUTTONMATRIX_CTRL_NO_REPEAT    = 0x0020, /**< Do not repeat press this button.*/
    SINXOS_BUTTONMATRIX_CTRL_DISABLED     = 0x0040, /**< Disable this button.*/
    SINXOS_BUTTONMATRIX_CTRL_CHECKABLE    = 0x0080, /**< The button can be toggled.*/
    SINXOS_BUTTONMATRIX_CTRL_CHECKED      = 0x0100, /**< Button is currently toggled (e.g. checked).*/
    SINXOS_BUTTONMATRIX_CTRL_CLICK_TRIG   = 0x0200, /**< 1: Send LV_EVENT_VALUE_CHANGE on CLICK, 0: Send LV_EVENT_VALUE_CHANGE on PRESS*/
    SINXOS_BUTTONMATRIX_CTRL_POPOVER      = 0x0400, /**< Show a popover when pressing this key*/
    SINXOS_BUTTONMATRIX_CTRL_RESERVED_1  = 0x0800, /**< Reserved for later use*/
    SINXOS_BUTTONMATRIX_CTRL_RESERVED_2  = 0x1000, /**< Reserved for later use*/
    SINXOS_BUTTONMATRIX_CTRL_RESERVED_3  = 0x2000, /**< Reserved for later use*/
    SINXOS_BUTTONMATRIX_CTRL_CUSTOM_1     = 0x4000, /**< Custom free to use flag*/
    SINXOS_BUTTONMATRIX_CTRL_CUSTOM_2     = 0x8000, /**< Custom free to use flag*/
};

extern const sinxos_obj_class_t sinxos_buttonmatrix_class;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create a button matrix object
 * @param parent    pointer to an object, it will be the parent of the new button matrix
 * @return          pointer to the created button matrix
 */
sinxos_obj_t * sinxos_buttonmatrix_create(sinxos_obj_t * parent);

/*=====================
 * Setter functions
 *====================*/

/**
 * Set a new map. Buttons will be created/deleted according to the map. The
 * button matrix keeps a reference to the map and so the string array must not
 * be deallocated during the life of the matrix.
 * @param obj       pointer to a button matrix object
 * @param map       pointer a string array. The last string has to be: "". Use "\n" to make a line break.
 */
void sinxos_buttonmatrix_set_map(sinxos_obj_t * obj, const char * map[]);

/**
 * Set the button control map (hidden, disabled etc.) for a button matrix.
 * The control map array will be copied and so may be deallocated after this
 * function returns.
 * @param obj       pointer to a button matrix object
 * @param ctrl_map  pointer to an array of `lv_button_ctrl_t` control bytes. The
 *                  length of the array and position of the elements must match
 *                  the number and order of the individual buttons (i.e. excludes
 *                  newline entries).
 *                  An element of the map should look like e.g.:
 *                 `ctrl_map[0] = width | SINXOS_BUTTONMATRIX_CTRL_NO_REPEAT |  LV_BUTTONMATRIX_CTRL_TGL_ENABLE`
 */
void sinxos_buttonmatrix_set_ctrl_map(sinxos_obj_t * obj, const sinxos_buttonmatrix_ctrl_t ctrl_map[]);

/**
 * Set the selected buttons
 * @param obj        pointer to button matrix object
 * @param btn_id     0 based index of the button to modify. (Not counting new lines)
 */
void sinxos_buttonmatrix_set_selected_button(sinxos_obj_t * obj, uint32_t btn_id);

/**
 * Set the attributes of a button of the button matrix
 * @param obj       pointer to button matrix object
 * @param btn_id    0 based index of the button to modify. (Not counting new lines)
 * @param ctrl      OR-ed attributes. E.g. `SINXOS_BUTTONMATRIX_CTRL_NO_REPEAT | SINXOS_BUTTONMATRIX_CTRL_CHECKABLE`
 */
void sinxos_buttonmatrix_set_button_ctrl(sinxos_obj_t * obj, uint32_t btn_id, sinxos_buttonmatrix_ctrl_t ctrl);

/**
 * Clear the attributes of a button of the button matrix
 * @param obj       pointer to button matrix object
 * @param btn_id    0 based index of the button to modify. (Not counting new lines)
 * @param ctrl      OR-ed attributes. E.g. `SINXOS_BUTTONMATRIX_CTRL_NO_REPEAT | SINXOS_BUTTONMATRIX_CTRL_CHECKABLE`
 */
void sinxos_buttonmatrix_clear_button_ctrl(sinxos_obj_t * obj, uint32_t btn_id, sinxos_buttonmatrix_ctrl_t ctrl);

/**
 * Set attributes of all buttons of a button matrix
 * @param obj       pointer to a button matrix object
 * @param ctrl      attribute(s) to set from `sinxos_buttonmatrix_ctrl_t`. Values can be ORed.
 */
void sinxos_buttonmatrix_set_button_ctrl_all(sinxos_obj_t * obj, sinxos_buttonmatrix_ctrl_t ctrl);

/**
 * Clear the attributes of all buttons of a button matrix
 * @param obj       pointer to a button matrix object
 * @param ctrl      attribute(s) to set from `sinxos_buttonmatrix_ctrl_t`. Values can be ORed.
 * @param en        true: set the attributes; false: clear the attributes
 */
void sinxos_buttonmatrix_clear_button_ctrl_all(sinxos_obj_t * obj, sinxos_buttonmatrix_ctrl_t ctrl);

/**
 * Set a single button's relative width.
 * This method will cause the matrix be regenerated and is a relatively
 * expensive operation. It is recommended that initial width be specified using
 * `sinxos_buttonmatrix_set_ctrl_map` and this method only be used for dynamic changes.
 * @param obj       pointer to button matrix object
 * @param btn_id    0 based index of the button to modify.
 * @param width     relative width compared to the buttons in the same row. [1..15]
 */
void sinxos_buttonmatrix_set_button_width(sinxos_obj_t * obj, uint32_t btn_id, uint32_t width);

/**
 * Make the button matrix like a selector widget (only one button may be checked at a time).
 * `SINXOS_BUTTONMATRIX_CTRL_CHECKABLE` must be enabled on the buttons to be selected using
 * `lv_buttonmatrix_set_ctrl()` or `sinxos_buttonmatrix_set_button_ctrl_all()`.
 * @param obj       pointer to a button matrix object
 * @param en        whether "one check" mode is enabled
 */
void sinxos_buttonmatrix_set_one_checked(sinxos_obj_t * obj, bool en);

/*=====================
 * Getter functions
 *====================*/

/**
 * Get the current map of a button matrix
 * @param obj       pointer to a button matrix object
 * @return          the current map
 */
const char ** sinxos_buttonmatrix_get_map(const sinxos_obj_t * obj);

/**
 * Get the index of the lastly "activated" button by the user (pressed, released, focused etc)
 * Useful in the `event_cb` to get the text of the button, check if hidden etc.
 * @param obj       pointer to button matrix object
 * @return          index of the last released button (SINXOS_BUTTONMATRIX_BUTTON_NONE: if unset)
 */
uint32_t sinxos_buttonmatrix_get_selected_button(const sinxos_obj_t * obj);

/**
 * Get the button's text
 * @param obj       pointer to button matrix object
 * @param btn_id    the index a button not counting new line characters.
 * @return          text of btn_index` button
 */
const char * sinxos_buttonmatrix_get_button_text(const sinxos_obj_t * obj, uint32_t btn_id);

/**
 * Get the whether a control value is enabled or disabled for button of a button matrix
 * @param obj       pointer to a button matrix object
 * @param btn_id    the index of a button not counting new line characters.
 * @param ctrl      control values to check (ORed value can be used)
 * @return          true: the control attribute is enabled false: disabled
 */
bool sinxos_buttonmatrix_has_button_ctrl(sinxos_obj_t * obj, uint32_t btn_id, sinxos_buttonmatrix_ctrl_t ctrl);

/**
 * Tell whether "one check" mode is enabled or not.
 * @param obj       Button matrix object
 * @return          true: "one check" mode is enabled; false: disabled
 */
bool sinxos_buttonmatrix_get_one_checked(const sinxos_obj_t * obj);

#ifdef __cplusplus
} /*extern "C"*/
#endif
