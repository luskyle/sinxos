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

#include "sinxos/gui/controls/ltd-input.h"
#include "sinxos/string.h"
#include "sinxos/math/math.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/ltd-group.h"
#include "sinxos/gui/core/ltd-gui-refresh.h"
#include "sinxos/gui/core/draw/ltd-draw.h"
#include "sinxos/gui/core/misc/ltd-anim.h"
#include "sinxos/gui/core/misc/ltd-misc-text.h"
#include "sinxos/gui/controls/ltd-text-private.h"

#ifdef CONFIG_USE_INPUT

#define MY_CLASS &ltd_input_class

/*Test configuration*/
#ifndef LTD_INPUT_DEF_CURSOR_BLINK_TIME
    #define LTD_INPUT_DEF_CURSOR_BLINK_TIME 400 /*ms*/
#endif

#ifndef CONFIG_INPUT_DEF_PWD_SHOW_TIME
    #define CONFIG_INPUT_DEF_PWD_SHOW_TIME 1500 /*ms*/
#endif

#define LTD_INPUT_PWD_BULLET_UNICODE      0x2022
#define IGNORE_KERNING                      '\0'

static void ltd_input_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_input_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_input_event(const ltd_obj_class_t * class_p, ltd_event_t * e);
static void label_event_cb(ltd_event_t * e);
static void cursor_blink_anim_cb(void * obj, int32_t show);
static void pwd_char_hider_anim(void * obj, int32_t x);
static void pwd_char_hider_anim_completed(ltd_anim_t * a);
static void pwd_char_hider(ltd_obj_t * obj);
static bool char_is_accepted(ltd_obj_t * obj, uint32_t c);
static void start_cursor_blink(ltd_obj_t * obj);
static void refr_cursor_area(ltd_obj_t * obj);
static void update_cursor_position_on_click(ltd_event_t * e);
static bool insert_handler(ltd_obj_t * obj, const char * txt);
static void draw_placeholder(ltd_event_t * e);
static void draw_cursor(ltd_event_t * e);
static void auto_hide_characters(ltd_obj_t * obj);
static inline bool is_valid_but_non_printable_char(const uint32_t letter);

/**********************
 *  STATIC VARIABLES
 **********************/
const ltd_obj_class_t ltd_input_class = {
    .constructor_cb = ltd_input_constructor,
    .destructor_cb = ltd_input_destructor,
    .event_cb = ltd_input_event,
    .group_def = LTD_OBJ_CLASS_GROUP_DEF_TRUE,
    .width_def = CONFIG_DPI * 2,
    .height_def = CONFIG_DPI,
    .instance_size = sizeof(ltd_input_t),
    .base_class = &ltd_obj_class,
    .name = "textarea",
};

static const char * ta_insert_replace;

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

ltd_obj_t * ltd_input_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

/*======================
 * Add/remove functions
 *=====================*/

void ltd_input_add_char(ltd_obj_t * obj, uint32_t c)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;

    if(ta->one_line && (c == '\n' || c == '\r')) {
        LTD_LOG_INFO("Text area: line break ignored in one-line mode");
        return;
    }

    uint32_t u32_buf[2];
    u32_buf[0] = c;
    u32_buf[1] = 0;

    const char * letter_buf = (char *)&u32_buf;

#ifdef CONFIG_ENDIAN_BIG
    if(c != 0) while(*letter_buf == 0) ++letter_buf;
#endif

    bool res = insert_handler(obj, letter_buf);
    if(res != true) return;

    uint32_t c_uni = _ltd_text_encoded_next((const char *)&c, NULL);

    if(char_is_accepted(obj, c_uni) == false) {
        LTD_LOG_INFO("Character is not accepted by the text area (too long text or not in the accepted list)");
        return;
    }

    if(ta->pwd_mode) pwd_char_hider(obj); /*Make sure all the current text contains only '*'*/

    /*If the textarea is empty, invalidate it to hide the placeholder*/
    if(ta->placeholder_txt) {
        const char * txt = ltd_text_get_text(ta->label);
        if(txt[0] == '\0') ltd_obj_invalidate(obj);
    }

    ltd_text_ins_text(ta->label, ta->cursor.pos, letter_buf); /*Insert the character*/
    ltd_input_clear_selection(obj); /*Clear selection*/

    if(ta->pwd_mode) {
        /*+2: the new char + \0*/
        size_t realloc_size = strlen(ta->pwd_tmp) + strlen(letter_buf) + 1;
        ta->pwd_tmp = realloc(ta->pwd_tmp, realloc_size);
        assert(ta->pwd_tmp);
        if(ta->pwd_tmp == NULL) return;

        _ltd_text_ins(ta->pwd_tmp, ta->cursor.pos, (const char *)letter_buf);

        /*Auto hide characters*/
        auto_hide_characters(obj);
    }

    /*Move the cursor after the new character*/
    ltd_input_set_cursor_pos(obj, ltd_input_get_cursor_pos(obj) + 1);

    ltd_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
}

void ltd_input_add_text(ltd_obj_t * obj, const char * txt)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(txt);

    ltd_input_t * ta = (ltd_input_t *)obj;

    if(ta->pwd_mode) pwd_char_hider(obj); /*Make sure all the current text contains only '*'*/

    /*Add the character one-by-one if not all characters are accepted or there is character limit.*/
    if(ltd_input_get_accepted_chars(obj) || ltd_input_get_max_length(obj)) {
        uint32_t i = 0;
        while(txt[i] != '\0') {
            uint32_t c = _ltd_text_encoded_next(txt, &i);
            ltd_input_add_char(obj, _ltd_text_unicode_to_encoded(c));
        }
        return;
    }

    bool res = insert_handler(obj, txt);
    if(res != true) return;

    /*If the textarea is empty, invalidate it to hide the placeholder*/
    if(ta->placeholder_txt) {
        const char * txt_act = ltd_text_get_text(ta->label);
        if(txt_act[0] == '\0') ltd_obj_invalidate(obj);
    }

    /*Insert the text*/
    ltd_text_ins_text(ta->label, ta->cursor.pos, txt);
    ltd_input_clear_selection(obj);

    if(ta->pwd_mode) {
        size_t realloc_size = strlen(ta->pwd_tmp) + strlen(txt) + 1;
        ta->pwd_tmp = realloc(ta->pwd_tmp, realloc_size);
        assert(ta->pwd_tmp);
        if(ta->pwd_tmp == NULL) return;

        _ltd_text_ins(ta->pwd_tmp, ta->cursor.pos, txt);

        /*Auto hide characters*/
        auto_hide_characters(obj);
    }

    /*Move the cursor after the new text*/
    ltd_input_set_cursor_pos(obj, ltd_input_get_cursor_pos(obj) + _ltd_text_get_encoded_length(txt));

    ltd_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
}

void ltd_input_delete_char(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;
    uint32_t cur_pos  = ta->cursor.pos;

    if(cur_pos == 0) return;

    char del_buf[2]   = {LTD_KEY_DEL, '\0'};

    bool res = insert_handler(obj, del_buf);
    if(res != true) return;

    char * label_txt = ltd_text_get_text(ta->label);

    /*Delete a character*/
    _ltd_text_cut(label_txt, ta->cursor.pos - 1, 1);

    /*Refresh the label*/
    ltd_text_set_text(ta->label, label_txt);
    ltd_input_clear_selection(obj);

    /*If the textarea became empty, invalidate it to hide the placeholder*/
    if(ta->placeholder_txt) {
        const char * txt = ltd_text_get_text(ta->label);
        if(txt[0] == '\0') ltd_obj_invalidate(obj);
    }

    if(ta->pwd_mode) {
        _ltd_text_cut(ta->pwd_tmp, ta->cursor.pos - 1, 1);

        ta->pwd_tmp = realloc(ta->pwd_tmp, strlen(ta->pwd_tmp) + 1);
        assert(ta->pwd_tmp);
        if(ta->pwd_tmp == NULL) return;
    }

    /*Move the cursor to the place of the deleted character*/
    ltd_input_set_cursor_pos(obj, ta->cursor.pos - 1);

    ltd_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);

}

void ltd_input_delete_char_forward(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    uint32_t cp = ltd_input_get_cursor_pos(obj);
    ltd_input_set_cursor_pos(obj, cp + 1);
    if(cp != ltd_input_get_cursor_pos(obj)) ltd_input_delete_char(obj);
}

/*=====================
 * Setter functions
 *====================*/

void ltd_input_set_text(ltd_obj_t * obj, const char * txt)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(txt);

    ltd_input_t * ta = (ltd_input_t *)obj;

    /*Clear the existing selection*/
    ltd_input_clear_selection(obj);

    /*Add the character one-by-one if not all characters are accepted or there is character limit.*/
    if(ltd_input_get_accepted_chars(obj) || ltd_input_get_max_length(obj)) {
        ltd_text_set_text(ta->label, "");
        ltd_input_set_cursor_pos(obj, LTD_INPUT_CURSOR_LAST);
        if(ta->pwd_mode) {
            ta->pwd_tmp[0] = '\0'; /*Clear the password too*/
        }
        uint32_t i = 0;
        while(txt[i] != '\0') {
            uint32_t c = _ltd_text_encoded_next(txt, &i);
            ltd_input_add_char(obj, _ltd_text_unicode_to_encoded(c));
        }
    }
    else {
        ltd_text_set_text(ta->label, txt);
        ltd_input_set_cursor_pos(obj, LTD_INPUT_CURSOR_LAST);
    }

    /*If the textarea is empty, invalidate it to hide the placeholder*/
    if(ta->placeholder_txt) {
        const char * txt_act = ltd_text_get_text(ta->label);
        if(txt_act[0] == '\0') ltd_obj_invalidate(obj);
    }

    if(ta->pwd_mode) {
        ta->pwd_tmp = strdup(txt);
        assert(ta->pwd_tmp);
        if(ta->pwd_tmp == NULL) return;

        /*Auto hide characters*/
        auto_hide_characters(obj);
    }

    ltd_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
}

void ltd_input_set_placeholder_text(ltd_obj_t * obj, const char * txt)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(txt);

    ltd_input_t * ta = (ltd_input_t *)obj;

    size_t txt_len = strlen(txt);
    if((txt_len == 0) && (ta->placeholder_txt)) {
        free(ta->placeholder_txt);
        ta->placeholder_txt = NULL;
    }
    else {
        /*Allocate memory for the placeholder_txt text*/
        /*NOTE: Using special realloc behavior, malloc-like when data_p is NULL*/
        ta->placeholder_txt = realloc(ta->placeholder_txt, txt_len + 1);
        assert(ta->placeholder_txt);
        if(ta->placeholder_txt == NULL) {
            LTD_LOG_ERROR("couldn't allocate memory for placeholder");
            return;
        }

        strcpy(ta->placeholder_txt, txt);
        ta->placeholder_txt[txt_len] = '\0';
    }

    ltd_obj_invalidate(obj);
}

void ltd_input_set_cursor_pos(ltd_obj_t * obj, int32_t pos)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;
    if((uint32_t)ta->cursor.pos == (uint32_t)pos) return;

    uint32_t len = _ltd_text_get_encoded_length(ltd_text_get_text(ta->label));

    if(pos < 0) pos = len + pos;

    if(pos > (int32_t)len || pos == LTD_INPUT_CURSOR_LAST) pos = len;

    ta->cursor.pos = pos;

    /*Position the label to make the cursor visible*/
    ltd_obj_update_layout(obj);

    ltd_point_t cur_pos;
    const ltd_font_t * font = ltd_obj_get_style_text_font(obj, LTD_PART_MAIN);
    ltd_text_get_letter_pos(ta->label, pos, &cur_pos);

    /*The text area needs to have it's final size to see if the cursor is out of the area or not*/

    /*Check the top*/
    int32_t font_h = ltd_font_get_line_height(font);
    if(cur_pos.y < ltd_obj_get_scroll_top(obj)) {
        ltd_obj_scroll_to_y(obj, cur_pos.y, LTD_ANIM_ON);
    }
    /*Check the bottom*/
    int32_t h = ltd_obj_get_content_height(obj);
    if(cur_pos.y + font_h - ltd_obj_get_scroll_top(obj) > h) {
        ltd_obj_scroll_to_y(obj, cur_pos.y - h + font_h, LTD_ANIM_ON);
    }

    /*Check the left*/
    if(cur_pos.x < ltd_obj_get_scroll_left(obj)) {
        ltd_obj_scroll_to_x(obj, cur_pos.x, LTD_ANIM_ON);
    }
    /*Check the right*/
    int32_t w = ltd_obj_get_content_width(obj);
    if(cur_pos.x + font_h - ltd_obj_get_scroll_left(obj) > w) {
        ltd_obj_scroll_to_x(obj, cur_pos.x - w + font_h, LTD_ANIM_ON);
    }

    ta->cursor.valid_x = cur_pos.x;

    start_cursor_blink(obj);

    refr_cursor_area(obj);
}

void ltd_input_set_cursor_click_pos(ltd_obj_t * obj, bool en)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;
    ta->cursor.click_pos = en ? 1U : 0U;
}

void ltd_input_set_password_mode(ltd_obj_t * obj, bool en)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;
    if(ta->pwd_mode == en) return;

    ta->pwd_mode = en ? 1U : 0U;
    /*Pwd mode is now enabled*/
    if(en) {
        char * txt = ltd_text_get_text(ta->label);
        ta->pwd_tmp = strdup(txt);
        assert(ta->pwd_tmp);
        if(ta->pwd_tmp == NULL) return;

        pwd_char_hider(obj);

        ltd_input_clear_selection(obj);
    }
    /*Pwd mode is now disabled*/
    else {
        ltd_input_clear_selection(obj);
        ltd_text_set_text(ta->label, ta->pwd_tmp);
        free(ta->pwd_tmp);
        ta->pwd_tmp = NULL;
    }

    refr_cursor_area(obj);
}

void ltd_input_set_password_bullet(ltd_obj_t * obj, const char * bullet)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(bullet);

    ltd_input_t * ta = (ltd_input_t *)obj;

    if(!bullet && (ta->pwd_bullet)) {
        free(ta->pwd_bullet);
        ta->pwd_bullet = NULL;
    }
    else {
        size_t txt_len = strlen(bullet);

        /*Allocate memory for the pwd_bullet text*/
        /*NOTE: Using special realloc behavior, malloc-like when data_p is NULL*/
        ta->pwd_bullet = realloc(ta->pwd_bullet, txt_len + 1);
        assert(ta->pwd_bullet);
        if(ta->pwd_bullet == NULL) {
            LTD_LOG_ERROR("couldn't allocate memory for bullet");
            return;
        }

        memcpy(ta->pwd_bullet, bullet, txt_len);
        ta->pwd_bullet[txt_len] = '\0';
    }

    ltd_obj_invalidate(obj);
}

void ltd_input_set_one_line(ltd_obj_t * obj, bool en)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;
    if(ta->one_line == en) return;

    ta->one_line = en ? 1U : 0U;
    int32_t width = en ? LTD_SIZE_CONTENT : ltd_pct(100);
    int32_t min_width_value = en ? ltd_pct(100) : 0;

    ltd_obj_set_width(ta->label, width);
    ltd_obj_set_style_min_width(ta->label, min_width_value, 0);

    if(en) {
        ltd_obj_set_height(obj, LTD_SIZE_CONTENT);
    }
    else {
        ltd_obj_remove_local_style_prop(obj, LTD_STYLE_HEIGHT, LTD_PART_MAIN);
    }

    ltd_obj_scroll_to(obj, 0, 0, LTD_ANIM_OFF);
}

void ltd_input_set_accepted_chars(ltd_obj_t * obj, const char * list)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;

    ta->accepted_chars = list;
}

void ltd_input_set_max_length(ltd_obj_t * obj, uint32_t num)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;

    ta->max_length = num;
}

void ltd_input_set_insert_replace(ltd_obj_t * obj, const char * txt)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ta_insert_replace = txt;
}

void ltd_input_set_text_selection(ltd_obj_t * obj, bool en)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

#if CONFIG_LABEL_TEXT_SELECTION
    ltd_input_t * ta = (ltd_input_t *)obj;

    ta->text_sel_en = en;

    if(!en) ltd_input_clear_selection(obj);

#endif
}

void ltd_input_set_password_show_time(ltd_obj_t * obj, uint32_t time)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;
    ta->pwd_show_time = time;
}

void ltd_input_set_align(ltd_obj_t * obj, ltd_text_align_t align)
{
    LTD_LOG_WARN("Deprecated: use the normal text_align style property instead");
    ltd_obj_set_style_text_align(obj, align, 0);

    switch(align) {
        default:
        case LTD_TEXT_ALIGN_LEFT:
            ltd_obj_align(ltd_input_get_label(obj), LTD_ALIGN_TOP_LEFT, 0, 0);
            break;
        case LTD_TEXT_ALIGN_RIGHT:
            ltd_obj_align(ltd_input_get_label(obj), LTD_ALIGN_TOP_RIGHT, 0, 0);
            break;
        case LTD_TEXT_ALIGN_CENTER:
            ltd_obj_align(ltd_input_get_label(obj), LTD_ALIGN_TOP_MID, 0, 0);
            break;
    }
}

/*=====================
 * Getter functions
 *====================*/

const char * ltd_input_get_text(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;

    const char * txt;
    if(ta->pwd_mode == 0) {
        txt = ltd_text_get_text(ta->label);
    }
    else {
        txt = ta->pwd_tmp;
    }

    return txt;
}

const char * ltd_input_get_placeholder_text(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;
    if(ta->placeholder_txt) return ta->placeholder_txt;
    else return "";
}

ltd_obj_t * ltd_input_get_label(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;
    return ta->label;
}

uint32_t ltd_input_get_cursor_pos(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;
    return ta->cursor.pos;
}

bool ltd_input_get_cursor_click_pos(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;
    return ta->cursor.click_pos;
}

bool ltd_input_get_password_mode(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;
    return ta->pwd_mode == 1U;
}

const char * ltd_input_get_password_bullet(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;

    if(ta->pwd_bullet) return ta->pwd_bullet;

    ltd_font_glyph_dsc_t g;
    const ltd_font_t * font = ltd_obj_get_style_text_font(obj, LTD_PART_MAIN);

    /*If the textarea's font has the bullet character use it else fallback to "*"*/
    if(ltd_font_get_glyph_dsc(font, &g, LTD_INPUT_PWD_BULLET_UNICODE, 0))
        return LTD_SYMBOL_BULLET;
    return "*";
}

bool ltd_input_get_one_line(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;
    return ta->one_line == 1U;
}

const char * ltd_input_get_accepted_chars(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;

    return ta->accepted_chars;
}

uint32_t ltd_input_get_max_length(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;
    return ta->max_length;
}

bool ltd_input_text_is_selected(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

#if CONFIG_LABEL_TEXT_SELECTION
    ltd_input_t * ta = (ltd_input_t *)obj;

    if((ltd_text_get_text_selection_start(ta->label) != LTD_DRAW_LABEL_NO_TXT_SEL ||
        ltd_text_get_text_selection_end(ta->label) != LTD_DRAW_LABEL_NO_TXT_SEL)) {
        return true;
    }
    else {
        return false;
    }
#else
    return false;
#endif
}

bool ltd_input_get_text_selection(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

#if CONFIG_LABEL_TEXT_SELECTION
    ltd_input_t * ta = (ltd_input_t *)obj;
    return ta->text_sel_en;
#else
    return false;
#endif
}

uint32_t ltd_input_get_password_show_time(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;

    return ta->pwd_show_time;
}

uint32_t ltd_input_get_current_char(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    const char * txt = ltd_input_get_text(obj);
    ltd_input_t * ta = (ltd_input_t *)obj;
    uint32_t pos = ta->cursor.pos;
    if(_ltd_text_get_encoded_length(txt) >= pos && pos > 0)
        return _ltd_text_encoded_prev(txt, &pos);
    else
        return 0;
}

/*=====================
 * Other functions
 *====================*/

void ltd_input_clear_selection(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

#if CONFIG_LABEL_TEXT_SELECTION
    ltd_input_t * ta = (ltd_input_t *)obj;

    if(ltd_text_get_text_selection_start(ta->label) != LTD_DRAW_LABEL_NO_TXT_SEL ||
       ltd_text_get_text_selection_end(ta->label) != LTD_DRAW_LABEL_NO_TXT_SEL) {
        ltd_text_set_text_selection_start(ta->label, LTD_DRAW_LABEL_NO_TXT_SEL);
        ltd_text_set_text_selection_end(ta->label, LTD_DRAW_LABEL_NO_TXT_SEL);
    }
#endif
}

void ltd_input_cursor_right(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    uint32_t cp = ltd_input_get_cursor_pos(obj);
    cp++;
    ltd_input_set_cursor_pos(obj, cp);
}

void ltd_input_cursor_left(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    uint32_t cp = ltd_input_get_cursor_pos(obj);
    if(cp > 0) {
        cp--;
        ltd_input_set_cursor_pos(obj, cp);
    }
}

void ltd_input_cursor_down(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;
    ltd_point_t pos;

    /*Get the position of the current letter*/
    ltd_text_get_letter_pos(ta->label, ltd_input_get_cursor_pos(obj), &pos);

    /*Increment the y with one line and keep the valid x*/

    int32_t line_space = ltd_obj_get_style_text_line_space(obj, LTD_PART_MAIN);
    const ltd_font_t * font = ltd_obj_get_style_text_font(obj, LTD_PART_MAIN);
    int32_t font_h              = ltd_font_get_line_height(font);
    pos.y += font_h + line_space + 1;
    pos.x = ta->cursor.valid_x;

    /*Do not go below the last line*/
    if(pos.y < ltd_obj_get_height(ta->label)) {
        /*Get the letter index on the new cursor position and set it*/
        uint32_t new_cur_pos = ltd_text_get_letter_on(ta->label, &pos, true);

        int32_t cur_valid_x_tmp = ta->cursor.valid_x; /*Cursor position set overwrites the valid position*/
        ltd_input_set_cursor_pos(obj, new_cur_pos);
        ta->cursor.valid_x = cur_valid_x_tmp;
    }
}

void ltd_input_cursor_up(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_input_t * ta = (ltd_input_t *)obj;
    ltd_point_t pos;

    /*Get the position of the current letter*/
    ltd_text_get_letter_pos(ta->label, ltd_input_get_cursor_pos(obj), &pos);

    /*Decrement the y with one line and keep the valid x*/
    int32_t line_space = ltd_obj_get_style_text_line_space(obj, LTD_PART_MAIN);
    const ltd_font_t * font = ltd_obj_get_style_text_font(obj, LTD_PART_MAIN);
    int32_t font_h              = ltd_font_get_line_height(font);
    pos.y -= font_h + line_space - 1;
    pos.x = ta->cursor.valid_x;

    /*Get the letter index on the new cursor position and set it*/
    uint32_t new_cur_pos       = ltd_text_get_letter_on(ta->label, &pos, true);
    int32_t cur_valid_x_tmp = ta->cursor.valid_x; /*Cursor position set overwrites the valid position*/
    ltd_input_set_cursor_pos(obj, new_cur_pos);
    ta->cursor.valid_x = cur_valid_x_tmp;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_input_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_input_t * ta = (ltd_input_t *)obj;

    ta->pwd_mode          = 0;
    ta->pwd_tmp           = NULL;
    ta->pwd_bullet        = NULL;
    ta->pwd_show_time     = CONFIG_INPUT_DEF_PWD_SHOW_TIME;
    ta->accepted_chars    = NULL;
    ta->max_length        = 0;
    ta->cursor.show      = 1;
    /*It will be set to zero later (with zero value ltd_input_set_cursor_pos(obj, 0); wouldn't do anything as there is no difference)*/
    ta->cursor.pos        = 1;
    ta->cursor.click_pos  = 1;
    ta->cursor.valid_x    = 0;
    ta->one_line          = 0;
#if CONFIG_LABEL_TEXT_SELECTION
    ta->text_sel_en = 0;
#endif
    ta->label       = NULL;
    ta->placeholder_txt = NULL;

    ta->label = ltd_text_create(obj, NULL);
    ltd_obj_set_width(ta->label, ltd_pct(100));
    ltd_obj_add_event_cb(ta->label, label_event_cb, GUI_EVENT_ALL, NULL);
    ltd_obj_add_flag(obj, LTD_OBJ_FLAG_SCROLL_ON_FOCUS);
    ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_SCROLL_WITH_ARROW);

    ltd_input_set_cursor_pos(obj, 0);

    start_cursor_blink(obj);

    LTD_TRACE_OBJ_CREATE("finished");
}

static void ltd_input_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_input_t * ta = (ltd_input_t *)obj;
    if(ta->pwd_tmp != NULL) {
        free(ta->pwd_tmp);
        ta->pwd_tmp = NULL;
    }
    if(ta->pwd_bullet != NULL) {
        free(ta->pwd_bullet);
        ta->pwd_bullet = NULL;
    }
    if(ta->placeholder_txt != NULL) {
        free(ta->placeholder_txt);
        ta->placeholder_txt = NULL;
    }
}

static void ltd_input_event(const ltd_obj_class_t * class_p, ltd_event_t * e)
{
    bool res;
    /*Call the ancestor's event handler*/
    res = ltd_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * obj = ltd_event_get_current_target(e);

    if(code == GUI_EVENT_FOCUSED) {
        start_cursor_blink(obj);
    }
    else if(code == GUI_EVENT_KEY) {
        uint32_t c = *((uint32_t *)ltd_event_get_param(e)); /*uint32_t because can be UTF-8*/
        if(c == LTD_KEY_RIGHT)
            ltd_input_cursor_right(obj);
        else if(c == LTD_KEY_LEFT)
            ltd_input_cursor_left(obj);
        else if(c == LTD_KEY_UP)
            ltd_input_cursor_up(obj);
        else if(c == LTD_KEY_DOWN)
            ltd_input_cursor_down(obj);
        else if(c == LTD_KEY_BACKSPACE)
            ltd_input_delete_char(obj);
        else if(c == LTD_KEY_DEL)
            ltd_input_delete_char_forward(obj);
        else if(c == LTD_KEY_HOME)
            ltd_input_set_cursor_pos(obj, 0);
        else if(c == LTD_KEY_END)
            ltd_input_set_cursor_pos(obj, LTD_INPUT_CURSOR_LAST);
        else if(c == LTD_KEY_ENTER && ltd_input_get_one_line(obj))
            ltd_obj_send_event(obj, GUI_EVENT_READY, NULL);
        else {
            ltd_input_add_char(obj, c);
        }
    }
    else if(code == GUI_EVENT_PRESSED || code == GUI_EVENT_PRESSING || code == GUI_EVENT_PRESS_LOST ||
            code == GUI_EVENT_RELEASED) {
        update_cursor_position_on_click(e);
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        draw_placeholder(e);
    }
    else if(code == GUI_EVENT_DRAW_POST) {
        draw_cursor(e);
    }
}

static void label_event_cb(ltd_event_t * e)
{
    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * label = ltd_event_get_current_target(e);
    ltd_obj_t * ta = ltd_obj_get_parent(label);

    if(code == GUI_EVENT_STYLE_CHANGED || code == GUI_EVENT_SIZE_CHANGED) {
        ltd_text_set_text(label, NULL);
        refr_cursor_area(ta);
        start_cursor_blink(ta);
    }
}

/**
 * Called to blink the cursor
 * @param ta pointer to a text area
 * @param hide 1: hide the cursor, 0: show it
 */
static void cursor_blink_anim_cb(void * obj, int32_t show)
{
    ltd_input_t * ta = (ltd_input_t *)obj;
    if(show != ta->cursor.show) {
        ta->cursor.show = show ? 1U : 0U;
        ltd_area_t area_tmp;
        ltd_area_copy(&area_tmp, &ta->cursor.area);
        area_tmp.x1 += ta->label->coords.x1;
        area_tmp.y1 += ta->label->coords.y1;
        area_tmp.x2 += ta->label->coords.x1;
        area_tmp.y2 += ta->label->coords.y1;
        ltd_obj_invalidate_area(obj, &area_tmp);
    }
}

/**
 * Dummy function to animate char hiding in pwd mode.
 * Does nothing, but a function is required in car hiding anim.
 * (pwd_char_hider callback do the real job)
 * @param ta unused
 * @param x unused
 */
static void pwd_char_hider_anim(void * obj, int32_t x)
{
}

/**
 * Call when an animation is ready to convert all characters to '*'
 * @param a pointer to the animation
 */
static void pwd_char_hider_anim_completed(ltd_anim_t * a)
{
    ltd_obj_t * obj = a->var;
    pwd_char_hider(obj);
}

/**
 * Hide all characters (convert them to '*')
 * @param ta pointer to text area object
 */
static void pwd_char_hider(ltd_obj_t * obj)
{
    ltd_input_t * ta = (ltd_input_t *)obj;
    if(ta->pwd_mode == 0) {
        return;
    }

    /* When ta->label is empty we get 0 back */
    char * txt = ltd_text_get_text(ta->label);
    uint32_t enc_len = _ltd_text_get_encoded_length(txt);
    if(enc_len == 0) return;

    const char * bullet = ltd_input_get_password_bullet(obj);
    const size_t bullet_len = strlen(bullet);
    char * txt_tmp = malloc(enc_len * bullet_len + 1);

    uint32_t i;
    for(i = 0; i < enc_len; i++) {
        memcpy(&txt_tmp[i * bullet_len], bullet, bullet_len);
    }
    txt_tmp[i * bullet_len] = '\0';

    ltd_text_set_text(ta->label, txt_tmp);
    free(txt_tmp);

    refr_cursor_area(obj);
}

/**
 * Test a unicode character if it is accepted or not. Checks max length and accepted char list.
 * @param ta pointer to a test area object
 * @param c a unicode character
 * @return true: accepted; false: rejected
 */
static bool char_is_accepted(ltd_obj_t * obj, uint32_t c)
{
    ltd_input_t * ta = (ltd_input_t *)obj;

    /*Too many characters?*/
    if(ta->max_length > 0 && _ltd_text_get_encoded_length(ltd_input_get_text(obj)) >= ta->max_length) {
        return false;
    }

    if(ta->accepted_chars == NULL || ta->accepted_chars[0] == '\0') return true;
    /*Accepted character?*/
    uint32_t i = 0;

    while(ta->accepted_chars[i] != '\0') {
        uint32_t a = _ltd_text_encoded_next(ta->accepted_chars, &i);
        if(a == c) return true; /*Accepted*/
    }

    return false; /*The character wasn't in the list*/
}

static void start_cursor_blink(ltd_obj_t * obj)
{
    ltd_input_t * ta = (ltd_input_t *)obj;
    uint32_t blink_time = ltd_obj_get_style_anim_duration(obj, LTD_PART_CURSOR);
    if(blink_time == 0) {
        ltd_anim_delete(obj, cursor_blink_anim_cb);
        ta->cursor.show = 1;
    }
    else {
        ltd_anim_t a;
        ltd_anim_init(&a);
        ltd_anim_set_var(&a, ta);
        ltd_anim_set_exec_cb(&a, cursor_blink_anim_cb);
        ltd_anim_set_duration(&a, blink_time);
        ltd_anim_set_playback_duration(&a, blink_time);
        ltd_anim_set_values(&a, 1, 0);
        ltd_anim_set_path_cb(&a, ltd_anim_path_step);
        ltd_anim_set_repeat_count(&a, CONFIG_ANIM_REPEAT_INFINITE);
        ltd_anim_start(&a);
    }
}

static void refr_cursor_area(ltd_obj_t * obj)
{
    ltd_input_t * ta = (ltd_input_t *)obj;

    const ltd_font_t * font = ltd_obj_get_style_text_font(obj, LTD_PART_MAIN);
    int32_t line_space = ltd_obj_get_style_text_line_space(obj, LTD_PART_MAIN);

    uint32_t cur_pos = ltd_input_get_cursor_pos(obj);
    const char * txt = ltd_text_get_text(ta->label);

    uint32_t byte_pos = _ltd_text_encoded_get_byte_id(txt, cur_pos);
    uint32_t letter = _ltd_text_encoded_next(&txt[byte_pos], NULL);

    /* Letter height and width */
    const int32_t letter_h = ltd_font_get_line_height(font);
    /*Set letter_w (set not 0 on non printable but valid chars)*/
    uint32_t letter_space = letter;
    if(is_valid_but_non_printable_char(letter)) {
        letter_space = ' ';
    }
    int32_t letter_w = ltd_font_get_glyph_width(font, letter_space, IGNORE_KERNING);

    ltd_point_t letter_pos;
    ltd_text_get_letter_pos(ta->label, cur_pos, &letter_pos);

    ltd_text_align_t align = ltd_obj_calculate_style_text_align(ta->label, LTD_PART_MAIN, ltd_text_get_text(ta->label));

    /*If the cursor is out of the text (most right) draw it to the next line*/
    if(((letter_pos.x + ta->label->coords.x1) + letter_w > ta->label->coords.x2) &&
       (ta->one_line == 0 && align != LTD_TEXT_ALIGN_RIGHT)) {

        letter_pos.x = 0;
        letter_pos.y += letter_h + line_space;

        if(letter != '\0') {
            byte_pos += _ltd_text_encoded_size(&txt[byte_pos]);
            letter = _ltd_text_encoded_next(&txt[byte_pos], NULL);
        }

        uint32_t tmp = letter;
        if(is_valid_but_non_printable_char(letter)) {
            tmp = ' ';
        }
        letter_w = ltd_font_get_glyph_width(font, tmp, IGNORE_KERNING);
    }

    /*Save the byte position. It is required to draw `LTD_CURSOR_BLOCK`*/
    ta->cursor.txt_byte_pos = byte_pos;

    /*Calculate the cursor according to its type*/
    int32_t border_width = ltd_obj_get_style_border_width(obj, LTD_PART_CURSOR);
    int32_t top = ltd_obj_get_style_pad_top(obj, LTD_PART_CURSOR) + border_width;
    int32_t bottom = ltd_obj_get_style_pad_bottom(obj, LTD_PART_CURSOR) + border_width;
    int32_t left = ltd_obj_get_style_pad_left(obj, LTD_PART_CURSOR) + border_width;
    int32_t right = ltd_obj_get_style_pad_right(obj, LTD_PART_CURSOR) + border_width;

    ltd_area_t cur_area;
    cur_area.x1 = letter_pos.x - left;
    cur_area.y1 = letter_pos.y - top;
    cur_area.x2 = letter_pos.x + right + letter_w - 1;
    cur_area.y2 = letter_pos.y + bottom + letter_h - 1;

    /*Save the new area*/
    ltd_area_t area_tmp;
    ltd_area_copy(&area_tmp, &ta->cursor.area);
    area_tmp.x1 += ta->label->coords.x1;
    area_tmp.y1 += ta->label->coords.y1;
    area_tmp.x2 += ta->label->coords.x1;
    area_tmp.y2 += ta->label->coords.y1;
    ltd_obj_invalidate_area(obj, &area_tmp);

    ltd_area_copy(&ta->cursor.area, &cur_area);

    ltd_area_copy(&area_tmp, &ta->cursor.area);
    area_tmp.x1 += ta->label->coords.x1;
    area_tmp.y1 += ta->label->coords.y1;
    area_tmp.x2 += ta->label->coords.x1;
    area_tmp.y2 += ta->label->coords.y1;
    ltd_obj_invalidate_area(obj, &area_tmp);
}

static void update_cursor_position_on_click(ltd_event_t * e)
{
    ltd_indev_t * click_source = ltd_indev_active();
    if(click_source == NULL) return;

    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_input_t * ta = (ltd_input_t *)obj;
    if(ta->cursor.click_pos == 0) return;

    if(ltd_indev_get_type(click_source) == LTD_INDEV_TYPE_KEYPAD ||
       ltd_indev_get_type(click_source) == LTD_INDEV_TYPE_ENCODER) {
        return;
    }

    ltd_area_t label_coords;
    ltd_obj_get_coords(ta->label, &label_coords);

    ltd_point_t point_act, vect_act;
    ltd_indev_get_point(click_source, &point_act);
    ltd_indev_get_vect(click_source, &vect_act);

    if(point_act.x < 0 || point_act.y < 0) return; /*Ignore event from keypad*/
    ltd_point_t rel_pos;
    rel_pos.x = point_act.x - label_coords.x1;
    rel_pos.y = point_act.y - label_coords.y1;

    const ltd_gui_event_code_t code = ltd_event_get_code(e);

    int32_t label_width = ltd_obj_get_width(ta->label);
    uint32_t char_id_at_click = 0;

#if CONFIG_LABEL_TEXT_SELECTION
    ltd_text_t * label_data = (ltd_text_t *)ta->label;
    bool click_outside_label = false;
    /*Check if the click happened on the left side of the area outside the label*/
    if(rel_pos.x < 0) {
        char_id_at_click = 0;
        click_outside_label = true;
    }
    /*Check if the click happened on the right side of the area outside the label*/
    else if(rel_pos.x >= label_width) {
        char_id_at_click = LTD_INPUT_CURSOR_LAST;
        click_outside_label = true;
    }
    else {
        char_id_at_click = ltd_text_get_letter_on(ta->label, &rel_pos, true);
        click_outside_label = !ltd_text_is_char_under_pos(ta->label, &rel_pos);
    }

    if(ta->text_sel_en) {
        if(!ta->text_sel_in_prog && !click_outside_label && code == GUI_EVENT_PRESSED) {
            /*Input device just went down. Store the selection start position*/
            ta->sel_start    = char_id_at_click;
            ta->sel_end      = CONFIG_LABEL_TEXT_SELECTION_OFF;
            ta->text_sel_in_prog = 1;
            ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_SCROLL_CHAIN);
        }
        else if(ta->text_sel_in_prog && code == GUI_EVENT_PRESSING) {
            /*Input device may be moving. Store the end position*/
            ta->sel_end = char_id_at_click;
        }
        else if(ta->text_sel_in_prog && (code == GUI_EVENT_PRESS_LOST || code == GUI_EVENT_RELEASED)) {
            /*Input device is released. Check if anything was selected.*/
            ltd_obj_add_flag(obj, LTD_OBJ_FLAG_SCROLL_CHAIN);
        }
    }

    if(ta->text_sel_in_prog || code == GUI_EVENT_PRESSED) ltd_input_set_cursor_pos(obj, char_id_at_click);

    if(ta->text_sel_in_prog) {
        /*If the selected area has changed then update the real values and*/

        /*Invalidate the text area.*/
        if(ta->sel_start > ta->sel_end) {
            if(label_data->sel_start != ta->sel_end || label_data->sel_end != ta->sel_start) {
                label_data->sel_start = ta->sel_end;
                label_data->sel_end   = ta->sel_start;
                ltd_obj_invalidate(obj);
            }
        }
        else if(ta->sel_start < ta->sel_end) {
            if(label_data->sel_start != ta->sel_start || label_data->sel_end != ta->sel_end) {
                label_data->sel_start = ta->sel_start;
                label_data->sel_end   = ta->sel_end;
                ltd_obj_invalidate(obj);
            }
        }
        else {
            if(label_data->sel_start != LTD_DRAW_LABEL_NO_TXT_SEL || label_data->sel_end != LTD_DRAW_LABEL_NO_TXT_SEL) {
                label_data->sel_start = LTD_DRAW_LABEL_NO_TXT_SEL;
                label_data->sel_end   = LTD_DRAW_LABEL_NO_TXT_SEL;
                ltd_obj_invalidate(obj);
            }
        }
        /*Finish selection if necessary*/
        if(code == GUI_EVENT_PRESS_LOST || code == GUI_EVENT_RELEASED) {
            ta->text_sel_in_prog = 0;
        }
    }
#else
    /*Check if the click happened on the left side of the area outside the label*/
    if(rel_pos.x < 0) {
        char_id_at_click = 0;
    }
    /*Check if the click happened on the right side of the area outside the label*/
    else if(rel_pos.x >= label_width) {
        char_id_at_click = LTD_INPUT_CURSOR_LAST;
    }
    else {
        char_id_at_click = ltd_text_get_letter_on(ta->label, &rel_pos, true);
    }

    if(code == GUI_EVENT_PRESSED) ltd_input_set_cursor_pos(obj, char_id_at_click);
#endif
}

/* Returns true when no operation were performed
 * Returns false when a user defined text was inserted */
static bool insert_handler(ltd_obj_t * obj, const char * txt)
{
    ta_insert_replace = NULL;
    ltd_obj_send_event(obj, GUI_EVENT_INSERT, (char *)txt);

    /* Drop txt if insert replace is set to '\0' */
    if(ta_insert_replace && ta_insert_replace[0] == '\0')
        return false;

    if(ta_insert_replace) {
        /*Add the replaced text directly it's different from the original*/
        if(strcmp(ta_insert_replace, txt)) {
            ltd_input_add_text(obj, ta_insert_replace);
            return false;
        }
    }

    return true;
}

static void draw_placeholder(ltd_event_t * e)
{
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_input_t * ta = (ltd_input_t *)obj;
    ltd_layer_t * layer = ltd_event_get_layer(e);
    const char * txt = ltd_text_get_text(ta->label);

    /*Draw the place holder*/
    if(txt[0] == '\0' && ta->placeholder_txt && ta->placeholder_txt[0] != 0) {
        ltd_draw_label_dsc_t ph_dsc;
        ltd_draw_label_dsc_init(&ph_dsc);
        ltd_obj_init_draw_label_dsc(obj, LTD_PART_INPUT_PLACEHOLDER, &ph_dsc);

        if(ta->one_line) ph_dsc.flag |= LTD_TEXT_FLAG_EXPAND;

        int32_t left = ltd_obj_get_style_pad_left(obj, LTD_PART_MAIN);
        int32_t top = ltd_obj_get_style_pad_top(obj, LTD_PART_MAIN);
        int32_t border_width = ltd_obj_get_style_border_width(obj, LTD_PART_MAIN);
        ltd_area_t ph_coords;
        ltd_area_copy(&ph_coords, &obj->coords);
        ltd_area_move(&ph_coords, left + border_width, top + border_width);
        ph_dsc.text = ta->placeholder_txt;
        ltd_draw_label(layer, &ph_dsc, &ph_coords);
    }
}

static void draw_cursor(ltd_event_t * e)
{
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_input_t * ta = (ltd_input_t *)obj;
    ltd_layer_t * layer = ltd_event_get_layer(e);
    const char * txt = ltd_text_get_text(ta->label);

    if(ta->cursor.show == 0) return;

    ltd_draw_rect_dsc_t cur_dsc;
    ltd_draw_rect_dsc_init(&cur_dsc);
    ltd_obj_init_draw_rect_dsc(obj, LTD_PART_CURSOR, &cur_dsc);

    /*Draw he cursor according to the type*/
    ltd_area_t cur_area;
    ltd_area_copy(&cur_area, &ta->cursor.area);

    cur_area.x1 += ta->label->coords.x1;
    cur_area.y1 += ta->label->coords.y1;
    cur_area.x2 += ta->label->coords.x1;
    cur_area.y2 += ta->label->coords.y1;

    ltd_draw_rect(layer, &cur_dsc, &cur_area);

    int32_t border_width = ltd_obj_get_style_border_width(obj, LTD_PART_CURSOR);
    int32_t left = ltd_obj_get_style_pad_left(obj, LTD_PART_CURSOR) + border_width;
    int32_t top = ltd_obj_get_style_pad_top(obj, LTD_PART_CURSOR) + border_width;
    char letter_buf[8] = {0};
    memcpy(letter_buf, &txt[ta->cursor.txt_byte_pos], _ltd_text_encoded_size(&txt[ta->cursor.txt_byte_pos]));

    cur_area.x1 += left;
    cur_area.y1 += top;

    /*Draw the letter over the cursor only if
     *the cursor has background or the letter has different color than the original.
     *Else the original letter is drawn twice which makes it look bolder*/
    ltd_color_t label_color = ltd_obj_get_style_text_color(ta->label, 0);
    ltd_draw_label_dsc_t cur_label_dsc;
    ltd_draw_label_dsc_init(&cur_label_dsc);
    ltd_obj_init_draw_label_dsc(obj, LTD_PART_CURSOR, &cur_label_dsc);
    if(cur_dsc.bg_opa > LTD_OPA_MIN || !ltd_color_eq(cur_label_dsc.color, label_color)) {
        cur_label_dsc.text = letter_buf;
        cur_label_dsc.text_local = true;
        ltd_draw_label(layer, &cur_label_dsc, &cur_area);
    }
}

static void auto_hide_characters(ltd_obj_t * obj)
{
    ltd_input_t * ta = (ltd_input_t *) obj;

    if(ta->pwd_show_time == 0) {
        pwd_char_hider(obj);
    }
    else {
        ltd_anim_t a;
        ltd_anim_init(&a);
        ltd_anim_set_var(&a, ta);
        ltd_anim_set_exec_cb(&a, pwd_char_hider_anim);
        ltd_anim_set_duration(&a, ta->pwd_show_time);
        ltd_anim_set_values(&a, 0, 1);
        ltd_anim_set_path_cb(&a, ltd_anim_path_step);
        ltd_anim_set_completed_cb(&a, pwd_char_hider_anim_completed);
        ltd_anim_start(&a);
    }
}

static inline bool is_valid_but_non_printable_char(const uint32_t letter)
{
    if(letter == '\0' || letter == '\n' || letter == '\r') {
        return true;
    }

    return false;
}

#endif /*LTD_USE_INPUT*/
