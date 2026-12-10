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

#include "sinxos/gui/core/ltd-group.h"
#include "sinxos/gui/core/ltd-display.h"
#include "sinxos/gui/core/draw/ltd-draw.h"
#include "sinxos/gui/core/misc/ltd-color.h"
#include "sinxos/gui/core/misc/ltd-bidi.h"
#include "sinxos/math/math.h"
#include "sinxos/string.h"
#include "sinxos/gui/controls/ltd-text.h"
#include "sinxos/gui/controls/ltd-text-private.h"
#include "sinxos/log/ltd-log.h"
#include "sinxos/assert.h"


#ifdef CONFIG_USE_TEXT

#define MY_CLASS &ltd_text_class

#define LTD_LABEL_DEF_SCROLL_SPEED   ltd_anim_speed_clamped(40, 300, 10000)
#define LTD_LABEL_SCROLL_DELAY       300
#define LTD_LABEL_DOT_END_INV        0xFFFFFFFF
#define LTD_LABEL_HINT_HEIGHT_LIMIT  1024 /*Enable "hint" to buffer info about labels larger than this. (Speed up drawing)*/


static void ltd_text_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_text_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_text_event(const ltd_obj_class_t * class_p, ltd_event_t * e);
static void draw_main(ltd_event_t * e);

static void ltd_label_refr_text(ltd_obj_t * obj);
static void ltd_label_revert_dots(ltd_obj_t * label);

static bool ltd_label_set_dot_tmp(ltd_obj_t * label, char * data, uint32_t len);
static char* ltd_label_get_dot_tmp(ltd_obj_t * label);
static void ltd_label_dot_tmp_free(ltd_obj_t * label);
static void set_ofs_x_anim(void * obj, int32_t v);
static void set_ofs_y_anim(void * obj, int32_t v);
static size_t get_text_length(const char * text);
static void copy_text_to_label(ltd_text_t * label, const char * text);
static ltd_text_flag_t get_label_flags(ltd_text_t * label);
static void calculate_x_coordinate(int32_t * x, const ltd_text_align_t align, const char * txt,
                                   uint32_t length, const ltd_font_t * font, int32_t letter_space, ltd_area_t * txt_coords);

/**********************
 *  STATIC VARIABLES
 **********************/
const ltd_obj_class_t ltd_text_class = {
    .constructor_cb = ltd_text_constructor,
    .destructor_cb = ltd_text_destructor,
    .event_cb = ltd_text_event,
    .width_def = LTD_SIZE_CONTENT,
    .height_def = LTD_SIZE_CONTENT,
    .instance_size = sizeof(ltd_text_t),
    .base_class = &ltd_obj_class,
    .name = "text",
};

/*=====================
 * Setter functions
 *====================*/

void ltd_text_set_text(ltd_obj_t * obj, const char * text)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_text_t * label = (ltd_text_t *)obj;

    ltd_obj_invalidate(obj);

    /*If text is NULL then just refresh with the current text*/
    if(text == NULL) text = label->text;

    const size_t text_len = get_text_length(text);

    /*If set its own text then reallocate it (maybe its size changed)*/
    if(label->text == text && label->static_txt == 0) {
        label->text = realloc(label->text, text_len);
        assert(label->text);
        if(label->text == NULL) return;

#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
        _ltd_text_ap_proc(label->text, label->text);
#endif

    }
    else {
        /*Free the old text*/
        if(label->text != NULL && label->static_txt == 0) {
            free(label->text);
            label->text = NULL;
        }

        label->text = malloc(text_len);
        assert(label->text);
        if(label->text == NULL) return;

        copy_text_to_label(label, text);

        /*Now the text is dynamically allocated*/
        label->static_txt = 0;
    }

    ltd_label_refr_text(obj);
}

void ltd_text_set_text_fmt(ltd_obj_t * obj, const char * fmt, ...)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(fmt);

    ltd_obj_invalidate(obj);
    ltd_text_t * label = (ltd_text_t *)obj;

    /*If text is NULL then refresh*/
    if(fmt == NULL) {
        ltd_label_refr_text(obj);
        return;
    }

    if(label->text != NULL && label->static_txt == 0) {
        free(label->text);
        label->text = NULL;
    }

    va_list args;
    va_start(args, fmt);
    label->text = _ltd_text_set_text_vfmt(fmt, args);
    va_end(args);
    label->static_txt = 0; /*Now the text is dynamically allocated*/

    ltd_label_refr_text(obj);
}

void ltd_text_set_text_static(ltd_obj_t * obj, const char * text)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_text_t * label = (ltd_text_t *)obj;

    if(label->static_txt == 0 && label->text != NULL) {
        free(label->text);
        label->text = NULL;
    }

    if(text != NULL) {
        label->static_txt = 1;
        label->text       = (char *)text;
    }

    ltd_label_refr_text(obj);
}

void ltd_text_set_long_mode(ltd_obj_t * obj, ltd_text_long_mode_t long_mode)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_text_t * label = (ltd_text_t *)obj;

    /*Delete the old animation (if exists)*/
    ltd_anim_delete(obj, set_ofs_x_anim);
    ltd_anim_delete(obj, set_ofs_y_anim);
    ltd_point_set(&label->offset, 0, 0);

    if(long_mode == LTD_LABEL_LONG_SCROLL || long_mode == LTD_LABEL_LONG_SCROLL_CIRCULAR || long_mode == LTD_LABEL_LONG_CLIP)
        label->expand = 1;
    else
        label->expand = 0;

    /*Restore the character under the dots*/
    if(label->long_mode == LTD_LABEL_LONG_DOT && label->dot_end != LTD_LABEL_DOT_END_INV) {
        ltd_label_revert_dots(obj);
    }

    label->long_mode = long_mode;
    ltd_label_refr_text(obj);
}

void ltd_text_set_text_selection_start(ltd_obj_t * obj, uint32_t index)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

#if CONFIG_LABEL_TEXT_SELECTION
    ltd_text_t * label = (ltd_text_t *)obj;
    label->sel_start   = index;
    ltd_obj_invalidate(obj);
#endif
}

void ltd_text_set_text_selection_end(ltd_obj_t * obj, uint32_t index)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

#if CONFIG_LABEL_TEXT_SELECTION
    ltd_text_t * label = (ltd_text_t *)obj;
    label->sel_end     = index;
    ltd_obj_invalidate(obj);
#endif
}

/*=====================
 * Getter functions
 *====================*/

char * ltd_text_get_text(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_text_t * label = (ltd_text_t *)obj;
    return label->text;
}

ltd_text_long_mode_t ltd_text_get_long_mode(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_text_t * label = (ltd_text_t *)obj;
    return label->long_mode;
}

void ltd_text_get_letter_pos(const ltd_obj_t * obj, uint32_t char_id, ltd_point_t * pos)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(pos);

    ltd_text_t * label = (ltd_text_t *)obj;
    const char * txt = ltd_text_get_text(obj);
    const ltd_text_align_t align = ltd_obj_calculate_style_text_align(obj, LTD_PART_MAIN, txt);

    if(txt[0] == '\0') {
        pos->y = 0;
        switch(align) {
            case LTD_TEXT_ALIGN_LEFT:
                pos->x = 0;
                break;
            case LTD_TEXT_ALIGN_RIGHT:
                pos->x = ltd_obj_get_content_width(obj);
                break;
            case LTD_TEXT_ALIGN_CENTER:
                pos->x = ltd_obj_get_content_width(obj) / 2;
                break;
            default:
                break;
        }
        return;
    }

    ltd_text_flag_t flag = get_label_flags(label);
    if(ltd_obj_get_style_width(obj, LTD_PART_MAIN) == LTD_SIZE_CONTENT && !obj->w_layout) flag |= LTD_TEXT_FLAG_FIT;

    const uint32_t byte_id = _ltd_text_encoded_get_byte_id(txt, char_id);
    /*Search the line of the index letter*/
    const int32_t line_space = ltd_obj_get_style_text_line_space(obj, LTD_PART_MAIN);
    const int32_t letter_space = ltd_obj_get_style_text_letter_space(obj, LTD_PART_MAIN);

    const ltd_font_t * font = ltd_obj_get_style_text_font(obj, LTD_PART_MAIN);
    const int32_t letter_height = ltd_font_get_line_height(font);

    ltd_area_t txt_coords;
    ltd_obj_get_content_coords(obj, &txt_coords);
    const int32_t max_w = ltd_area_get_width(&txt_coords);

    int32_t y = 0;
    uint32_t line_start = 0;
    uint32_t new_line_start = 0;
    while(txt[new_line_start] != '\0') {
        new_line_start += _ltd_text_get_next_line(&txt[line_start], font, letter_space, max_w, NULL, flag);
        if(byte_id < new_line_start || txt[new_line_start] == '\0')
            break; /*The line of 'index' letter begins at 'line_start'*/

        y += letter_height + line_space;
        line_start = new_line_start;
    }

    /*If the last character is line break then go to the next line*/
    if(byte_id > 0) {
        if((txt[byte_id - 1] == '\n' || txt[byte_id - 1] == '\r') && txt[byte_id] == '\0') {
            y += letter_height + line_space;
            line_start = byte_id;
        }
    }

    const char * bidi_txt;
    uint32_t visual_byte_pos;
#ifdef CONFIG_USE_BIDI
    ltd_base_dir_t base_dir = ltd_obj_get_style_base_dir(obj, LTD_PART_MAIN);
    if(base_dir == LTD_BASE_DIR_AUTO) base_dir = _ltd_bidi_detect_base_dir(txt);

    char * mutable_bidi_txt = NULL;
    /*Handle Bidi*/
    if(new_line_start == byte_id) {
        visual_byte_pos = base_dir == LTD_BASE_DIR_RTL ? 0 : byte_id - line_start;
        bidi_txt = &txt[line_start];
    }
    else {
        uint32_t line_char_id = _ltd_text_encoded_get_char_id(&txt[line_start], byte_id - line_start);

        bool is_rtl;
        uint32_t visual_char_pos = _ltd_bidi_get_visual_pos(&txt[line_start], &mutable_bidi_txt, new_line_start - line_start, base_dir, line_char_id, &is_rtl);
        bidi_txt = mutable_bidi_txt;
        if(is_rtl) visual_char_pos++;

        visual_byte_pos = _ltd_text_encoded_get_byte_id(bidi_txt, visual_char_pos);
    }
#else
    bidi_txt = &txt[line_start];
    visual_byte_pos = byte_id - line_start;
#endif

    /*Calculate the x coordinate*/
    int32_t x = ltd_text_get_width(bidi_txt, visual_byte_pos, font, letter_space);
    if(char_id != line_start) x += letter_space;

    uint32_t length = new_line_start - line_start;
    calculate_x_coordinate(&x, align, bidi_txt, length, font, letter_space, &txt_coords);
    pos->x = x;
    pos->y = y;

#ifdef CONFIG_USE_BIDI
    if(mutable_bidi_txt) free(mutable_bidi_txt);
#endif
}

uint32_t ltd_text_get_letter_on(const ltd_obj_t * obj, ltd_point_t * pos_in, bool bidi)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(pos_in);
    ltd_text_t * label = (ltd_text_t *)obj;

    ltd_point_t pos;
    pos.x = pos_in->x - ltd_obj_get_style_pad_left(obj, LTD_PART_MAIN);
    pos.y = pos_in->y - ltd_obj_get_style_pad_top(obj, LTD_PART_MAIN);

    ltd_area_t txt_coords;
    ltd_obj_get_content_coords(obj, &txt_coords);
    const char * txt         = ltd_text_get_text(obj);
    uint32_t line_start      = 0;
    uint32_t new_line_start  = 0;
    int32_t max_w         = ltd_area_get_width(&txt_coords);
    const ltd_font_t * font   = ltd_obj_get_style_text_font(obj, LTD_PART_MAIN);
    const int32_t line_space = ltd_obj_get_style_text_line_space(obj, LTD_PART_MAIN);
    const int32_t letter_space = ltd_obj_get_style_text_letter_space(obj, LTD_PART_MAIN);
    const int32_t letter_height = ltd_font_get_line_height(font);
    int32_t y = 0;

    ltd_text_flag_t flag = get_label_flags(label);
    if(ltd_obj_get_style_width(obj, LTD_PART_MAIN) == LTD_SIZE_CONTENT && !obj->w_layout) flag |= LTD_TEXT_FLAG_FIT;

    /*Search the line of the index letter*/;
    while(txt[line_start] != '\0') {
        new_line_start += _ltd_text_get_next_line(&txt[line_start], font, letter_space, max_w, NULL, flag);

        if(pos.y <= y + letter_height) {
            /*The line is found (stored in 'line_start')*/
            /*Include the NULL terminator in the last line*/
            uint32_t tmp = new_line_start;
            uint32_t letter;
            letter = _ltd_text_encoded_prev(txt, &tmp);
            if(letter != '\n' && txt[new_line_start] == '\0') new_line_start++;
            break;
        }
        y += letter_height + line_space;

        line_start = new_line_start;
    }

    char * bidi_txt;

#ifdef CONFIG_USE_BIDI
    uint32_t txt_len;
    if(bidi) {
        bidi_txt = malloc(new_line_start - line_start + 1);
        txt_len = new_line_start - line_start;
        if(new_line_start > 0 && txt[new_line_start - 1] == '\0' && txt_len > 0) txt_len--;
        _ltd_bidi_process_paragraph(txt + line_start, bidi_txt, txt_len, ltd_obj_get_style_base_dir(obj, LTD_PART_MAIN), NULL, 0);
    }
    else
#endif
    {
        bidi_txt = (char *)txt + line_start;
    }

    /*Calculate the x coordinate*/
    int32_t x = 0;
    const ltd_text_align_t align = ltd_obj_calculate_style_text_align(obj, LTD_PART_MAIN, label->text);
    uint32_t length = new_line_start - line_start;
    calculate_x_coordinate(&x, align, bidi_txt, length, font, letter_space, &txt_coords);

    uint32_t i = 0;
    uint32_t i_act = i;

    if(new_line_start > 0) {
        while(i + line_start < new_line_start) {
            /*Get the current letter and the next letter for kerning*/
            /*Be careful 'i' already points to the next character*/
            uint32_t letter;
            uint32_t letter_next;
            _ltd_text_encoded_letter_next_2(bidi_txt, &letter, &letter_next, &i);

            int32_t gw = ltd_font_get_glyph_width(font, letter, letter_next);

            /*Finish if the x position or the last char of the next line is reached*/
            if(pos.x < x + gw || i + line_start == new_line_start ||  txt[i_act + line_start] == '\0') {
                i = i_act;
                break;
            }
            x += gw;
            x += letter_space;
            i_act = i;
        }
    }

    uint32_t logical_pos;
#ifdef CONFIG_USE_BIDI
    if(bidi) {
        /*Handle Bidi*/
        uint32_t cid = _ltd_text_encoded_get_char_id(bidi_txt, i);
        if(txt[line_start + i] == '\0') {
            logical_pos = i;
        }
        else {
            bool is_rtl;
            logical_pos = _ltd_bidi_get_logical_pos(&txt[line_start], NULL, txt_len, ltd_obj_get_style_base_dir(obj, LTD_PART_MAIN), cid, &is_rtl);
            if(is_rtl) logical_pos++;
        }
        free(bidi_txt);
    }
    else
#endif
    {
        logical_pos = _ltd_text_encoded_get_char_id(bidi_txt, i);
    }

    return  logical_pos + _ltd_text_encoded_get_char_id(txt, line_start);
}

bool ltd_text_is_char_under_pos(const ltd_obj_t * obj, ltd_point_t * pos)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(pos);

    ltd_area_t txt_coords;
    ltd_obj_get_content_coords(obj, &txt_coords);
    const char * txt         = ltd_text_get_text(obj);
    ltd_text_t * label     = (ltd_text_t *)obj;
    uint32_t line_start      = 0;
    uint32_t new_line_start  = 0;
    const int32_t max_w         = ltd_area_get_width(&txt_coords);
    const ltd_font_t * font   = ltd_obj_get_style_text_font(obj, LTD_PART_MAIN);
    const int32_t line_space = ltd_obj_get_style_text_line_space(obj, LTD_PART_MAIN);
    const int32_t letter_space = ltd_obj_get_style_text_letter_space(obj, LTD_PART_MAIN);
    const int32_t letter_height    = ltd_font_get_line_height(font);

    ltd_text_flag_t flag = get_label_flags(label);
    if(ltd_obj_get_style_width(obj, LTD_PART_MAIN) == LTD_SIZE_CONTENT && !obj->w_layout) flag |= LTD_TEXT_FLAG_FIT;

    /*Search the line of the index letter*/
    int32_t y = 0;
    while(txt[line_start] != '\0') {
        new_line_start += _ltd_text_get_next_line(&txt[line_start], font, letter_space, max_w, NULL, flag);

        if(pos->y <= y + letter_height) break; /*The line is found (stored in 'line_start')*/
        y += letter_height + line_space;

        line_start = new_line_start;
    }

    /*Calculate the x coordinate*/
    const ltd_text_align_t align = ltd_obj_calculate_style_text_align(obj, LTD_PART_MAIN, label->text);

    int32_t x = 0;
    if(align == LTD_TEXT_ALIGN_CENTER) {
        const int32_t line_w = ltd_text_get_width(&txt[line_start], new_line_start - line_start, font, letter_space);
        x += ltd_area_get_width(&txt_coords) / 2 - line_w / 2;
    }
    else if(align == LTD_TEXT_ALIGN_RIGHT) {
        const int32_t line_w = ltd_text_get_width(&txt[line_start], new_line_start - line_start, font, letter_space);
        x += ltd_area_get_width(&txt_coords) - line_w;
    }

    int32_t last_x = 0;
    uint32_t i           = line_start;
    uint32_t i_current   = i;
    uint32_t letter      = '\0';
    uint32_t letter_next = '\0';

    if(new_line_start > 0) {
        while(i <= new_line_start - 1) {
            /*Get the current letter and the next letter for kerning*/
            /*Be careful 'i' already points to the next character*/
            _ltd_text_encoded_letter_next_2(txt, &letter, &letter_next, &i);

            last_x = x;
            x += ltd_font_get_glyph_width(font, letter, letter_next);
            if(pos->x < x) {
                i = i_current;
                break;
            }
            x += letter_space;
            i_current = i;
        }
    }

    const int32_t max_diff = ltd_font_get_glyph_width(font, letter, letter_next) + letter_space + 1;
    return (pos->x >= (last_x - letter_space) && pos->x <= (last_x + max_diff));
}

uint32_t ltd_text_get_text_selection_start(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

#if CONFIG_LABEL_TEXT_SELECTION
    ltd_text_t * label = (ltd_text_t *)obj;
    return label->sel_start;
#else
    return CONFIG_LABEL_TEXT_SELECTION_OFF;
#endif
}

uint32_t ltd_text_get_text_selection_end(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

#if CONFIG_LABEL_TEXT_SELECTION
    ltd_text_t * label = (ltd_text_t *)obj;
    return label->sel_end;
#else
    return CONFIG_LABEL_TEXT_SELECTION_OFF;
#endif
}

/*=====================
 * Other functions
 *====================*/

void ltd_text_ins_text(ltd_obj_t * obj, uint32_t pos, const char * txt)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(txt);

    ltd_text_t * label = (ltd_text_t *)obj;

    /*Can not append to static text*/
    if(label->static_txt != 0) return;

    ltd_obj_invalidate(obj);

    /*Allocate space for the new text*/
    size_t old_len = strlen(label->text);
    size_t ins_len = strlen(txt);
    size_t new_len = ins_len + old_len;
    label->text        = realloc(label->text, new_len + 1);
    assert(label->text);
    if(label->text == NULL) return;

    if(pos == LTD_LABEL_POS_LAST) {
        pos = _ltd_text_get_encoded_length(label->text);
    }

    _ltd_text_ins(label->text, pos, txt);
    ltd_text_set_text(obj, NULL);
}

void ltd_text_cut_text(ltd_obj_t * obj, uint32_t pos, uint32_t cnt)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_text_t * label = (ltd_text_t *)obj;

    /*Can not append to static text*/
    if(label->static_txt) return;

    ltd_obj_invalidate(obj);

    char * label_txt = ltd_text_get_text(obj);
    /*Delete the characters*/
    _ltd_text_cut(label_txt, pos, cnt);

    /*Refresh the label*/
    ltd_label_refr_text(obj);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_text_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_text_t * label = (ltd_text_t *)obj;

    label->text       = NULL;
    label->static_txt = 0;
    label->dot_end    = LTD_LABEL_DOT_END_INV;
    label->long_mode  = LTD_LABEL_LONG_WRAP;
    ltd_point_set(&label->offset, 0, 0);

#if CONFIG_LABEL_LONG_TXT_HINT
    label->hint.line_start = -1;
    label->hint.coord_y    = 0;
    label->hint.y          = 0;
#endif

#if CONFIG_LABEL_TEXT_SELECTION
    label->sel_start = LTD_DRAW_LABEL_NO_TXT_SEL;
    label->sel_end   = LTD_DRAW_LABEL_NO_TXT_SEL;
#endif
    label->dot.tmp_ptr   = NULL;
    label->dot_tmp_alloc = 0;

    ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_CLICKABLE);
    ltd_text_set_long_mode(obj, LTD_LABEL_LONG_WRAP);
    ltd_text_set_text(obj, LTD_LABEL_DEFAULT_TEXT);

    LTD_TRACE_OBJ_CREATE("finished");
}

static void ltd_text_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_text_t * label = (ltd_text_t *)obj;

    ltd_label_dot_tmp_free(obj);
    if(!label->static_txt) free(label->text);
    label->text = NULL;
}

static void ltd_text_event(const ltd_obj_class_t * class_p, ltd_event_t * e)
{
    /*Call the ancestor's event handler*/
    const bool res = ltd_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    const ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * obj = ltd_event_get_current_target(e);

    if((code == GUI_EVENT_STYLE_CHANGED) || (code == GUI_EVENT_SIZE_CHANGED)) {
        /*Revert dots for proper refresh*/
        ltd_label_revert_dots(obj);
        ltd_label_refr_text(obj);
    }
    else if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {
        /* Italic or other non-typical letters can be drawn of out of the object.
         * It happens if box_w + ofs_x > adw_w in the glyph.
         * To avoid this add some extra draw area.
         * font_h / 4 is an empirical value. */
        const ltd_font_t * font = ltd_obj_get_style_text_font(obj, LTD_PART_MAIN);
        const int32_t font_h = ltd_font_get_line_height(font);
        ltd_event_set_ext_draw_size(e, font_h / 4);
    }
    else if(code == GUI_EVENT_GET_SELF_SIZE) {
        ltd_text_t * label = (ltd_text_t *)obj;
        if(label->invalid_size_cache) {
            const ltd_font_t * font = ltd_obj_get_style_text_font(obj, LTD_PART_MAIN);
            int32_t letter_space = ltd_obj_get_style_text_letter_space(obj, LTD_PART_MAIN);
            int32_t line_space = ltd_obj_get_style_text_line_space(obj, LTD_PART_MAIN);
            ltd_text_flag_t flag = LTD_TEXT_FLAG_NONE;
            if(label->expand != 0) flag |= LTD_TEXT_FLAG_EXPAND;

            int32_t w = ltd_obj_get_content_width(obj);
            if(ltd_obj_get_style_width(obj, LTD_PART_MAIN) == LTD_SIZE_CONTENT && !obj->w_layout) w = LTD_COORD_MAX;
            else w = ltd_obj_get_content_width(obj);

            ltd_text_get_size(&label->size_cache, label->text, font, letter_space, line_space, w, flag);
            label->invalid_size_cache = false;
        }

        ltd_point_t * self_size = ltd_event_get_param(e);
        self_size->x = MAX2(self_size->x, label->size_cache.x);
        self_size->y = MAX2(self_size->y, label->size_cache.y);
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        draw_main(e);
    }
}

static void draw_main(ltd_event_t * e)
{
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_text_t * label = (ltd_text_t *)obj;
    ltd_layer_t * layer = ltd_event_get_layer(e);

    ltd_area_t txt_coords;
    ltd_obj_get_content_coords(obj, &txt_coords);

    ltd_text_flag_t flag = LTD_TEXT_FLAG_NONE;
    if(label->expand != 0) flag |= LTD_TEXT_FLAG_EXPAND;
    if(ltd_obj_get_style_width(obj, LTD_PART_MAIN) == LTD_SIZE_CONTENT && !obj->w_layout) flag |= LTD_TEXT_FLAG_FIT;

    ltd_draw_label_dsc_t label_draw_dsc;
    ltd_draw_label_dsc_init(&label_draw_dsc);
    label_draw_dsc.text = label->text;
    label_draw_dsc.ofs_x = label->offset.x;
    label_draw_dsc.ofs_y = label->offset.y;
#if CONFIG_LABEL_LONG_TXT_HINT
    if(label->long_mode != LTD_LABEL_LONG_SCROLL_CIRCULAR && ltd_area_get_height(&txt_coords) >= LTD_LABEL_HINT_HEIGHT_LIMIT) {
        label_draw_dsc.hint = &label->hint;
    }
#endif

    label_draw_dsc.flag = flag;
    ltd_obj_init_draw_label_dsc(obj, LTD_PART_MAIN, &label_draw_dsc);
    ltd_bidi_calculate_align(&label_draw_dsc.align, &label_draw_dsc.bidi_dir, label->text);

    label_draw_dsc.sel_start = ltd_text_get_text_selection_start(obj);
    label_draw_dsc.sel_end = ltd_text_get_text_selection_end(obj);
    if(label_draw_dsc.sel_start != LTD_DRAW_LABEL_NO_TXT_SEL && label_draw_dsc.sel_end != LTD_DRAW_LABEL_NO_TXT_SEL) {
        label_draw_dsc.sel_color = ltd_obj_get_style_text_color_filtered(obj, LTD_PART_SELECTED);
        label_draw_dsc.sel_bg_color = ltd_obj_get_style_bg_color(obj, LTD_PART_SELECTED);
    }

    /* In SCROLL and SCROLL_CIRCULAR mode the CENTER and RIGHT are pointless, so remove them.
     * (In addition, they will create misalignment in this situation)*/
    if((label->long_mode == LTD_LABEL_LONG_SCROLL || label->long_mode == LTD_LABEL_LONG_SCROLL_CIRCULAR) &&
       (label_draw_dsc.align == LTD_TEXT_ALIGN_CENTER || label_draw_dsc.align == LTD_TEXT_ALIGN_RIGHT)) {
        ltd_point_t size;
        ltd_text_get_size(&size, label->text, label_draw_dsc.font, label_draw_dsc.letter_space, label_draw_dsc.line_space,
                         LTD_COORD_MAX, flag);
        if(size.x > ltd_area_get_width(&txt_coords)) {
            label_draw_dsc.align = LTD_TEXT_ALIGN_LEFT;
        }
    }

    ltd_area_t txt_clip;
    bool is_common = _ltd_area_intersect(&txt_clip, &txt_coords, &layer->_clip_area);
    if(!is_common) {
        return;
    }

    if(label->long_mode == LTD_LABEL_LONG_WRAP) {
        int32_t s = ltd_obj_get_scroll_top(obj);
        ltd_area_move(&txt_coords, 0, -s);
        txt_coords.y2 = obj->coords.y2;
    }
    if(label->long_mode == LTD_LABEL_LONG_SCROLL || label->long_mode == LTD_LABEL_LONG_SCROLL_CIRCULAR) {
        const ltd_area_t clip_area_ori = layer->_clip_area;
        layer->_clip_area = txt_clip;
        ltd_draw_label(layer, &label_draw_dsc, &txt_coords);
        layer->_clip_area = clip_area_ori;
    }
    else {
        ltd_draw_label(layer, &label_draw_dsc, &txt_coords);
    }

    ltd_area_t clip_area_ori = layer->_clip_area;
    layer->_clip_area = txt_clip;

    if(label->long_mode == LTD_LABEL_LONG_SCROLL_CIRCULAR) {
        ltd_point_t size;
        ltd_text_get_size(&size, label->text, label_draw_dsc.font, label_draw_dsc.letter_space, label_draw_dsc.line_space,
                         LTD_COORD_MAX, flag);

        /*Draw the text again on label to the original to make a circular effect */
        if(size.x > ltd_area_get_width(&txt_coords)) {
            label_draw_dsc.ofs_x = label->offset.x + size.x +
                                   ltd_font_get_glyph_width(label_draw_dsc.font, ' ', ' ') * CONFIG_LABEL_WAIT_CHAR_COUNT;
            label_draw_dsc.ofs_y = label->offset.y;

            ltd_draw_label(layer, &label_draw_dsc, &txt_coords);
        }

        /*Draw the text again below the original to make a circular effect */
        if(size.y > ltd_area_get_height(&txt_coords)) {
            label_draw_dsc.ofs_x = label->offset.x;
            label_draw_dsc.ofs_y = label->offset.y + size.y + ltd_font_get_line_height(label_draw_dsc.font);

            ltd_draw_label(layer, &label_draw_dsc, &txt_coords);
        }
    }

    layer->_clip_area = clip_area_ori;
}

static void overwrite_anim_property(ltd_anim_t * dest, const ltd_anim_t * src, ltd_text_long_mode_t mode)
{
    switch(mode) {
        case LTD_LABEL_LONG_SCROLL:
            /** If the dest animation is already running, overwrite is not allowed */
            if(dest->act_time <= 0)
                dest->act_time = src->act_time;
            dest->repeat_cnt = src->repeat_cnt;
            dest->repeat_delay = src->repeat_delay;
            dest->completed_cb = src->completed_cb;
            dest->playback_delay = src->playback_delay;
            break;
        case LTD_LABEL_LONG_SCROLL_CIRCULAR:
            /** If the dest animation is already running, overwrite is not allowed */
            if(dest->act_time <= 0)
                dest->act_time = src->act_time;
            dest->repeat_cnt = src->repeat_cnt;
            dest->repeat_delay = src->repeat_delay;
            dest->completed_cb = src->completed_cb;
            break;
        default:
            break;
    }
}

/**
 * Refresh the label with its text stored in its extended data
 * @param label pointer to a label object
 */
static void ltd_label_refr_text(ltd_obj_t * obj)
{
    ltd_text_t * label = (ltd_text_t *)obj;
    if(label->text == NULL) return;
#if CONFIG_LABEL_LONG_TXT_HINT
    label->hint.line_start = -1; /*The hint is invalid if the text changes*/
#endif
    label->invalid_size_cache = true;

    ltd_area_t txt_coords;
    ltd_obj_get_content_coords(obj, &txt_coords);
    int32_t max_w         = ltd_area_get_width(&txt_coords);
    const ltd_font_t * font   = ltd_obj_get_style_text_font(obj, LTD_PART_MAIN);
    int32_t line_space = ltd_obj_get_style_text_line_space(obj, LTD_PART_MAIN);
    int32_t letter_space = ltd_obj_get_style_text_letter_space(obj, LTD_PART_MAIN);

    /*Calc. the height and longest line*/
    ltd_point_t size;
    ltd_text_flag_t flag = LTD_TEXT_FLAG_NONE;
    if(label->expand != 0) flag |= LTD_TEXT_FLAG_EXPAND;
    if(ltd_obj_get_style_width(obj, LTD_PART_MAIN) == LTD_SIZE_CONTENT && !obj->w_layout) flag |= LTD_TEXT_FLAG_FIT;

    ltd_text_get_size(&size, label->text, font, letter_space, line_space, max_w, flag);

    ltd_obj_refresh_self_size(obj);

    /*In scroll mode start an offset animation*/
    if(label->long_mode == LTD_LABEL_LONG_SCROLL) {
        const ltd_anim_t * anim_template = ltd_obj_get_style_anim(obj, LTD_PART_MAIN);
        uint32_t anim_time = ltd_obj_get_style_anim_duration(obj, LTD_PART_MAIN);
        if(anim_time == 0) anim_time = LTD_LABEL_DEF_SCROLL_SPEED;
        ltd_anim_t a;
        ltd_anim_init(&a);
        ltd_anim_set_var(&a, obj);
        ltd_anim_set_repeat_count(&a, CONFIG_ANIM_REPEAT_INFINITE);
        ltd_anim_set_playback_delay(&a, LTD_LABEL_SCROLL_DELAY);
        ltd_anim_set_repeat_delay(&a, a.playback_delay);

        bool hor_anim = false;
        if(size.x > ltd_area_get_width(&txt_coords)) {
            int32_t start = 0;
            int32_t end = 0;

#ifdef CONFIG_USE_BIDI
            ltd_base_dir_t base_dir = ltd_obj_get_style_base_dir(obj, LTD_PART_MAIN);

            if(base_dir == LTD_BASE_DIR_AUTO)
                base_dir = _ltd_bidi_detect_base_dir(label->text);

            if(base_dir == LTD_BASE_DIR_RTL) {
                start = ltd_area_get_width(&txt_coords) - size.x;
                end = 0;
            }
            else {
                start = 0;
                end = ltd_area_get_width(&txt_coords) - size.x;
            }
#else
            end = ltd_area_get_width(&txt_coords) - size.x;
#endif

            ltd_anim_set_values(&a, start, end);
            ltd_anim_set_exec_cb(&a, set_ofs_x_anim);

            ltd_anim_t * anim_cur = ltd_anim_get(obj, set_ofs_x_anim);
            int32_t act_time = 0;
            bool playback_now = false;
            if(anim_cur) {
                act_time = anim_cur->act_time;
                playback_now = anim_cur->playback_now;
            }
            if(act_time < a.duration) {
                a.act_time = act_time;      /*To keep the old position*/
                a.early_apply = 0;
                if(playback_now) {
                    a.playback_now = 1;
                    /*Swap the start and end values*/
                    int32_t tmp;
                    tmp      = a.start_value;
                    a.start_value = a.end_value;
                    a.end_value   = tmp;
                }
            }

            ltd_anim_set_duration(&a, anim_time);
            ltd_anim_set_playback_duration(&a, a.duration);

            /*If a template animation exists, overwrite some property*/
            if(anim_template)
                overwrite_anim_property(&a, anim_template, label->long_mode);
            ltd_anim_start(&a);
            hor_anim = true;
        }
        else {
            /*Delete the offset animation if not required*/
            ltd_anim_delete(obj, set_ofs_x_anim);
            label->offset.x = 0;
        }

        if(size.y > ltd_area_get_height(&txt_coords) && hor_anim == false) {
            ltd_anim_set_values(&a, 0, ltd_area_get_height(&txt_coords) - size.y - (ltd_font_get_line_height(font)));
            ltd_anim_set_exec_cb(&a, set_ofs_y_anim);

            ltd_anim_t * anim_cur = ltd_anim_get(obj, set_ofs_y_anim);
            int32_t act_time = 0;
            bool playback_now = false;
            if(anim_cur) {
                act_time = anim_cur->act_time;
                playback_now = anim_cur->playback_now;
            }
            if(act_time < a.duration) {
                a.act_time = act_time;      /*To keep the old position*/
                a.early_apply = 0;
                if(playback_now) {
                    a.playback_now = 1;
                    /*Swap the start and end values*/
                    int32_t tmp;
                    tmp      = a.start_value;
                    a.start_value = a.end_value;
                    a.end_value   = tmp;
                }
            }

            ltd_anim_set_duration(&a, anim_time);
            ltd_anim_set_playback_duration(&a, a.duration);

            /*If a template animation exists, overwrite some property*/
            if(anim_template)
                overwrite_anim_property(&a, anim_template, label->long_mode);
            ltd_anim_start(&a);
        }
        else {
            /*Delete the offset animation if not required*/
            ltd_anim_delete(obj, set_ofs_y_anim);
            label->offset.y = 0;
        }
    }
    /*In roll inf. mode keep the size but start offset animations*/
    else if(label->long_mode == LTD_LABEL_LONG_SCROLL_CIRCULAR) {
        const ltd_anim_t * anim_template = ltd_obj_get_style_anim(obj, LTD_PART_MAIN);
        uint32_t anim_time = ltd_obj_get_style_anim_duration(obj, LTD_PART_MAIN);
        if(anim_time == 0) anim_time = LTD_LABEL_DEF_SCROLL_SPEED;
        ltd_anim_t a;
        ltd_anim_init(&a);
        ltd_anim_set_var(&a, obj);
        ltd_anim_set_repeat_count(&a, CONFIG_ANIM_REPEAT_INFINITE);

        bool hor_anim = false;
        if(size.x > ltd_area_get_width(&txt_coords)) {
#ifdef CONFIG_USE_BIDI
            int32_t start, end;
            ltd_base_dir_t base_dir = ltd_obj_get_style_base_dir(obj, LTD_PART_MAIN);

            if(base_dir == LTD_BASE_DIR_AUTO)
                base_dir = _ltd_bidi_detect_base_dir(label->text);

            if(base_dir == LTD_BASE_DIR_RTL) {
                start = -size.x - ltd_font_get_glyph_width(font, ' ', ' ') * CONFIG_LABEL_WAIT_CHAR_COUNT;
                end = 0;
            }
            else {
                start = 0;
                end = -size.x - ltd_font_get_glyph_width(font, ' ', ' ') * CONFIG_LABEL_WAIT_CHAR_COUNT;
            }

            ltd_anim_set_values(&a, start, end);
#else
            ltd_anim_set_values(&a, 0, -size.x - ltd_font_get_glyph_width(font, ' ', ' ') * CONFIG_LABEL_WAIT_CHAR_COUNT);
#endif
            ltd_anim_set_exec_cb(&a, set_ofs_x_anim);
            ltd_anim_set_duration(&a, anim_time);

            ltd_anim_t * anim_cur = ltd_anim_get(obj, set_ofs_x_anim);
            int32_t act_time = anim_cur ? anim_cur->act_time : 0;

            /*If a template animation exists, overwrite some property*/
            if(anim_template) {
                overwrite_anim_property(&a, anim_template, label->long_mode);
            }
            else if(act_time < a.duration) {
                a.act_time = act_time;      /*To keep the old position when the label text is updated mid-scrolling*/
                a.early_apply = 0;
            }

            ltd_anim_start(&a);
            hor_anim = true;
        }
        else {
            /*Delete the offset animation if not required*/
            ltd_anim_delete(obj, set_ofs_x_anim);
            label->offset.x = 0;
        }

        if(size.y > ltd_area_get_height(&txt_coords) && hor_anim == false) {
            ltd_anim_set_values(&a, 0, -size.y - (ltd_font_get_line_height(font)));
            ltd_anim_set_exec_cb(&a, set_ofs_y_anim);
            ltd_anim_set_duration(&a, anim_time);

            ltd_anim_t * anim_cur = ltd_anim_get(obj, set_ofs_y_anim);
            int32_t act_time = anim_cur ? anim_cur->act_time : 0;

            /*If a template animation exists, overwrite some property*/
            if(anim_template) {
                overwrite_anim_property(&a, anim_template, label->long_mode);
            }
            else if(act_time < a.duration) {
                a.act_time = act_time;      /*To keep the old position when the label text is updated mid-scrolling*/
                a.early_apply = 0;
            }

            ltd_anim_start(&a);
        }
        else {
            /*Delete the offset animation if not required*/
            ltd_anim_delete(obj, set_ofs_y_anim);
            label->offset.y = 0;
        }
    }
    else if(label->long_mode == LTD_LABEL_LONG_DOT) {
        if(size.y <= ltd_area_get_height(&txt_coords)) { /*No dots are required, the text is short enough*/
            label->dot_end = LTD_LABEL_DOT_END_INV;
        }
        else if(size.y <= ltd_font_get_line_height(font)) { /*No dots are required for one-line texts*/
            label->dot_end = LTD_LABEL_DOT_END_INV;
        }
        else if(_ltd_text_get_encoded_length(label->text) <= LTD_LABEL_DOT_NUM) {   /*Don't turn to dots all the characters*/
            label->dot_end = LTD_LABEL_DOT_END_INV;
        }
        else {
            ltd_point_t p;
            int32_t y_overed;
            p.x = ltd_area_get_width(&txt_coords) -
                  (ltd_font_get_glyph_width(font, '.', '.') + letter_space) *
                  LTD_LABEL_DOT_NUM; /*Shrink with dots*/
            p.y = ltd_area_get_height(&txt_coords);
            y_overed = p.y %
                       (ltd_font_get_line_height(font) + line_space); /*Round down to the last line*/
            if(y_overed >= ltd_font_get_line_height(font)) {
                p.y -= y_overed;
                p.y += ltd_font_get_line_height(font);
            }
            else {
                p.y -= y_overed;
                p.y -= line_space;
            }

            uint32_t letter_id = ltd_text_get_letter_on(obj, &p, false);

            /*Be sure there is space for the dots*/
            size_t txt_len = strlen(label->text);
            uint32_t byte_id     = _ltd_text_encoded_get_byte_id(label->text, letter_id);
            while(byte_id + LTD_LABEL_DOT_NUM > txt_len) {
                _ltd_text_encoded_prev(label->text, &byte_id);
                letter_id--;
            }

            /*Save letters under the dots and replace them with dots*/
            uint32_t byte_id_ori = byte_id;
            uint32_t i;
            uint8_t len = 0;
            for(i = 0; i <= LTD_LABEL_DOT_NUM; i++) {
                len += _ltd_text_encoded_size(&label->text[byte_id]);
                _ltd_text_encoded_next(label->text, &byte_id);
                if(len > LTD_LABEL_DOT_NUM || byte_id > txt_len) {
                    break;
                }
            }

            if(ltd_label_set_dot_tmp(obj, &label->text[byte_id_ori], len)) {
                for(i = 0; i < LTD_LABEL_DOT_NUM; i++) {
                    label->text[byte_id_ori + i] = '.';
                }
                label->text[byte_id_ori + LTD_LABEL_DOT_NUM] = '\0';
                label->dot_end                              = letter_id + LTD_LABEL_DOT_NUM;
            }
        }
    }
    else if(label->long_mode == LTD_LABEL_LONG_CLIP) {
        /*Do nothing*/
    }

    ltd_obj_invalidate(obj);
}

static void ltd_label_revert_dots(ltd_obj_t * obj)
{
    ltd_text_t * label = (ltd_text_t *)obj;

    if(label->long_mode != LTD_LABEL_LONG_DOT) return;
    if(label->dot_end == LTD_LABEL_DOT_END_INV) return;

    const uint32_t letter_i = label->dot_end - LTD_LABEL_DOT_NUM;
    const uint32_t byte_i = _ltd_text_encoded_get_byte_id(label->text, letter_i);

    /*Restore the characters*/
    uint8_t i = 0;
    char * dot_tmp = ltd_label_get_dot_tmp(obj);
    while(label->text[byte_i + i] != '\0') {
        label->text[byte_i + i] = dot_tmp[i];
        i++;
    }
    label->text[byte_i + i] = dot_tmp[i];

    ltd_label_dot_tmp_free(obj);

    label->dot_end = LTD_LABEL_DOT_END_INV;
}

/**
 * Store `len` characters from `data`. Allocates space if necessary.
 *
 * @param label pointer to label object
 * @param len Number of characters to store.
 * @return true on success.
 */
static bool ltd_label_set_dot_tmp(ltd_obj_t * obj, char * data, uint32_t len)
{

    ltd_text_t * label = (ltd_text_t *)obj;
    ltd_label_dot_tmp_free(obj); /*Deallocate any existing space*/
    if(len > sizeof(char *)) {
        /*Memory needs to be allocated. Allocates an additional byte
         *for a NULL-terminator so it can be copied.*/
        label->dot.tmp_ptr = malloc(len + 1);
        if(label->dot.tmp_ptr == NULL) {
            LTD_LOG_ERROR("Failed to allocate memory for dot_tmp_ptr");
            return false;
        }
        memcpy(label->dot.tmp_ptr, data, len);
        label->dot.tmp_ptr[len] = '\0';
        label->dot_tmp_alloc    = true;
    }
    else {
        /*Characters can be directly stored in object*/
        label->dot_tmp_alloc = false;
        memcpy(label->dot.tmp, data, len);
    }
    return true;
}

/**
 * Get the stored dot_tmp characters
 * @param label pointer to label object
 * @return char pointer to a stored characters. Is *not* necessarily NULL-terminated.
 */
static char * ltd_label_get_dot_tmp(ltd_obj_t * obj)
{
    ltd_text_t * label = (ltd_text_t *)obj;
    if(label->dot_tmp_alloc) {
        return label->dot.tmp_ptr;
    }
    else {
        return label->dot.tmp;
    }
}

/**
 * Free the dot_tmp_ptr field if it was previously allocated.
 * Always clears the field
 * @param label pointer to label object.
 */
static void ltd_label_dot_tmp_free(ltd_obj_t * obj)
{
    ltd_text_t * label = (ltd_text_t *)obj;
    if(label->dot_tmp_alloc && label->dot.tmp_ptr) {
        free(label->dot.tmp_ptr);
    }
    label->dot_tmp_alloc = false;
    label->dot.tmp_ptr   = NULL;
}

static void set_ofs_x_anim(void * obj, int32_t v)
{
    ltd_text_t * label = (ltd_text_t *)obj;
    label->offset.x    = v;
    ltd_obj_invalidate(obj);
}

static void set_ofs_y_anim(void * obj, int32_t v)
{
    ltd_text_t * label = (ltd_text_t *)obj;
    label->offset.y    = v;
    ltd_obj_invalidate(obj);
}

static size_t get_text_length(const char * text)
{
    size_t len = 0;
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    len = _ltd_text_ap_calc_bytes_count(text);
#else
    len = strlen(text) + 1;
#endif

    return len;
}

static void copy_text_to_label(ltd_text_t * label, const char * text)
{
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    _ltd_text_ap_proc(text, label->text);
#else
    strcpy(label->text, text);
#endif
}

static ltd_text_flag_t get_label_flags(ltd_text_t * label)
{
    ltd_text_flag_t flag = LTD_TEXT_FLAG_NONE;

    if(label->expand) flag |= LTD_TEXT_FLAG_EXPAND;

    return flag;
}

/* Function created because of this pattern be used in multiple functions */
static void calculate_x_coordinate(int32_t * x, const ltd_text_align_t align, const char * txt, uint32_t length,
                                   const ltd_font_t * font, int32_t letter_space, ltd_area_t * txt_coords)
{
    if(align == LTD_TEXT_ALIGN_CENTER) {
        const int32_t line_w = ltd_text_get_width(txt, length, font, letter_space);
        *x += ltd_area_get_width(txt_coords) / 2 - line_w / 2;
    }
    else if(align == LTD_TEXT_ALIGN_RIGHT) {
        const int32_t line_w = ltd_text_get_width(txt, length, font, letter_space);
        *x += ltd_area_get_width(txt_coords) - line_w;
    }
    else {
        /* Nothing to do */
    }
}


/**
 * PUBLIC FUNCTIONS
 */

ltd_obj_t* ltd_text_create(ltd_obj_t* parent, const char* text)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t* label = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(label);
    ltd_text_set_text(label, text);
    return label;
}

void ltd_text_set_color(ltd_obj_t* obj, char* rgb)
{
    strlist* rgblist = strsplit(rgb, ",");

    ltd_return_if_not(rgblist->size == 3);

    int r = str2int(rgblist->data[0]);
    int g = str2int(rgblist->data[1]);
    int b = str2int(rgblist->data[2]);

    ltd_color_t color = ltd_color_make(r, g, b);
    ltd_obj_set_style_text_color(obj, color, 0);
}

void ltd_text_set_font_size(ltd_obj_t* obj, int fontsize)
{
    ltd_font_t* font = ltd_font_create(NULL, fontsize);
    ltd_obj_set_style_text_font(obj, font, 0);
}

#endif /*LTD_USE_LABEL*/