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

#include "sinxos/gui/controls/ltd-keyboard.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/gui/controls/ltd-input.h"
#include "sinxos/assert.h"

#ifdef CONFIG_USE_KEYBOARD

#define MY_CLASS    &ltd_keyboard_class
#define LTD_KB_BTN(width) LTD_BUTTONMATRIX_CTRL_POPOVER | width


static void ltd_keyboard_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);

static void ltd_keyboard_update_map(ltd_obj_t * obj);

static void ltd_keyboard_update_ctrl_map(ltd_obj_t * obj);


const ltd_obj_class_t ltd_keyboard_class = {
    .constructor_cb = ltd_keyboard_constructor,
    .width_def = LTD_PCT(100),
    .height_def = LTD_PCT(50),
    .instance_size = sizeof(ltd_keyboard_t),
    .editable = 1,
    .base_class = &ltd_buttonmatrix_class,
    .name = "keyboard",
};

static const char * const default_kb_map_lc[] = {"1#", "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", LTD_SYMBOL_BACKSPACE, "\n",
                                                 "ABC", "a", "s", "d", "f", "g", "h", "j", "k", "l", LTD_SYMBOL_NEW_LINE, "\n",
                                                 "_", "-", "z", "x", "c", "v", "b", "n", "m", ".", ",", ":", "\n",
                                                 LTD_SYMBOL_KEYBOARD,
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
                                                 "أب",
#endif
                                                 LTD_SYMBOL_LEFT, " ", LTD_SYMBOL_RIGHT, LTD_SYMBOL_OK, ""
                                                };

static const ltd_buttonmatrix_ctrl_t default_kb_ctrl_lc_map[] = {
    LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 5, LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_BUTTONMATRIX_CTRL_CHECKED | 7,
    LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 6, LTD_KB_BTN(3), LTD_KB_BTN(3), LTD_KB_BTN(3), LTD_KB_BTN(3), LTD_KB_BTN(3), LTD_KB_BTN(3), LTD_KB_BTN(3), LTD_KB_BTN(3), LTD_KB_BTN(3), LTD_BUTTONMATRIX_CTRL_CHECKED | 7,
    LTD_BUTTONMATRIX_CTRL_CHECKED | LTD_KB_BTN(1), LTD_BUTTONMATRIX_CTRL_CHECKED | LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_BUTTONMATRIX_CTRL_CHECKED | LTD_KB_BTN(1), LTD_BUTTONMATRIX_CTRL_CHECKED | LTD_KB_BTN(1), LTD_BUTTONMATRIX_CTRL_CHECKED | LTD_KB_BTN(1),
    LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
#endif
    LTD_BUTTONMATRIX_CTRL_CHECKED | 2, 6, LTD_BUTTONMATRIX_CTRL_CHECKED | 2, LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 2
};

static const char * const default_kb_map_uc[] = {"1#", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", LTD_SYMBOL_BACKSPACE, "\n",
                                                 "abc", "A", "S", "D", "F", "G", "H", "J", "K", "L", LTD_SYMBOL_NEW_LINE, "\n",
                                                 "_", "-", "Z", "X", "C", "V", "B", "N", "M", ".", ",", ":", "\n",
                                                 LTD_SYMBOL_CLOSE,
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
                                                 "أب",
#endif
                                                 LTD_SYMBOL_LEFT, " ", LTD_SYMBOL_RIGHT, LTD_SYMBOL_OK, ""
                                                };

static const ltd_buttonmatrix_ctrl_t default_kb_ctrl_uc_map[] = {
    LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 5, LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_KB_BTN(4), LTD_BUTTONMATRIX_CTRL_CHECKED | 7,
    LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 6, LTD_KB_BTN(3), LTD_KB_BTN(3), LTD_KB_BTN(3), LTD_KB_BTN(3), LTD_KB_BTN(3), LTD_KB_BTN(3), LTD_KB_BTN(3), LTD_KB_BTN(3), LTD_KB_BTN(3), LTD_BUTTONMATRIX_CTRL_CHECKED | 7,
    LTD_BUTTONMATRIX_CTRL_CHECKED | LTD_KB_BTN(1), LTD_BUTTONMATRIX_CTRL_CHECKED | LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_BUTTONMATRIX_CTRL_CHECKED | LTD_KB_BTN(1), LTD_BUTTONMATRIX_CTRL_CHECKED | LTD_KB_BTN(1), LTD_BUTTONMATRIX_CTRL_CHECKED | LTD_KB_BTN(1),
    LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
#endif
    LTD_BUTTONMATRIX_CTRL_CHECKED | 2, 6, LTD_BUTTONMATRIX_CTRL_CHECKED | 2, LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 2
};
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
static const char * const default_kb_map_ar[] = {
    "1#", "ض", "ص", "ث", "ق", "ف", "غ", "ع", "ه", "خ", "ح", "ج", "\n",
    "ش", "س", "ي", "ب", "ل", "ا", "ت", "ن", "م", "ك", "ط", LTD_SYMBOL_BACKSPACE, "\n",
    "ذ", "ء", "ؤ", "ر", "ى", "ة", "و", "ز", "ظ", "د", "ز", "ظ", "د", "\n",
    LTD_SYMBOL_CLOSE, "abc", LTD_SYMBOL_LEFT, " ", LTD_SYMBOL_RIGHT, LTD_SYMBOL_NEW_LINE, LTD_SYMBOL_OK, ""
};

static const ltd_buttonmatrix_ctrl_t default_kb_ctrl_ar_map[] = {
    LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 5, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
    4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 7,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 2, LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 2, 2, 6, 2, 3, LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 2
};
#endif

static const char * const default_kb_map_spec[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", LTD_SYMBOL_BACKSPACE, "\n",
                                                   "abc", "+", "&", "/", "*", "=", "%", "!", "?", "#", "<", ">", "\n",
                                                   "\\",  "@", "$", "(", ")", "{", "}", "[", "]", ";", "\"", "'", "\n",
                                                   LTD_SYMBOL_KEYBOARD,
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
                                                   "أب",
#endif
                                                   LTD_SYMBOL_LEFT, " ", LTD_SYMBOL_RIGHT, LTD_SYMBOL_OK, ""
                                                  };

static const ltd_buttonmatrix_ctrl_t default_kb_ctrl_spec_map[] = {
    LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_BUTTONMATRIX_CTRL_CHECKED | 2,
    LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 2, LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1),
    LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1), LTD_KB_BTN(1),
    LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
#endif
    LTD_BUTTONMATRIX_CTRL_CHECKED | 2, 6, LTD_BUTTONMATRIX_CTRL_CHECKED | 2, LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 2
};

static const char * const default_kb_map_num[] = {"1", "2", "3", LTD_SYMBOL_KEYBOARD, "\n",
                                                  "4", "5", "6", LTD_SYMBOL_OK, "\n",
                                                  "7", "8", "9", LTD_SYMBOL_BACKSPACE, "\n",
                                                  "+/-", "0", ".", LTD_SYMBOL_LEFT, LTD_SYMBOL_RIGHT, ""
                                                 };

static const ltd_buttonmatrix_ctrl_t default_kb_ctrl_num_map[] = {
    1, 1, 1, LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
    1, 1, 1, LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 2,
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
static const ltd_buttonmatrix_ctrl_t * kb_ctrl[10] = {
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

ltd_obj_t * ltd_keyboard_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_keyboard_class, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void ltd_keyboard_set_textarea(ltd_obj_t * obj, ltd_obj_t * ta)
{
    if(ta) {
        LTD_ASSERT_OBJ(ta, &ltd_input_class);
    }

    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_keyboard_t * keyboard = (ltd_keyboard_t *)obj;

    /*Hide the cursor of the old Text area if cursor management is enabled*/
    if(keyboard->ta) {
        ltd_obj_remove_state(obj, LTD_STATE_FOCUSED);
    }

    keyboard->ta = ta;

    /*Show the cursor of the new Text area if cursor management is enabled*/
    if(keyboard->ta) {
        ltd_obj_add_flag(obj, LTD_STATE_FOCUSED);
    }
}

void ltd_keyboard_set_mode(ltd_obj_t * obj, ltd_keyboard_mode_t mode)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_keyboard_t * keyboard = (ltd_keyboard_t *)obj;
    if(keyboard->mode == mode) return;

    keyboard->mode = mode;
    ltd_keyboard_update_map(obj);
}

void ltd_keyboard_set_popovers(ltd_obj_t * obj, bool en)
{
    ltd_keyboard_t * keyboard = (ltd_keyboard_t *)obj;

    if(keyboard->popovers == en) {
        return;
    }

    keyboard->popovers = en;
    ltd_keyboard_update_ctrl_map(obj);
}

void ltd_keyboard_set_map(ltd_obj_t * obj, ltd_keyboard_mode_t mode, const char * map[],
                         const ltd_buttonmatrix_ctrl_t ctrl_map[])
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    kb_map[mode] = map;
    kb_ctrl[mode] = ctrl_map;
    ltd_keyboard_update_map(obj);
}

/*=====================
 * Getter functions
 *====================*/

ltd_obj_t * ltd_keyboard_get_textarea(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_keyboard_t * keyboard = (ltd_keyboard_t *)obj;
    return keyboard->ta;
}

ltd_keyboard_mode_t ltd_keyboard_get_mode(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_keyboard_t * keyboard = (ltd_keyboard_t *)obj;
    return keyboard->mode;
}

bool ltd_buttonmatrix_get_popovers(const ltd_obj_t * obj)
{
    ltd_keyboard_t * keyboard = (ltd_keyboard_t *)obj;
    return keyboard->popovers;
}

/*=====================
 * Other functions
 *====================*/

void ltd_keyboard_def_event_cb(ltd_event_t * e)
{
    ltd_obj_t * obj = ltd_event_get_current_target(e);

    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_keyboard_t * keyboard = (ltd_keyboard_t *)obj;
    uint32_t btn_id = ltd_buttonmatrix_get_selected_button(obj);
    if(btn_id == LTD_BUTTONMATRIX_BUTTON_NONE) return;

    const char * txt = ltd_buttonmatrix_get_button_text(obj, btn_id);
    if(txt == NULL) return;

    if(strcmp(txt, "abc") == 0) {
        keyboard->mode = LTD_KEYBOARD_MODE_TEXT_LOWER;
        ltd_buttonmatrix_set_map(obj, kb_map[LTD_KEYBOARD_MODE_TEXT_LOWER]);
        ltd_keyboard_update_ctrl_map(obj);
        return;
    }
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    else if(strcmp(txt, "أب") == 0) {
        keyboard->mode = LTD_KEYBOARD_MODE_TEXT_ARABIC;
        ltd_buttonmatrix_set_map(obj, kb_map[LTD_KEYBOARD_MODE_TEXT_ARABIC]);
        ltd_keyboard_update_ctrl_map(obj);
        return;
    }
#endif
    else if(strcmp(txt, "ABC") == 0) {
        keyboard->mode = LTD_KEYBOARD_MODE_TEXT_UPPER;
        ltd_buttonmatrix_set_map(obj, kb_map[LTD_KEYBOARD_MODE_TEXT_UPPER]);
        ltd_keyboard_update_ctrl_map(obj);
        return;
    }
    else if(strcmp(txt, "1#") == 0) {
        keyboard->mode = LTD_KEYBOARD_MODE_SPECIAL;
        ltd_buttonmatrix_set_map(obj, kb_map[LTD_KEYBOARD_MODE_SPECIAL]);
        ltd_keyboard_update_ctrl_map(obj);
        return;
    }
    else if(strcmp(txt, LTD_SYMBOL_CLOSE) == 0 || strcmp(txt, LTD_SYMBOL_KEYBOARD) == 0) {
        bool res = ltd_obj_send_event(obj, GUI_EVENT_CANCEL, NULL);
        if(res != true) return;

        if(keyboard->ta) {
            res = ltd_obj_send_event(keyboard->ta, GUI_EVENT_CANCEL, NULL);
            if(res != true) return;
        }
        return;
    }
    else if(strcmp(txt, LTD_SYMBOL_OK) == 0) {
        bool res = ltd_obj_send_event(obj, GUI_EVENT_READY, NULL);
        if(res != true) return;

        if(keyboard->ta) {
            res = ltd_obj_send_event(keyboard->ta, GUI_EVENT_READY, NULL);
            if(res != true) return;
        }
        return;
    }

    /*Add the characters to the text area if set*/
    if(keyboard->ta == NULL) return;

    if(strcmp(txt, "Enter") == 0 || strcmp(txt, LTD_SYMBOL_NEW_LINE) == 0) {
        ltd_input_add_char(keyboard->ta, '\n');
        if(ltd_input_get_one_line(keyboard->ta)) {
            bool res = ltd_obj_send_event(keyboard->ta, GUI_EVENT_READY, NULL);
            if(res != true) return;
        }
    }
    else if(strcmp(txt, LTD_SYMBOL_LEFT) == 0) {
        ltd_input_cursor_left(keyboard->ta);
    }
    else if(strcmp(txt, LTD_SYMBOL_RIGHT) == 0) {
        ltd_input_cursor_right(keyboard->ta);
    }
    else if(strcmp(txt, LTD_SYMBOL_BACKSPACE) == 0) {
        ltd_input_delete_char(keyboard->ta);
    }
    else if(strcmp(txt, "+/-") == 0) {
        uint32_t cur        = ltd_input_get_cursor_pos(keyboard->ta);
        const char * ta_txt = ltd_input_get_text(keyboard->ta);
        if(ta_txt[0] == '-') {
            ltd_input_set_cursor_pos(keyboard->ta, 1);
            ltd_input_delete_char(keyboard->ta);
            ltd_input_add_char(keyboard->ta, '+');
            ltd_input_set_cursor_pos(keyboard->ta, cur);
        }
        else if(ta_txt[0] == '+') {
            ltd_input_set_cursor_pos(keyboard->ta, 1);
            ltd_input_delete_char(keyboard->ta);
            ltd_input_add_char(keyboard->ta, '-');
            ltd_input_set_cursor_pos(keyboard->ta, cur);
        }
        else {
            ltd_input_set_cursor_pos(keyboard->ta, 0);
            ltd_input_add_char(keyboard->ta, '-');
            ltd_input_set_cursor_pos(keyboard->ta, cur + 1);
        }
    }
    else {
        ltd_input_add_text(keyboard->ta, txt);
    }
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_keyboard_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_CLICK_FOCUSABLE);

    ltd_keyboard_t * keyboard = (ltd_keyboard_t *)obj;
    keyboard->ta         = NULL;
    keyboard->mode       = LTD_KEYBOARD_MODE_TEXT_LOWER;
    keyboard->popovers   = 0;

    ltd_obj_align(obj, LTD_ALIGN_BOTTOM_MID, 0, 0);
    ltd_obj_add_event_cb(obj, ltd_keyboard_def_event_cb, GUI_EVENT_VALUE_CHANGED, NULL);
    ltd_obj_set_style_base_dir(obj, LTD_BASE_DIR_LTR, 0);

    ltd_keyboard_update_map(obj);
}

/**
 * Update the key and control map for the current mode
 * @param obj pointer to a keyboard object
 */
static void ltd_keyboard_update_map(ltd_obj_t * obj)
{
    ltd_keyboard_t * keyboard = (ltd_keyboard_t *)obj;
    ltd_buttonmatrix_set_map(obj, kb_map[keyboard->mode]);
    ltd_keyboard_update_ctrl_map(obj);
}

/**
 * Update the control map for the current mode
 * @param obj pointer to a keyboard object
 */
static void ltd_keyboard_update_ctrl_map(ltd_obj_t * obj)
{
    ltd_keyboard_t * keyboard = (ltd_keyboard_t *)obj;

    if(keyboard->popovers) {
        /*Apply the current control map (already includes LTD_BUTTONMATRIX_CTRL_POPOVER flags)*/
        ltd_buttonmatrix_set_ctrl_map(obj, kb_ctrl[keyboard->mode]);
    }
    else {
        /*Make a copy of the current control map*/
        ltd_buttonmatrix_t * btnm = (ltd_buttonmatrix_t *)obj;
        ltd_buttonmatrix_ctrl_t * ctrl_map = malloc(btnm->btn_cnt * sizeof(ltd_buttonmatrix_ctrl_t));
        memcpy(ctrl_map, kb_ctrl[keyboard->mode], sizeof(ltd_buttonmatrix_ctrl_t) * btnm->btn_cnt);

        /*Remove all LTD_BUTTONMATRIX_CTRL_POPOVER flags*/
        uint32_t i;
        for(i = 0; i < btnm->btn_cnt; i++) {
            ctrl_map[i] &= (~LTD_BUTTONMATRIX_CTRL_POPOVER);
        }

        /*Apply new control map and clean up*/
        ltd_buttonmatrix_set_ctrl_map(obj, ctrl_map);
        free(ctrl_map);
    }
}

#endif  /*CONFIG_USE_KEYBOARD*/
