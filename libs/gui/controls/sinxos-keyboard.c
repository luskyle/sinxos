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

#include "sinxos/gui/controls/sinxos-keyboard.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/gui/controls/sinxos-input.h"
#include "sinxos/assert.h"

#ifdef CONFIG_USE_KEYBOARD

#define MY_CLASS    &sinxos_keyboard_class
#define SINXOS_KB_BTN(width) SINXOS_BUTTONMATRIX_CTRL_POPOVER | width


static void sinxos_keyboard_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);

static void sinxos_keyboard_update_map(sinxos_obj_t * obj);

static void sinxos_keyboard_update_ctrl_map(sinxos_obj_t * obj);


const sinxos_obj_class_t sinxos_keyboard_class = {
    .constructor_cb = sinxos_keyboard_constructor,
    .width_def = SINXOS_PCT(100),
    .height_def = SINXOS_PCT(50),
    .instance_size = sizeof(sinxos_keyboard_t),
    .editable = 1,
    .base_class = &sinxos_buttonmatrix_class,
    .name = "keyboard",
};

static const char * const default_kb_map_lc[] = {"1#", "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", SINXOS_SYMBOL_BACKSPACE, "\n",
                                                 "ABC", "a", "s", "d", "f", "g", "h", "j", "k", "l", SINXOS_SYMBOL_NEW_LINE, "\n",
                                                 "_", "-", "z", "x", "c", "v", "b", "n", "m", ".", ",", ":", "\n",
                                                 SINXOS_SYMBOL_KEYBOARD,
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
                                                 "أب",
#endif
                                                 SINXOS_SYMBOL_LEFT, " ", SINXOS_SYMBOL_RIGHT, SINXOS_SYMBOL_OK, ""
                                                };

static const sinxos_buttonmatrix_ctrl_t default_kb_ctrl_lc_map[] = {
    SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 5, SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_BUTTONMATRIX_CTRL_CHECKED | 7,
    SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 6, SINXOS_KB_BTN(3), SINXOS_KB_BTN(3), SINXOS_KB_BTN(3), SINXOS_KB_BTN(3), SINXOS_KB_BTN(3), SINXOS_KB_BTN(3), SINXOS_KB_BTN(3), SINXOS_KB_BTN(3), SINXOS_KB_BTN(3), SINXOS_BUTTONMATRIX_CTRL_CHECKED | 7,
    SINXOS_BUTTONMATRIX_CTRL_CHECKED | SINXOS_KB_BTN(1), SINXOS_BUTTONMATRIX_CTRL_CHECKED | SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_BUTTONMATRIX_CTRL_CHECKED | SINXOS_KB_BTN(1), SINXOS_BUTTONMATRIX_CTRL_CHECKED | SINXOS_KB_BTN(1), SINXOS_BUTTONMATRIX_CTRL_CHECKED | SINXOS_KB_BTN(1),
    SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
#endif
    SINXOS_BUTTONMATRIX_CTRL_CHECKED | 2, 6, SINXOS_BUTTONMATRIX_CTRL_CHECKED | 2, SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 2
};

static const char * const default_kb_map_uc[] = {"1#", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", SINXOS_SYMBOL_BACKSPACE, "\n",
                                                 "abc", "A", "S", "D", "F", "G", "H", "J", "K", "L", SINXOS_SYMBOL_NEW_LINE, "\n",
                                                 "_", "-", "Z", "X", "C", "V", "B", "N", "M", ".", ",", ":", "\n",
                                                 SINXOS_SYMBOL_CLOSE,
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
                                                 "أب",
#endif
                                                 SINXOS_SYMBOL_LEFT, " ", SINXOS_SYMBOL_RIGHT, SINXOS_SYMBOL_OK, ""
                                                };

static const sinxos_buttonmatrix_ctrl_t default_kb_ctrl_uc_map[] = {
    SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 5, SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_KB_BTN(4), SINXOS_BUTTONMATRIX_CTRL_CHECKED | 7,
    SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 6, SINXOS_KB_BTN(3), SINXOS_KB_BTN(3), SINXOS_KB_BTN(3), SINXOS_KB_BTN(3), SINXOS_KB_BTN(3), SINXOS_KB_BTN(3), SINXOS_KB_BTN(3), SINXOS_KB_BTN(3), SINXOS_KB_BTN(3), SINXOS_BUTTONMATRIX_CTRL_CHECKED | 7,
    SINXOS_BUTTONMATRIX_CTRL_CHECKED | SINXOS_KB_BTN(1), SINXOS_BUTTONMATRIX_CTRL_CHECKED | SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_BUTTONMATRIX_CTRL_CHECKED | SINXOS_KB_BTN(1), SINXOS_BUTTONMATRIX_CTRL_CHECKED | SINXOS_KB_BTN(1), SINXOS_BUTTONMATRIX_CTRL_CHECKED | SINXOS_KB_BTN(1),
    SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
#endif
    SINXOS_BUTTONMATRIX_CTRL_CHECKED | 2, 6, SINXOS_BUTTONMATRIX_CTRL_CHECKED | 2, SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 2
};
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
static const char * const default_kb_map_ar[] = {
    "1#", "ض", "ص", "ث", "ق", "ف", "غ", "ع", "ه", "خ", "ح", "ج", "\n",
    "ش", "س", "ي", "ب", "ل", "ا", "ت", "ن", "م", "ك", "ط", SINXOS_SYMBOL_BACKSPACE, "\n",
    "ذ", "ء", "ؤ", "ر", "ى", "ة", "و", "ز", "ظ", "د", "ز", "ظ", "د", "\n",
    SINXOS_SYMBOL_CLOSE, "abc", SINXOS_SYMBOL_LEFT, " ", SINXOS_SYMBOL_RIGHT, SINXOS_SYMBOL_NEW_LINE, SINXOS_SYMBOL_OK, ""
};

static const sinxos_buttonmatrix_ctrl_t default_kb_ctrl_ar_map[] = {
    SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 5, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
    4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 7,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 2, SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 2, 2, 6, 2, 3, SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 2
};
#endif

static const char * const default_kb_map_spec[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", SINXOS_SYMBOL_BACKSPACE, "\n",
                                                   "abc", "+", "&", "/", "*", "=", "%", "!", "?", "#", "<", ">", "\n",
                                                   "\\",  "@", "$", "(", ")", "{", "}", "[", "]", ";", "\"", "'", "\n",
                                                   SINXOS_SYMBOL_KEYBOARD,
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
                                                   "أب",
#endif
                                                   SINXOS_SYMBOL_LEFT, " ", SINXOS_SYMBOL_RIGHT, SINXOS_SYMBOL_OK, ""
                                                  };

static const sinxos_buttonmatrix_ctrl_t default_kb_ctrl_spec_map[] = {
    SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_BUTTONMATRIX_CTRL_CHECKED | 2,
    SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 2, SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1),
    SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1), SINXOS_KB_BTN(1),
    SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
#endif
    SINXOS_BUTTONMATRIX_CTRL_CHECKED | 2, 6, SINXOS_BUTTONMATRIX_CTRL_CHECKED | 2, SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 2
};

static const char * const default_kb_map_num[] = {"1", "2", "3", SINXOS_SYMBOL_KEYBOARD, "\n",
                                                  "4", "5", "6", SINXOS_SYMBOL_OK, "\n",
                                                  "7", "8", "9", SINXOS_SYMBOL_BACKSPACE, "\n",
                                                  "+/-", "0", ".", SINXOS_SYMBOL_LEFT, SINXOS_SYMBOL_RIGHT, ""
                                                 };

static const sinxos_buttonmatrix_ctrl_t default_kb_ctrl_num_map[] = {
    1, 1, 1, SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
    1, 1, 1, SINXOS_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
    1, 1, 1, 2,
    1, 1, 1, 1, 1
};

static const char * * kb_map[10] = {
    (const char * *)default_kb_map_lc,
    (const char * *)default_kb_map_uc,
    (const char * *)default_kb_map_spec,
    (const char * *)default_kb_map_num,
    (const char * *)default_kb_map_lc,
    (const char * *)default_kb_map_lc,
    (const char * *)default_kb_map_lc,
    (const char * *)default_kb_map_lc,
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    (const char * *)default_kb_map_ar,
#endif
    (const char * *)NULL
};
static const sinxos_buttonmatrix_ctrl_t * kb_ctrl[10] = {
    default_kb_ctrl_lc_map,
    default_kb_ctrl_uc_map,
    default_kb_ctrl_spec_map,
    default_kb_ctrl_num_map,
    default_kb_ctrl_lc_map,
    default_kb_ctrl_lc_map,
    default_kb_ctrl_lc_map,
    default_kb_ctrl_lc_map,
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    default_kb_ctrl_ar_map,
#endif
    NULL
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

sinxos_obj_t * sinxos_keyboard_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_keyboard_class, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void sinxos_keyboard_set_textarea(sinxos_obj_t * obj, sinxos_obj_t * ta)
{
    if(ta) {
        SINXOS_ASSERT_OBJ(ta, &sinxos_input_class);
    }

    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_keyboard_t * keyboard = (sinxos_keyboard_t *)obj;

    /*Hide the cursor of the old Text area if cursor management is enabled*/
    if(keyboard->ta) {
        sinxos_obj_remove_state(obj, SINXOS_STATE_FOCUSED);
    }

    keyboard->ta = ta;

    /*Show the cursor of the new Text area if cursor management is enabled*/
    if(keyboard->ta) {
        sinxos_obj_add_flag(obj, SINXOS_STATE_FOCUSED);
    }
}

void sinxos_keyboard_set_mode(sinxos_obj_t * obj, sinxos_keyboard_mode_t mode)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_keyboard_t * keyboard = (sinxos_keyboard_t *)obj;
    if(keyboard->mode == mode) return;

    keyboard->mode = mode;
    sinxos_keyboard_update_map(obj);
}

void sinxos_keyboard_set_popovers(sinxos_obj_t * obj, bool en)
{
    sinxos_keyboard_t * keyboard = (sinxos_keyboard_t *)obj;

    if(keyboard->popovers == en) {
        return;
    }

    keyboard->popovers = en;
    sinxos_keyboard_update_ctrl_map(obj);
}

void sinxos_keyboard_set_map(sinxos_obj_t * obj, sinxos_keyboard_mode_t mode, const char * map[],
                         const sinxos_buttonmatrix_ctrl_t ctrl_map[])
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    kb_map[mode] = map;
    kb_ctrl[mode] = ctrl_map;
    sinxos_keyboard_update_map(obj);
}

/*=====================
 * Getter functions
 *====================*/

sinxos_obj_t * sinxos_keyboard_get_textarea(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_keyboard_t * keyboard = (sinxos_keyboard_t *)obj;
    return keyboard->ta;
}

sinxos_keyboard_mode_t sinxos_keyboard_get_mode(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_keyboard_t * keyboard = (sinxos_keyboard_t *)obj;
    return keyboard->mode;
}

bool sinxos_buttonmatrix_get_popovers(const sinxos_obj_t * obj)
{
    sinxos_keyboard_t * keyboard = (sinxos_keyboard_t *)obj;
    return keyboard->popovers;
}

/*=====================
 * Other functions
 *====================*/

void sinxos_keyboard_def_event_cb(sinxos_event_t * e)
{
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);

    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_keyboard_t * keyboard = (sinxos_keyboard_t *)obj;
    uint32_t btn_id = sinxos_buttonmatrix_get_selected_button(obj);
    if(btn_id == SINXOS_BUTTONMATRIX_BUTTON_NONE) return;

    const char * txt = sinxos_buttonmatrix_get_button_text(obj, btn_id);
    if(txt == NULL) return;

    if(strcmp(txt, "abc") == 0) {
        keyboard->mode = SINXOS_KEYBOARD_MODE_TEXT_LOWER;
        sinxos_buttonmatrix_set_map(obj, kb_map[SINXOS_KEYBOARD_MODE_TEXT_LOWER]);
        sinxos_keyboard_update_ctrl_map(obj);
        return;
    }
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    else if(strcmp(txt, "أب") == 0) {
        keyboard->mode = SINXOS_KEYBOARD_MODE_TEXT_ARABIC;
        sinxos_buttonmatrix_set_map(obj, kb_map[SINXOS_KEYBOARD_MODE_TEXT_ARABIC]);
        sinxos_keyboard_update_ctrl_map(obj);
        return;
    }
#endif
    else if(strcmp(txt, "ABC") == 0) {
        keyboard->mode = SINXOS_KEYBOARD_MODE_TEXT_UPPER;
        sinxos_buttonmatrix_set_map(obj, kb_map[SINXOS_KEYBOARD_MODE_TEXT_UPPER]);
        sinxos_keyboard_update_ctrl_map(obj);
        return;
    }
    else if(strcmp(txt, "1#") == 0) {
        keyboard->mode = SINXOS_KEYBOARD_MODE_SPECIAL;
        sinxos_buttonmatrix_set_map(obj, kb_map[SINXOS_KEYBOARD_MODE_SPECIAL]);
        sinxos_keyboard_update_ctrl_map(obj);
        return;
    }
    else if(strcmp(txt, SINXOS_SYMBOL_CLOSE) == 0 || strcmp(txt, SINXOS_SYMBOL_KEYBOARD) == 0) {
        bool res = sinxos_obj_send_event(obj, GUI_EVENT_CANCEL, NULL);
        if(res != true) return;

        if(keyboard->ta) {
            res = sinxos_obj_send_event(keyboard->ta, GUI_EVENT_CANCEL, NULL);
            if(res != true) return;
        }
        return;
    }
    else if(strcmp(txt, SINXOS_SYMBOL_OK) == 0) {
        bool res = sinxos_obj_send_event(obj, GUI_EVENT_READY, NULL);
        if(res != true) return;

        if(keyboard->ta) {
            res = sinxos_obj_send_event(keyboard->ta, GUI_EVENT_READY, NULL);
            if(res != true) return;
        }
        return;
    }

    /*Add the characters to the text area if set*/
    if(keyboard->ta == NULL) return;

    if(strcmp(txt, "Enter") == 0 || strcmp(txt, SINXOS_SYMBOL_NEW_LINE) == 0) {
        sinxos_input_add_char(keyboard->ta, '\n');
        if(sinxos_input_get_one_line(keyboard->ta)) {
            bool res = sinxos_obj_send_event(keyboard->ta, GUI_EVENT_READY, NULL);
            if(res != true) return;
        }
    }
    else if(strcmp(txt, SINXOS_SYMBOL_LEFT) == 0) {
        sinxos_input_cursor_left(keyboard->ta);
    }
    else if(strcmp(txt, SINXOS_SYMBOL_RIGHT) == 0) {
        sinxos_input_cursor_right(keyboard->ta);
    }
    else if(strcmp(txt, SINXOS_SYMBOL_BACKSPACE) == 0) {
        sinxos_input_delete_char(keyboard->ta);
    }
    else if(strcmp(txt, "+/-") == 0) {
        uint32_t cur        = sinxos_input_get_cursor_pos(keyboard->ta);
        const char * ta_txt = sinxos_input_get_text(keyboard->ta);
        if(ta_txt[0] == '-') {
            sinxos_input_set_cursor_pos(keyboard->ta, 1);
            sinxos_input_delete_char(keyboard->ta);
            sinxos_input_add_char(keyboard->ta, '+');
            sinxos_input_set_cursor_pos(keyboard->ta, cur);
        }
        else if(ta_txt[0] == '+') {
            sinxos_input_set_cursor_pos(keyboard->ta, 1);
            sinxos_input_delete_char(keyboard->ta);
            sinxos_input_add_char(keyboard->ta, '-');
            sinxos_input_set_cursor_pos(keyboard->ta, cur);
        }
        else {
            sinxos_input_set_cursor_pos(keyboard->ta, 0);
            sinxos_input_add_char(keyboard->ta, '-');
            sinxos_input_set_cursor_pos(keyboard->ta, cur + 1);
        }
    }
    else {
        sinxos_input_add_text(keyboard->ta, txt);
    }
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_keyboard_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_CLICK_FOCUSABLE);

    sinxos_keyboard_t * keyboard = (sinxos_keyboard_t *)obj;
    keyboard->ta         = NULL;
    keyboard->mode       = SINXOS_KEYBOARD_MODE_TEXT_LOWER;
    keyboard->popovers   = 0;

    sinxos_obj_align(obj, SINXOS_ALIGN_BOTTOM_MID, 0, 0);
    sinxos_obj_add_event_cb(obj, sinxos_keyboard_def_event_cb, GUI_EVENT_VALUE_CHANGED, NULL);
    sinxos_obj_set_style_base_dir(obj, SINXOS_BASE_DIR_LTR, 0);

    sinxos_keyboard_update_map(obj);
}

/**
 * Update the key and control map for the current mode
 * @param obj pointer to a keyboard object
 */
static void sinxos_keyboard_update_map(sinxos_obj_t * obj)
{
    sinxos_keyboard_t * keyboard = (sinxos_keyboard_t *)obj;
    sinxos_buttonmatrix_set_map(obj, kb_map[keyboard->mode]);
    sinxos_keyboard_update_ctrl_map(obj);
}

/**
 * Update the control map for the current mode
 * @param obj pointer to a keyboard object
 */
static void sinxos_keyboard_update_ctrl_map(sinxos_obj_t * obj)
{
    sinxos_keyboard_t * keyboard = (sinxos_keyboard_t *)obj;

    if(keyboard->popovers) {
        /*Apply the current control map (already includes SINXOS_BUTTONMATRIX_CTRL_POPOVER flags)*/
        sinxos_buttonmatrix_set_ctrl_map(obj, kb_ctrl[keyboard->mode]);
    }
    else {
        /*Make a copy of the current control map*/
        sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;
        sinxos_buttonmatrix_ctrl_t * ctrl_map = malloc(btnm->btn_cnt * sizeof(sinxos_buttonmatrix_ctrl_t));
        memcpy(ctrl_map, kb_ctrl[keyboard->mode], sizeof(sinxos_buttonmatrix_ctrl_t) * btnm->btn_cnt);

        /*Remove all SINXOS_BUTTONMATRIX_CTRL_POPOVER flags*/
        uint32_t i;
        for(i = 0; i < btnm->btn_cnt; i++) {
            ctrl_map[i] &= (~SINXOS_BUTTONMATRIX_CTRL_POPOVER);
        }

        /*Apply new control map and clean up*/
        sinxos_buttonmatrix_set_ctrl_map(obj, ctrl_map);
        free(ctrl_map);
    }
}

#endif  /*CONFIG_USE_KEYBOARD*/
