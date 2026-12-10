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

#include "sinxos/gui/core/sinxos-group.h"
#include "sinxos/gui/core/sinxos-display.h"
#include "sinxos/gui/core/draw/sinxos-draw.h"
#include "sinxos/gui/core/misc/sinxos-color.h"
#include "sinxos/gui/core/misc/sinxos-bidi.h"
#include "sinxos/math/math.h"
#include "sinxos/string.h"
#include "sinxos/gui/controls/sinxos-text.h"
#include "sinxos/gui/controls/sinxos-text-private.h"
#include "sinxos/log/sinxos-log.h"
#include "sinxos/assert.h"


#ifdef CONFIG_USE_TEXT

#define MY_CLASS &sinxos_text_class

#define SINXOS_LABEL_DEF_SCROLL_SPEED   sinxos_anim_speed_clamped(40, 300, 10000)
#define SINXOS_LABEL_SCROLL_DELAY       300
#define SINXOS_LABEL_DOT_END_INV        0xFFFFFFFF
#define SINXOS_LABEL_HINT_HEIGHT_LIMIT  1024 /*Enable "hint" to buffer info about labels larger than this. (Speed up drawing)*/


static void sinxos_text_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_text_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_text_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);
static void draw_main(sinxos_event_t * e);

static void sinxos_label_refr_text(sinxos_obj_t * obj);
static void sinxos_label_revert_dots(sinxos_obj_t * label);

static bool sinxos_label_set_dot_tmp(sinxos_obj_t * label, char * data, uint32_t len);
static char* sinxos_label_get_dot_tmp(sinxos_obj_t * label);
static void sinxos_label_dot_tmp_free(sinxos_obj_t * label);
static void set_ofs_x_anim(void * obj, int32_t v);
static void set_ofs_y_anim(void * obj, int32_t v);
static size_t get_text_length(const char * text);
static void copy_text_to_label(sinxos_text_t * label, const char * text);
static sinxos_text_flag_t get_label_flags(sinxos_text_t * label);
static void calculate_x_coordinate(int32_t * x, const sinxos_text_align_t align, const char * txt,
                                   uint32_t length, const sinxos_font_t * font, int32_t letter_space, sinxos_area_t * txt_coords);

/**********************
 *  STATIC VARIABLES
 **********************/
const sinxos_obj_class_t sinxos_text_class = {
    .constructor_cb = sinxos_text_constructor,
    .destructor_cb = sinxos_text_destructor,
    .event_cb = sinxos_text_event,
    .width_def = SINXOS_SIZE_CONTENT,
    .height_def = SINXOS_SIZE_CONTENT,
    .instance_size = sizeof(sinxos_text_t),
    .base_class = &sinxos_obj_class,
    .name = "text",
};

/*=====================
 * Setter functions
 *====================*/

void sinxos_text_set_text(sinxos_obj_t * obj, const char * text)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_text_t * label = (sinxos_text_t *)obj;

    sinxos_obj_invalidate(obj);

    /*If text is NULL then just refresh with the current text*/
    if(text == NULL) text = label->text;

    const size_t text_len = get_text_length(text);

    /*If set its own text then reallocate it (maybe its size changed)*/
    if(label->text == text && label->static_txt == 0) {
        label->text = realloc(label->text, text_len);
        assert(label->text);
        if(label->text == NULL) return;

#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
        _sinxos_text_ap_proc(label->text, label->text);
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

    sinxos_label_refr_text(obj);
}

void sinxos_text_set_text_fmt(sinxos_obj_t * obj, const char * fmt, ...)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(fmt);

    sinxos_obj_invalidate(obj);
    sinxos_text_t * label = (sinxos_text_t *)obj;

    /*If text is NULL then refresh*/
    if(fmt == NULL) {
        sinxos_label_refr_text(obj);
        return;
    }

    if(label->text != NULL && label->static_txt == 0) {
        free(label->text);
        label->text = NULL;
    }

    va_list args;
    va_start(args, fmt);
    label->text = _sinxos_text_set_text_vfmt(fmt, args);
    va_end(args);
    label->static_txt = 0; /*Now the text is dynamically allocated*/

    sinxos_label_refr_text(obj);
}

void sinxos_text_set_text_static(sinxos_obj_t * obj, const char * text)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_text_t * label = (sinxos_text_t *)obj;

    if(label->static_txt == 0 && label->text != NULL) {
        free(label->text);
        label->text = NULL;
    }

    if(text != NULL) {
        label->static_txt = 1;
        label->text       = (char *)text;
    }

    sinxos_label_refr_text(obj);
}

void sinxos_text_set_long_mode(sinxos_obj_t * obj, sinxos_text_long_mode_t long_mode)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_text_t * label = (sinxos_text_t *)obj;

    /*Delete the old animation (if exists)*/
    sinxos_anim_delete(obj, set_ofs_x_anim);
    sinxos_anim_delete(obj, set_ofs_y_anim);
    sinxos_point_set(&label->offset, 0, 0);

    if(long_mode == SINXOS_LABEL_LONG_SCROLL || long_mode == SINXOS_LABEL_LONG_SCROLL_CIRCULAR || long_mode == SINXOS_LABEL_LONG_CLIP)
        label->expand = 1;
    else
        label->expand = 0;

    /*Restore the character under the dots*/
    if(label->long_mode == SINXOS_LABEL_LONG_DOT && label->dot_end != SINXOS_LABEL_DOT_END_INV) {
        sinxos_label_revert_dots(obj);
    }

    label->long_mode = long_mode;
    sinxos_label_refr_text(obj);
}

void sinxos_text_set_text_selection_start(sinxos_obj_t * obj, uint32_t index)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

#if CONFIG_LABEL_TEXT_SELECTION
    sinxos_text_t * label = (sinxos_text_t *)obj;
    label->sel_start   = index;
    sinxos_obj_invalidate(obj);
#endif
}

void sinxos_text_set_text_selection_end(sinxos_obj_t * obj, uint32_t index)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

#if CONFIG_LABEL_TEXT_SELECTION
    sinxos_text_t * label = (sinxos_text_t *)obj;
    label->sel_end     = index;
    sinxos_obj_invalidate(obj);
#endif
}

/*=====================
 * Getter functions
 *====================*/

char * sinxos_text_get_text(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_text_t * label = (sinxos_text_t *)obj;
    return label->text;
}

sinxos_text_long_mode_t sinxos_text_get_long_mode(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_text_t * label = (sinxos_text_t *)obj;
    return label->long_mode;
}

void sinxos_text_get_letter_pos(const sinxos_obj_t * obj, uint32_t char_id, sinxos_point_t * pos)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(pos);

    sinxos_text_t * label = (sinxos_text_t *)obj;
    const char * txt = sinxos_text_get_text(obj);
    const sinxos_text_align_t align = sinxos_obj_calculate_style_text_align(obj, SINXOS_PART_MAIN, txt);

    if(txt[0] == '\0') {
        pos->y = 0;
        switch(align) {
            case SINXOS_TEXT_ALIGN_LEFT:
                pos->x = 0;
                break;
            case SINXOS_TEXT_ALIGN_RIGHT:
                pos->x = sinxos_obj_get_content_width(obj);
                break;
            case SINXOS_TEXT_ALIGN_CENTER:
                pos->x = sinxos_obj_get_content_width(obj) / 2;
                break;
            default:
                break;
        }
        return;
    }

    sinxos_text_flag_t flag = get_label_flags(label);
    if(sinxos_obj_get_style_width(obj, SINXOS_PART_MAIN) == SINXOS_SIZE_CONTENT && !obj->w_layout) flag |= SINXOS_TEXT_FLAG_FIT;

    const uint32_t byte_id = _sinxos_text_encoded_get_byte_id(txt, char_id);
    /*Search the line of the index letter*/
    const int32_t line_space = sinxos_obj_get_style_text_line_space(obj, SINXOS_PART_MAIN);
    const int32_t letter_space = sinxos_obj_get_style_text_letter_space(obj, SINXOS_PART_MAIN);

    const sinxos_font_t * font = sinxos_obj_get_style_text_font(obj, SINXOS_PART_MAIN);
    const int32_t letter_height = sinxos_font_get_line_height(font);

    sinxos_area_t txt_coords;
    sinxos_obj_get_content_coords(obj, &txt_coords);
    const int32_t max_w = sinxos_area_get_width(&txt_coords);

    int32_t y = 0;
    uint32_t line_start = 0;
    uint32_t new_line_start = 0;
    while(txt[new_line_start] != '\0') {
        new_line_start += _sinxos_text_get_next_line(&txt[line_start], font, letter_space, max_w, NULL, flag);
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
    sinxos_base_dir_t base_dir = sinxos_obj_get_style_base_dir(obj, SINXOS_PART_MAIN);
    if(base_dir == SINXOS_BASE_DIR_AUTO) base_dir = _sinxos_bidi_detect_base_dir(txt);

    char * mutable_bidi_txt = NULL;
    /*Handle Bidi*/
    if(new_line_start == byte_id) {
        visual_byte_pos = base_dir == SINXOS_BASE_DIR_RTL ? 0 : byte_id - line_start;
        bidi_txt = &txt[line_start];
    }
    else {
        uint32_t line_char_id = _sinxos_text_encoded_get_char_id(&txt[line_start], byte_id - line_start);

        bool is_rtl;
        uint32_t visual_char_pos = _sinxos_bidi_get_visual_pos(&txt[line_start], &mutable_bidi_txt, new_line_start - line_start, base_dir, line_char_id, &is_rtl);
        bidi_txt = mutable_bidi_txt;
        if(is_rtl) visual_char_pos++;

        visual_byte_pos = _sinxos_text_encoded_get_byte_id(bidi_txt, visual_char_pos);
    }
#else
    bidi_txt = &txt[line_start];
    visual_byte_pos = byte_id - line_start;
#endif

    /*Calculate the x coordinate*/
    int32_t x = sinxos_text_get_width(bidi_txt, visual_byte_pos, font, letter_space);
    if(char_id != line_start) x += letter_space;

    uint32_t length = new_line_start - line_start;
    calculate_x_coordinate(&x, align, bidi_txt, length, font, letter_space, &txt_coords);
    pos->x = x;
    pos->y = y;

#ifdef CONFIG_USE_BIDI
    if(mutable_bidi_txt) free(mutable_bidi_txt);
#endif
}

uint32_t sinxos_text_get_letter_on(const sinxos_obj_t * obj, sinxos_point_t * pos_in, bool bidi)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(pos_in);
    sinxos_text_t * label = (sinxos_text_t *)obj;

    sinxos_point_t pos;
    pos.x = pos_in->x - sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN);
    pos.y = pos_in->y - sinxos_obj_get_style_pad_top(obj, SINXOS_PART_MAIN);

    sinxos_area_t txt_coords;
    sinxos_obj_get_content_coords(obj, &txt_coords);
    const char * txt         = sinxos_text_get_text(obj);
    uint32_t line_start      = 0;
    uint32_t new_line_start  = 0;
    int32_t max_w         = sinxos_area_get_width(&txt_coords);
    const sinxos_font_t * font   = sinxos_obj_get_style_text_font(obj, SINXOS_PART_MAIN);
    const int32_t line_space = sinxos_obj_get_style_text_line_space(obj, SINXOS_PART_MAIN);
    const int32_t letter_space = sinxos_obj_get_style_text_letter_space(obj, SINXOS_PART_MAIN);
    const int32_t letter_height = sinxos_font_get_line_height(font);
    int32_t y = 0;

    sinxos_text_flag_t flag = get_label_flags(label);
    if(sinxos_obj_get_style_width(obj, SINXOS_PART_MAIN) == SINXOS_SIZE_CONTENT && !obj->w_layout) flag |= SINXOS_TEXT_FLAG_FIT;

    /*Search the line of the index letter*/;
    while(txt[line_start] != '\0') {
        new_line_start += _sinxos_text_get_next_line(&txt[line_start], font, letter_space, max_w, NULL, flag);

        if(pos.y <= y + letter_height) {
            /*The line is found (stored in 'line_start')*/
            /*Include the NULL terminator in the last line*/
            uint32_t tmp = new_line_start;
            uint32_t letter;
            letter = _sinxos_text_encoded_prev(txt, &tmp);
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
        _sinxos_bidi_process_paragraph(txt + line_start, bidi_txt, txt_len, sinxos_obj_get_style_base_dir(obj, SINXOS_PART_MAIN), NULL, 0);
    }
    else
#endif
    {
        bidi_txt = (char *)txt + line_start;
    }

    /*Calculate the x coordinate*/
    int32_t x = 0;
    const sinxos_text_align_t align = sinxos_obj_calculate_style_text_align(obj, SINXOS_PART_MAIN, label->text);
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
            _sinxos_text_encoded_letter_next_2(bidi_txt, &letter, &letter_next, &i);

            int32_t gw = sinxos_font_get_glyph_width(font, letter, letter_next);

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
        uint32_t cid = _sinxos_text_encoded_get_char_id(bidi_txt, i);
        if(txt[line_start + i] == '\0') {
            logical_pos = i;
        }
        else {
            bool is_rtl;
            logical_pos = _sinxos_bidi_get_logical_pos(&txt[line_start], NULL, txt_len, sinxos_obj_get_style_base_dir(obj, SINXOS_PART_MAIN), cid, &is_rtl);
            if(is_rtl) logical_pos++;
        }
        free(bidi_txt);
    }
    else
#endif
    {
        logical_pos = _sinxos_text_encoded_get_char_id(bidi_txt, i);
    }

    return  logical_pos + _sinxos_text_encoded_get_char_id(txt, line_start);
}

bool sinxos_text_is_char_under_pos(const sinxos_obj_t * obj, sinxos_point_t * pos)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(pos);

    sinxos_area_t txt_coords;
    sinxos_obj_get_content_coords(obj, &txt_coords);
    const char * txt         = sinxos_text_get_text(obj);
    sinxos_text_t * label     = (sinxos_text_t *)obj;
    uint32_t line_start      = 0;
    uint32_t new_line_start  = 0;
    const int32_t max_w         = sinxos_area_get_width(&txt_coords);
    const sinxos_font_t * font   = sinxos_obj_get_style_text_font(obj, SINXOS_PART_MAIN);
    const int32_t line_space = sinxos_obj_get_style_text_line_space(obj, SINXOS_PART_MAIN);
    const int32_t letter_space = sinxos_obj_get_style_text_letter_space(obj, SINXOS_PART_MAIN);
    const int32_t letter_height    = sinxos_font_get_line_height(font);

    sinxos_text_flag_t flag = get_label_flags(label);
    if(sinxos_obj_get_style_width(obj, SINXOS_PART_MAIN) == SINXOS_SIZE_CONTENT && !obj->w_layout) flag |= SINXOS_TEXT_FLAG_FIT;

    /*Search the line of the index letter*/
    int32_t y = 0;
    while(txt[line_start] != '\0') {
        new_line_start += _sinxos_text_get_next_line(&txt[line_start], font, letter_space, max_w, NULL, flag);

        if(pos->y <= y + letter_height) break; /*The line is found (stored in 'line_start')*/
        y += letter_height + line_space;

        line_start = new_line_start;
    }

    /*Calculate the x coordinate*/
    const sinxos_text_align_t align = sinxos_obj_calculate_style_text_align(obj, SINXOS_PART_MAIN, label->text);

    int32_t x = 0;
    if(align == SINXOS_TEXT_ALIGN_CENTER) {
        const int32_t line_w = sinxos_text_get_width(&txt[line_start], new_line_start - line_start, font, letter_space);
        x += sinxos_area_get_width(&txt_coords) / 2 - line_w / 2;
    }
    else if(align == SINXOS_TEXT_ALIGN_RIGHT) {
        const int32_t line_w = sinxos_text_get_width(&txt[line_start], new_line_start - line_start, font, letter_space);
        x += sinxos_area_get_width(&txt_coords) - line_w;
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
            _sinxos_text_encoded_letter_next_2(txt, &letter, &letter_next, &i);

            last_x = x;
            x += sinxos_font_get_glyph_width(font, letter, letter_next);
            if(pos->x < x) {
                i = i_current;
                break;
            }
            x += letter_space;
            i_current = i;
        }
    }

    const int32_t max_diff = sinxos_font_get_glyph_width(font, letter, letter_next) + letter_space + 1;
    return (pos->x >= (last_x - letter_space) && pos->x <= (last_x + max_diff));
}

uint32_t sinxos_text_get_text_selection_start(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

#if CONFIG_LABEL_TEXT_SELECTION
    sinxos_text_t * label = (sinxos_text_t *)obj;
    return label->sel_start;
#else
    return CONFIG_LABEL_TEXT_SELECTION_OFF;
#endif
}

uint32_t sinxos_text_get_text_selection_end(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

#if CONFIG_LABEL_TEXT_SELECTION
    sinxos_text_t * label = (sinxos_text_t *)obj;
    return label->sel_end;
#else
    return CONFIG_LABEL_TEXT_SELECTION_OFF;
#endif
}

/*=====================
 * Other functions
 *====================*/

void sinxos_text_ins_text(sinxos_obj_t * obj, uint32_t pos, const char * txt)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(txt);

    sinxos_text_t * label = (sinxos_text_t *)obj;

    /*Can not append to static text*/
    if(label->static_txt != 0) return;

    sinxos_obj_invalidate(obj);

    /*Allocate space for the new text*/
    size_t old_len = strlen(label->text);
    size_t ins_len = strlen(txt);
    size_t new_len = ins_len + old_len;
    label->text        = realloc(label->text, new_len + 1);
    assert(label->text);
    if(label->text == NULL) return;

    if(pos == SINXOS_LABEL_POS_LAST) {
        pos = _sinxos_text_get_encoded_length(label->text);
    }

    _sinxos_text_ins(label->text, pos, txt);
    sinxos_text_set_text(obj, NULL);
}

void sinxos_text_cut_text(sinxos_obj_t * obj, uint32_t pos, uint32_t cnt)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_text_t * label = (sinxos_text_t *)obj;

    /*Can not append to static text*/
    if(label->static_txt) return;

    sinxos_obj_invalidate(obj);

    char * label_txt = sinxos_text_get_text(obj);
    /*Delete the characters*/
    _sinxos_text_cut(label_txt, pos, cnt);

    /*Refresh the label*/
    sinxos_label_refr_text(obj);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_text_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_text_t * label = (sinxos_text_t *)obj;

    label->text       = NULL;
    label->static_txt = 0;
    label->dot_end    = SINXOS_LABEL_DOT_END_INV;
    label->long_mode  = SINXOS_LABEL_LONG_WRAP;
    sinxos_point_set(&label->offset, 0, 0);

#if CONFIG_LABEL_LONG_TXT_HINT
    label->hint.line_start = -1;
    label->hint.coord_y    = 0;
    label->hint.y          = 0;
#endif

#if CONFIG_LABEL_TEXT_SELECTION
    label->sel_start = SINXOS_DRAW_LABEL_NO_TXT_SEL;
    label->sel_end   = SINXOS_DRAW_LABEL_NO_TXT_SEL;
#endif
    label->dot.tmp_ptr   = NULL;
    label->dot_tmp_alloc = 0;

    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_CLICKABLE);
    sinxos_text_set_long_mode(obj, SINXOS_LABEL_LONG_WRAP);
    sinxos_text_set_text(obj, SINXOS_LABEL_DEFAULT_TEXT);

    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void sinxos_text_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_text_t * label = (sinxos_text_t *)obj;

    sinxos_label_dot_tmp_free(obj);
    if(!label->static_txt) free(label->text);
    label->text = NULL;
}

static void sinxos_text_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    /*Call the ancestor's event handler*/
    const bool res = sinxos_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    const sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);

    if((code == GUI_EVENT_STYLE_CHANGED) || (code == GUI_EVENT_SIZE_CHANGED)) {
        /*Revert dots for proper refresh*/
        sinxos_label_revert_dots(obj);
        sinxos_label_refr_text(obj);
    }
    else if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {
        /* Italic or other non-typical letters can be drawn of out of the object.
         * It happens if box_w + ofs_x > adw_w in the glyph.
         * To avoid this add some extra draw area.
         * font_h / 4 is an empirical value. */
        const sinxos_font_t * font = sinxos_obj_get_style_text_font(obj, SINXOS_PART_MAIN);
        const int32_t font_h = sinxos_font_get_line_height(font);
        sinxos_event_set_ext_draw_size(e, font_h / 4);
    }
    else if(code == GUI_EVENT_GET_SELF_SIZE) {
        sinxos_text_t * label = (sinxos_text_t *)obj;
        if(label->invalid_size_cache) {
            const sinxos_font_t * font = sinxos_obj_get_style_text_font(obj, SINXOS_PART_MAIN);
            int32_t letter_space = sinxos_obj_get_style_text_letter_space(obj, SINXOS_PART_MAIN);
            int32_t line_space = sinxos_obj_get_style_text_line_space(obj, SINXOS_PART_MAIN);
            sinxos_text_flag_t flag = SINXOS_TEXT_FLAG_NONE;
            if(label->expand != 0) flag |= SINXOS_TEXT_FLAG_EXPAND;

            int32_t w = sinxos_obj_get_content_width(obj);
            if(sinxos_obj_get_style_width(obj, SINXOS_PART_MAIN) == SINXOS_SIZE_CONTENT && !obj->w_layout) w = SINXOS_COORD_MAX;
            else w = sinxos_obj_get_content_width(obj);

            sinxos_text_get_size(&label->size_cache, label->text, font, letter_space, line_space, w, flag);
            label->invalid_size_cache = false;
        }

        sinxos_point_t * self_size = sinxos_event_get_param(e);
        self_size->x = MAX2(self_size->x, label->size_cache.x);
        self_size->y = MAX2(self_size->y, label->size_cache.y);
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        draw_main(e);
    }
}

static void draw_main(sinxos_event_t * e)
{
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_text_t * label = (sinxos_text_t *)obj;
    sinxos_layer_t * layer = sinxos_event_get_layer(e);

    sinxos_area_t txt_coords;
    sinxos_obj_get_content_coords(obj, &txt_coords);

    sinxos_text_flag_t flag = SINXOS_TEXT_FLAG_NONE;
    if(label->expand != 0) flag |= SINXOS_TEXT_FLAG_EXPAND;
    if(sinxos_obj_get_style_width(obj, SINXOS_PART_MAIN) == SINXOS_SIZE_CONTENT && !obj->w_layout) flag |= SINXOS_TEXT_FLAG_FIT;

    sinxos_draw_label_dsc_t label_draw_dsc;
    sinxos_draw_label_dsc_init(&label_draw_dsc);
    label_draw_dsc.text = label->text;
    label_draw_dsc.ofs_x = label->offset.x;
    label_draw_dsc.ofs_y = label->offset.y;
#if CONFIG_LABEL_LONG_TXT_HINT
    if(label->long_mode != SINXOS_LABEL_LONG_SCROLL_CIRCULAR && sinxos_area_get_height(&txt_coords) >= SINXOS_LABEL_HINT_HEIGHT_LIMIT) {
        label_draw_dsc.hint = &label->hint;
    }
#endif

    label_draw_dsc.flag = flag;
    sinxos_obj_init_draw_label_dsc(obj, SINXOS_PART_MAIN, &label_draw_dsc);
    sinxos_bidi_calculate_align(&label_draw_dsc.align, &label_draw_dsc.bidi_dir, label->text);

    label_draw_dsc.sel_start = sinxos_text_get_text_selection_start(obj);
    label_draw_dsc.sel_end = sinxos_text_get_text_selection_end(obj);
    if(label_draw_dsc.sel_start != SINXOS_DRAW_LABEL_NO_TXT_SEL && label_draw_dsc.sel_end != SINXOS_DRAW_LABEL_NO_TXT_SEL) {
        label_draw_dsc.sel_color = sinxos_obj_get_style_text_color_filtered(obj, SINXOS_PART_SELECTED);
        label_draw_dsc.sel_bg_color = sinxos_obj_get_style_bg_color(obj, SINXOS_PART_SELECTED);
    }

    /* In SCROLL and SCROLL_CIRCULAR mode the CENTER and RIGHT are pointless, so remove them.
     * (In addition, they will create misalignment in this situation)*/
    if((label->long_mode == SINXOS_LABEL_LONG_SCROLL || label->long_mode == SINXOS_LABEL_LONG_SCROLL_CIRCULAR) &&
       (label_draw_dsc.align == SINXOS_TEXT_ALIGN_CENTER || label_draw_dsc.align == SINXOS_TEXT_ALIGN_RIGHT)) {
        sinxos_point_t size;
        sinxos_text_get_size(&size, label->text, label_draw_dsc.font, label_draw_dsc.letter_space, label_draw_dsc.line_space,
                         SINXOS_COORD_MAX, flag);
        if(size.x > sinxos_area_get_width(&txt_coords)) {
            label_draw_dsc.align = SINXOS_TEXT_ALIGN_LEFT;
        }
    }

    sinxos_area_t txt_clip;
    bool is_common = _sinxos_area_intersect(&txt_clip, &txt_coords, &layer->_clip_area);
    if(!is_common) {
        return;
    }

    if(label->long_mode == SINXOS_LABEL_LONG_WRAP) {
        int32_t s = sinxos_obj_get_scroll_top(obj);
        sinxos_area_move(&txt_coords, 0, -s);
        txt_coords.y2 = obj->coords.y2;
    }
    if(label->long_mode == SINXOS_LABEL_LONG_SCROLL || label->long_mode == SINXOS_LABEL_LONG_SCROLL_CIRCULAR) {
        const sinxos_area_t clip_area_ori = layer->_clip_area;
        layer->_clip_area = txt_clip;
        sinxos_draw_label(layer, &label_draw_dsc, &txt_coords);
        layer->_clip_area = clip_area_ori;
    }
    else {
        sinxos_draw_label(layer, &label_draw_dsc, &txt_coords);
    }

    sinxos_area_t clip_area_ori = layer->_clip_area;
    layer->_clip_area = txt_clip;

    if(label->long_mode == SINXOS_LABEL_LONG_SCROLL_CIRCULAR) {
        sinxos_point_t size;
        sinxos_text_get_size(&size, label->text, label_draw_dsc.font, label_draw_dsc.letter_space, label_draw_dsc.line_space,
                         SINXOS_COORD_MAX, flag);

        /*Draw the text again on label to the original to make a circular effect */
        if(size.x > sinxos_area_get_width(&txt_coords)) {
            label_draw_dsc.ofs_x = label->offset.x + size.x +
                                   sinxos_font_get_glyph_width(label_draw_dsc.font, ' ', ' ') * CONFIG_LABEL_WAIT_CHAR_COUNT;
            label_draw_dsc.ofs_y = label->offset.y;

            sinxos_draw_label(layer, &label_draw_dsc, &txt_coords);
        }

        /*Draw the text again below the original to make a circular effect */
        if(size.y > sinxos_area_get_height(&txt_coords)) {
            label_draw_dsc.ofs_x = label->offset.x;
            label_draw_dsc.ofs_y = label->offset.y + size.y + sinxos_font_get_line_height(label_draw_dsc.font);

            sinxos_draw_label(layer, &label_draw_dsc, &txt_coords);
        }
    }

    layer->_clip_area = clip_area_ori;
}

static void overwrite_anim_property(sinxos_anim_t * dest, const sinxos_anim_t * src, sinxos_text_long_mode_t mode)
{
    switch(mode) {
        case SINXOS_LABEL_LONG_SCROLL:
            /** If the dest animation is already running, overwrite is not allowed */
            if(dest->act_time <= 0)
                dest->act_time = src->act_time;
            dest->repeat_cnt = src->repeat_cnt;
            dest->repeat_delay = src->repeat_delay;
            dest->completed_cb = src->completed_cb;
            dest->playback_delay = src->playback_delay;
            break;
        case SINXOS_LABEL_LONG_SCROLL_CIRCULAR:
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
static void sinxos_label_refr_text(sinxos_obj_t * obj)
{
    sinxos_text_t * label = (sinxos_text_t *)obj;
    if(label->text == NULL) return;
#if CONFIG_LABEL_LONG_TXT_HINT
    label->hint.line_start = -1; /*The hint is invalid if the text changes*/
#endif
    label->invalid_size_cache = true;

    sinxos_area_t txt_coords;
    sinxos_obj_get_content_coords(obj, &txt_coords);
    int32_t max_w         = sinxos_area_get_width(&txt_coords);
    const sinxos_font_t * font   = sinxos_obj_get_style_text_font(obj, SINXOS_PART_MAIN);
    int32_t line_space = sinxos_obj_get_style_text_line_space(obj, SINXOS_PART_MAIN);
    int32_t letter_space = sinxos_obj_get_style_text_letter_space(obj, SINXOS_PART_MAIN);

    /*Calc. the height and longest line*/
    sinxos_point_t size;
    sinxos_text_flag_t flag = SINXOS_TEXT_FLAG_NONE;
    if(label->expand != 0) flag |= SINXOS_TEXT_FLAG_EXPAND;
    if(sinxos_obj_get_style_width(obj, SINXOS_PART_MAIN) == SINXOS_SIZE_CONTENT && !obj->w_layout) flag |= SINXOS_TEXT_FLAG_FIT;

    sinxos_text_get_size(&size, label->text, font, letter_space, line_space, max_w, flag);

    sinxos_obj_refresh_self_size(obj);

    /*In scroll mode start an offset animation*/
    if(label->long_mode == SINXOS_LABEL_LONG_SCROLL) {
        const sinxos_anim_t * anim_template = sinxos_obj_get_style_anim(obj, SINXOS_PART_MAIN);
        uint32_t anim_time = sinxos_obj_get_style_anim_duration(obj, SINXOS_PART_MAIN);
        if(anim_time == 0) anim_time = SINXOS_LABEL_DEF_SCROLL_SPEED;
        sinxos_anim_t a;
        sinxos_anim_init(&a);
        sinxos_anim_set_var(&a, obj);
        sinxos_anim_set_repeat_count(&a, CONFIG_ANIM_REPEAT_INFINITE);
        sinxos_anim_set_playback_delay(&a, SINXOS_LABEL_SCROLL_DELAY);
        sinxos_anim_set_repeat_delay(&a, a.playback_delay);

        bool hor_anim = false;
        if(size.x > sinxos_area_get_width(&txt_coords)) {
            int32_t start = 0;
            int32_t end = 0;

#ifdef CONFIG_USE_BIDI
            sinxos_base_dir_t base_dir = sinxos_obj_get_style_base_dir(obj, SINXOS_PART_MAIN);

            if(base_dir == SINXOS_BASE_DIR_AUTO)
                base_dir = _sinxos_bidi_detect_base_dir(label->text);

            if(base_dir == SINXOS_BASE_DIR_RTL) {
                start = sinxos_area_get_width(&txt_coords) - size.x;
                end = 0;
            }
            else {
                start = 0;
                end = sinxos_area_get_width(&txt_coords) - size.x;
            }
#else
            end = sinxos_area_get_width(&txt_coords) - size.x;
#endif

            sinxos_anim_set_values(&a, start, end);
            sinxos_anim_set_exec_cb(&a, set_ofs_x_anim);

            sinxos_anim_t * anim_cur = sinxos_anim_get(obj, set_ofs_x_anim);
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

            sinxos_anim_set_duration(&a, anim_time);
            sinxos_anim_set_playback_duration(&a, a.duration);

            /*If a template animation exists, overwrite some property*/
            if(anim_template)
                overwrite_anim_property(&a, anim_template, label->long_mode);
            sinxos_anim_start(&a);
            hor_anim = true;
        }
        else {
            /*Delete the offset animation if not required*/
            sinxos_anim_delete(obj, set_ofs_x_anim);
            label->offset.x = 0;
        }

        if(size.y > sinxos_area_get_height(&txt_coords) && hor_anim == false) {
            sinxos_anim_set_values(&a, 0, sinxos_area_get_height(&txt_coords) - size.y - (sinxos_font_get_line_height(font)));
            sinxos_anim_set_exec_cb(&a, set_ofs_y_anim);

            sinxos_anim_t * anim_cur = sinxos_anim_get(obj, set_ofs_y_anim);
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

            sinxos_anim_set_duration(&a, anim_time);
            sinxos_anim_set_playback_duration(&a, a.duration);

            /*If a template animation exists, overwrite some property*/
            if(anim_template)
                overwrite_anim_property(&a, anim_template, label->long_mode);
            sinxos_anim_start(&a);
        }
        else {
            /*Delete the offset animation if not required*/
            sinxos_anim_delete(obj, set_ofs_y_anim);
            label->offset.y = 0;
        }
    }
    /*In roll inf. mode keep the size but start offset animations*/
    else if(label->long_mode == SINXOS_LABEL_LONG_SCROLL_CIRCULAR) {
        const sinxos_anim_t * anim_template = sinxos_obj_get_style_anim(obj, SINXOS_PART_MAIN);
        uint32_t anim_time = sinxos_obj_get_style_anim_duration(obj, SINXOS_PART_MAIN);
        if(anim_time == 0) anim_time = SINXOS_LABEL_DEF_SCROLL_SPEED;
        sinxos_anim_t a;
        sinxos_anim_init(&a);
        sinxos_anim_set_var(&a, obj);
        sinxos_anim_set_repeat_count(&a, CONFIG_ANIM_REPEAT_INFINITE);

        bool hor_anim = false;
        if(size.x > sinxos_area_get_width(&txt_coords)) {
#ifdef CONFIG_USE_BIDI
            int32_t start, end;
            sinxos_base_dir_t base_dir = sinxos_obj_get_style_base_dir(obj, SINXOS_PART_MAIN);

            if(base_dir == SINXOS_BASE_DIR_AUTO)
                base_dir = _sinxos_bidi_detect_base_dir(label->text);

            if(base_dir == SINXOS_BASE_DIR_RTL) {
                start = -size.x - sinxos_font_get_glyph_width(font, ' ', ' ') * CONFIG_LABEL_WAIT_CHAR_COUNT;
                end = 0;
            }
            else {
                start = 0;
                end = -size.x - sinxos_font_get_glyph_width(font, ' ', ' ') * CONFIG_LABEL_WAIT_CHAR_COUNT;
            }

            sinxos_anim_set_values(&a, start, end);
#else
            sinxos_anim_set_values(&a, 0, -size.x - sinxos_font_get_glyph_width(font, ' ', ' ') * CONFIG_LABEL_WAIT_CHAR_COUNT);
#endif
            sinxos_anim_set_exec_cb(&a, set_ofs_x_anim);
            sinxos_anim_set_duration(&a, anim_time);

            sinxos_anim_t * anim_cur = sinxos_anim_get(obj, set_ofs_x_anim);
            int32_t act_time = anim_cur ? anim_cur->act_time : 0;

            /*If a template animation exists, overwrite some property*/
            if(anim_template) {
                overwrite_anim_property(&a, anim_template, label->long_mode);
            }
            else if(act_time < a.duration) {
                a.act_time = act_time;      /*To keep the old position when the label text is updated mid-scrolling*/
                a.early_apply = 0;
            }

            sinxos_anim_start(&a);
            hor_anim = true;
        }
        else {
            /*Delete the offset animation if not required*/
            sinxos_anim_delete(obj, set_ofs_x_anim);
            label->offset.x = 0;
        }

        if(size.y > sinxos_area_get_height(&txt_coords) && hor_anim == false) {
            sinxos_anim_set_values(&a, 0, -size.y - (sinxos_font_get_line_height(font)));
            sinxos_anim_set_exec_cb(&a, set_ofs_y_anim);
            sinxos_anim_set_duration(&a, anim_time);

            sinxos_anim_t * anim_cur = sinxos_anim_get(obj, set_ofs_y_anim);
            int32_t act_time = anim_cur ? anim_cur->act_time : 0;

            /*If a template animation exists, overwrite some property*/
            if(anim_template) {
                overwrite_anim_property(&a, anim_template, label->long_mode);
            }
            else if(act_time < a.duration) {
                a.act_time = act_time;      /*To keep the old position when the label text is updated mid-scrolling*/
                a.early_apply = 0;
            }

            sinxos_anim_start(&a);
        }
        else {
            /*Delete the offset animation if not required*/
            sinxos_anim_delete(obj, set_ofs_y_anim);
            label->offset.y = 0;
        }
    }
    else if(label->long_mode == SINXOS_LABEL_LONG_DOT) {
        if(size.y <= sinxos_area_get_height(&txt_coords)) { /*No dots are required, the text is short enough*/
            label->dot_end = SINXOS_LABEL_DOT_END_INV;
        }
        else if(size.y <= sinxos_font_get_line_height(font)) { /*No dots are required for one-line texts*/
            label->dot_end = SINXOS_LABEL_DOT_END_INV;
        }
        else if(_sinxos_text_get_encoded_length(label->text) <= SINXOS_LABEL_DOT_NUM) {   /*Don't turn to dots all the characters*/
            label->dot_end = SINXOS_LABEL_DOT_END_INV;
        }
        else {
            sinxos_point_t p;
            int32_t y_overed;
            p.x = sinxos_area_get_width(&txt_coords) -
                  (sinxos_font_get_glyph_width(font, '.', '.') + letter_space) *
                  SINXOS_LABEL_DOT_NUM; /*Shrink with dots*/
            p.y = sinxos_area_get_height(&txt_coords);
            y_overed = p.y %
                       (sinxos_font_get_line_height(font) + line_space); /*Round down to the last line*/
            if(y_overed >= sinxos_font_get_line_height(font)) {
                p.y -= y_overed;
                p.y += sinxos_font_get_line_height(font);
            }
            else {
                p.y -= y_overed;
                p.y -= line_space;
            }

            uint32_t letter_id = sinxos_text_get_letter_on(obj, &p, false);

            /*Be sure there is space for the dots*/
            size_t txt_len = strlen(label->text);
            uint32_t byte_id     = _sinxos_text_encoded_get_byte_id(label->text, letter_id);
            while(byte_id + SINXOS_LABEL_DOT_NUM > txt_len) {
                _sinxos_text_encoded_prev(label->text, &byte_id);
                letter_id--;
            }

            /*Save letters under the dots and replace them with dots*/
            uint32_t byte_id_ori = byte_id;
            uint32_t i;
            uint8_t len = 0;
            for(i = 0; i <= SINXOS_LABEL_DOT_NUM; i++) {
                len += _sinxos_text_encoded_size(&label->text[byte_id]);
                _sinxos_text_encoded_next(label->text, &byte_id);
                if(len > SINXOS_LABEL_DOT_NUM || byte_id > txt_len) {
                    break;
                }
            }

            if(sinxos_label_set_dot_tmp(obj, &label->text[byte_id_ori], len)) {
                for(i = 0; i < SINXOS_LABEL_DOT_NUM; i++) {
                    label->text[byte_id_ori + i] = '.';
                }
                label->text[byte_id_ori + SINXOS_LABEL_DOT_NUM] = '\0';
                label->dot_end                              = letter_id + SINXOS_LABEL_DOT_NUM;
            }
        }
    }
    else if(label->long_mode == SINXOS_LABEL_LONG_CLIP) {
        /*Do nothing*/
    }

    sinxos_obj_invalidate(obj);
}

static void sinxos_label_revert_dots(sinxos_obj_t * obj)
{
    sinxos_text_t * label = (sinxos_text_t *)obj;

    if(label->long_mode != SINXOS_LABEL_LONG_DOT) return;
    if(label->dot_end == SINXOS_LABEL_DOT_END_INV) return;

    const uint32_t letter_i = label->dot_end - SINXOS_LABEL_DOT_NUM;
    const uint32_t byte_i = _sinxos_text_encoded_get_byte_id(label->text, letter_i);

    /*Restore the characters*/
    uint8_t i = 0;
    char * dot_tmp = sinxos_label_get_dot_tmp(obj);
    while(label->text[byte_i + i] != '\0') {
        label->text[byte_i + i] = dot_tmp[i];
        i++;
    }
    label->text[byte_i + i] = dot_tmp[i];

    sinxos_label_dot_tmp_free(obj);

    label->dot_end = SINXOS_LABEL_DOT_END_INV;
}

/**
 * Store `len` characters from `data`. Allocates space if necessary.
 *
 * @param label pointer to label object
 * @param len Number of characters to store.
 * @return true on success.
 */
static bool sinxos_label_set_dot_tmp(sinxos_obj_t * obj, char * data, uint32_t len)
{

    sinxos_text_t * label = (sinxos_text_t *)obj;
    sinxos_label_dot_tmp_free(obj); /*Deallocate any existing space*/
    if(len > sizeof(char *)) {
        /*Memory needs to be allocated. Allocates an additional byte
         *for a NULL-terminator so it can be copied.*/
        label->dot.tmp_ptr = malloc(len + 1);
        if(label->dot.tmp_ptr == NULL) {
            SINXOS_LOG_ERROR("Failed to allocate memory for dot_tmp_ptr");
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
static char * sinxos_label_get_dot_tmp(sinxos_obj_t * obj)
{
    sinxos_text_t * label = (sinxos_text_t *)obj;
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
static void sinxos_label_dot_tmp_free(sinxos_obj_t * obj)
{
    sinxos_text_t * label = (sinxos_text_t *)obj;
    if(label->dot_tmp_alloc && label->dot.tmp_ptr) {
        free(label->dot.tmp_ptr);
    }
    label->dot_tmp_alloc = false;
    label->dot.tmp_ptr   = NULL;
}

static void set_ofs_x_anim(void * obj, int32_t v)
{
    sinxos_text_t * label = (sinxos_text_t *)obj;
    label->offset.x    = v;
    sinxos_obj_invalidate(obj);
}

static void set_ofs_y_anim(void * obj, int32_t v)
{
    sinxos_text_t * label = (sinxos_text_t *)obj;
    label->offset.y    = v;
    sinxos_obj_invalidate(obj);
}

static size_t get_text_length(const char * text)
{
    size_t len = 0;
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    len = _sinxos_text_ap_calc_bytes_count(text);
#else
    len = strlen(text) + 1;
#endif

    return len;
}

static void copy_text_to_label(sinxos_text_t * label, const char * text)
{
#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    _sinxos_text_ap_proc(text, label->text);
#else
    strcpy(label->text, text);
#endif
}

static sinxos_text_flag_t get_label_flags(sinxos_text_t * label)
{
    sinxos_text_flag_t flag = SINXOS_TEXT_FLAG_NONE;

    if(label->expand) flag |= SINXOS_TEXT_FLAG_EXPAND;

    return flag;
}

/* Function created because of this pattern be used in multiple functions */
static void calculate_x_coordinate(int32_t * x, const sinxos_text_align_t align, const char * txt, uint32_t length,
                                   const sinxos_font_t * font, int32_t letter_space, sinxos_area_t * txt_coords)
{
    if(align == SINXOS_TEXT_ALIGN_CENTER) {
        const int32_t line_w = sinxos_text_get_width(txt, length, font, letter_space);
        *x += sinxos_area_get_width(txt_coords) / 2 - line_w / 2;
    }
    else if(align == SINXOS_TEXT_ALIGN_RIGHT) {
        const int32_t line_w = sinxos_text_get_width(txt, length, font, letter_space);
        *x += sinxos_area_get_width(txt_coords) - line_w;
    }
    else {
        /* Nothing to do */
    }
}


/**
 * PUBLIC FUNCTIONS
 */

sinxos_obj_t* sinxos_text_create(sinxos_obj_t* parent, const char* text)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t* label = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(label);
    sinxos_text_set_text(label, text);
    return label;
}

void sinxos_text_set_color(sinxos_obj_t* obj, char* rgb)
{
    strlist* rgblist = strsplit(rgb, ",");

    sinxos_return_if_not(rgblist->size == 3);

    int r = str2int(rgblist->data[0]);
    int g = str2int(rgblist->data[1]);
    int b = str2int(rgblist->data[2]);

    sinxos_color_t color = sinxos_color_make(r, g, b);
    sinxos_obj_set_style_text_color(obj, color, 0);
}

void sinxos_text_set_font_size(sinxos_obj_t* obj, int fontsize)
{
    sinxos_font_t* font = sinxos_font_create(NULL, fontsize);
    sinxos_obj_set_style_text_font(obj, font, 0);
}

#endif /*SINXOS_USE_LABEL*/