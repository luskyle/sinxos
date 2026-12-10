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


#include "sinxos/gui/controls/ltd-textarea.h"
#include "sinxos/gui/controls/ltd-textarea-private.h"
#include "sinxos/gui/ltd-gui-global.h"
#include "sinxos/assert.h"


#ifdef CONFIG_USE_TEXTAREA

#define MY_CLASS &ltd_textarea_class
#define snippet_stack LTD_GLOBAL_DEFAULT()->span_snippet_stack


static void ltd_spangroup_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_spangroup_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_spangroup_event(const ltd_obj_class_t * class_p, ltd_event_t * e);
static void draw_main(ltd_event_t * e);
static void refresh_self_size(ltd_obj_t * obj);

static const ltd_font_t * ltd_span_get_style_text_font(ltd_obj_t * par, ltd_span_t * span);
static int32_t ltd_span_get_style_text_letter_space(ltd_obj_t * par, ltd_span_t * span);
static ltd_color_t ltd_span_get_style_text_color(ltd_obj_t * par, ltd_span_t * span);
static ltd_opa_t ltd_span_get_style_text_opa(ltd_obj_t * par, ltd_span_t * span);
static ltd_opa_t ltd_span_get_style_text_blend_mode(ltd_obj_t * par, ltd_span_t * span);
static int32_t ltd_span_get_style_text_decor(ltd_obj_t * par, ltd_span_t * span);

static inline void span_text_check(const char ** text);
static void ltd_draw_span(ltd_obj_t * obj, ltd_layer_t * layer);
static bool ltd_text_get_snippet(const char * txt, const ltd_font_t * font, int32_t letter_space,
                                int32_t max_width, ltd_text_flag_t flag, int32_t * use_width,
                                uint32_t * end_ofs);

static void ltd_snippet_clear(void);
static uint32_t ltd_get_snippet_count(void);
static void ltd_snippet_push(ltd_snippet_t * item);
static ltd_snippet_t * ltd_get_snippet(uint32_t index);
static int32_t convert_indent_pct(ltd_obj_t * spans, int32_t width);


static void ltd_span_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_span_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
// static void ltd_span_event(const ltd_obj_class_t * class_p, ltd_event_t * e);


const ltd_obj_class_t ltd_textarea_class  = {
    .base_class = &ltd_obj_class,
    .constructor_cb = ltd_spangroup_constructor,
    .destructor_cb = ltd_spangroup_destructor,
    .event_cb = ltd_spangroup_event,
    .instance_size = sizeof(ltd_textarea_t),
    .width_def = LTD_SIZE_CONTENT,
    .height_def = LTD_SIZE_CONTENT,
    .name = "textarea",
};

const ltd_obj_class_t ltd_span_class = {
    .base_class = &ltd_obj_class,
    .constructor_cb = ltd_span_constructor,
    .destructor_cb = ltd_span_destructor,
    .event_cb = ltd_spangroup_event,
    .instance_size = sizeof(ltd_span_t),
    .width_def = LTD_SIZE_CONTENT,
    .height_def = LTD_SIZE_CONTENT,
    .name = "span",
};


void ltd_span_stack_init(void)
{
    struct _snippet_stack * stack = snippet_stack = malloc(sizeof(struct _snippet_stack));
    assert(stack);
    if(!stack) {
        LTD_LOG_ERROR("malloc failed for snippet_stack");
    }
}

void ltd_span_stack_deinit(void)
{
    free(snippet_stack);
}

void ltd_textarea_delete_span(ltd_obj_t * obj, ltd_obj_t * span)
{
    if(obj == NULL || span == NULL) {
        return;
    }

    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;
    ltd_span_t * cur_span;
    LTD_LL_READ(&spans->child_ll, cur_span) {
        if(cur_span == (ltd_span_t*)span) {
            ltd_ll_remove(&spans->child_ll, cur_span);
            if(cur_span->txt && cur_span->static_flag == 0) {
                free(cur_span->txt);
                cur_span->txt = NULL;
            }
            ltd_style_reset(&cur_span->style);
            free(cur_span);
            cur_span = NULL;
            break;
        }
    }

    refresh_self_size(obj);
}

/*=====================
 * Setter functions
 *====================*/

void ltd_span_set_text_static(ltd_obj_t * obj, const char * text)
{
    if(obj == NULL || text == NULL) {
        return;
    }

    ltd_span_t* span = (ltd_span_t*)obj;

    if(span->txt && span->static_flag == 0) {
        free(span->txt);
        span->txt = NULL;
    }
    span->static_flag = 1;
    span->txt = (char *)text;

    refresh_self_size(span->spangroup);
}

void ltd_textarea_set_align(ltd_obj_t * obj, ltd_text_align_t align)
{
    ltd_obj_set_style_text_align(obj, align, LTD_PART_MAIN);
}

void ltd_textarea_set_overflow(ltd_obj_t * obj, ltd_span_overflow_t overflow)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;
    if(spans->overflow == overflow) return;
    if(overflow >= _LTD_SPAN_OVERFLOW_LAST) return;
    spans->overflow = overflow;
    ltd_obj_invalidate(obj);
}

void ltd_textarea_set_mode(ltd_obj_t * obj, ltd_span_mode_t mode)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;

    if(mode >= _LTD_SPAN_MODE_LAST) return;

    spans->mode = mode;
    ltd_textarea_refr_mode(obj);
}

void ltd_textarea_set_max_lines(ltd_obj_t * obj, int32_t lines)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;
    spans->lines = lines;
    ltd_textarea_refr_mode(obj);
}

/*=====================
 * Getter functions
 *====================*/

ltd_obj_t * ltd_textarea_get_child(const ltd_obj_t * obj, int32_t id)
{
    if(obj == NULL) {
        return NULL;
    }

    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;
    ltd_ll_t * linked_list = &spans->child_ll;

    bool traverse_forwards = (id >= 0);
    int32_t cur_idx = 0;
    ltd_ll_node_t * cur_node = linked_list->head;

    /*If using a negative index, start from the tail and use cur -1 to indicate the end*/
    if(!traverse_forwards) {
        cur_idx = -1;
        cur_node = linked_list->tail;
    }

    while(cur_node != NULL) {
        if(cur_idx == id) {
            return (ltd_obj_t*)(ltd_span_t *) cur_node;
        }
        if(traverse_forwards) {
            cur_node = (ltd_ll_node_t *) ltd_ll_get_next(linked_list, cur_node);
            cur_idx++;
        }
        else {
            cur_node = (ltd_ll_node_t *) ltd_ll_get_prev(linked_list, cur_node);
            cur_idx--;
        }
    }

    return NULL;
}

uint32_t ltd_textarea_get_span_count(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    if(obj == NULL) {
        return 0;
    }

    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;
    return ltd_ll_get_len(&(spans->child_ll));
}

ltd_text_align_t ltd_textarea_get_align(ltd_obj_t * obj)
{
    return ltd_obj_get_style_text_align(obj, LTD_PART_MAIN);
}

ltd_span_overflow_t ltd_textarea_get_overflow(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;
    return spans->overflow;
}

int32_t ltd_textarea_get_indent(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;
    return spans->indent;
}

ltd_span_mode_t ltd_textarea_get_mode(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;
    return spans->mode;
}

int32_t ltd_textarea_get_max_lines(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;
    return spans->lines;
}

void ltd_textarea_refr_mode(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;

    if(spans->mode == LTD_SPAN_MODE_EXPAND) {
        ltd_obj_set_width(obj, LTD_SIZE_CONTENT);
        ltd_obj_set_height(obj, LTD_SIZE_CONTENT);
    }
    else if(spans->mode == LTD_SPAN_MODE_BREAK) {
        if(ltd_obj_get_style_width(obj, LTD_PART_MAIN) == LTD_SIZE_CONTENT) {
            ltd_obj_set_width(obj, 100);
        }
        ltd_obj_set_height(obj, LTD_SIZE_CONTENT);
    }
    else if(spans->mode == LTD_SPAN_MODE_FIXED) {
        /* use this mode, The user needs to set the size. */
        /* This is just to prevent an infinite loop. */
        if(ltd_obj_get_style_width(obj, LTD_PART_MAIN) == LTD_SIZE_CONTENT) {
            ltd_obj_set_width(obj, 100);
        }
        if(ltd_obj_get_style_height(obj, LTD_PART_MAIN) == LTD_SIZE_CONTENT) {
            int32_t width = ltd_obj_get_style_width(obj, LTD_PART_MAIN);
            if(LTD_COORD_IS_PCT(width)) {
                width = 100;
            }
            int32_t height = ltd_textarea_get_expand_height(obj, width);
            ltd_obj_set_content_height(obj, height);
        }
    }

    refresh_self_size(obj);
}

int32_t ltd_textarea_get_max_line_height(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;

    int32_t max_line_h = 0;
    ltd_span_t * cur_span;
    LTD_LL_READ(&spans->child_ll, cur_span) {
        const ltd_font_t * font = ltd_span_get_style_text_font(obj, cur_span);
        int32_t line_h = ltd_font_get_line_height(font);
        if(line_h > max_line_h) {
            max_line_h = line_h;
        }
    }

    return max_line_h;
}

uint32_t ltd_textarea_get_expand_width(ltd_obj_t * obj, uint32_t max_width)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;

    if(ltd_ll_get_head(&spans->child_ll) == NULL) {
        return 0;
    }

    uint32_t width = LTD_COORD_IS_PCT(spans->indent) ? 0 : spans->indent;
    ltd_span_t * cur_span;
    int32_t letter_space = 0;
    LTD_LL_READ(&spans->child_ll, cur_span) {
        const ltd_font_t * font = ltd_span_get_style_text_font(obj, cur_span);
        letter_space = ltd_span_get_style_text_letter_space(obj, cur_span);
        uint32_t j = 0;
        const char * cur_txt = cur_span->txt;
        span_text_check(&cur_txt);
        while(cur_txt[j] != '\0') {
            if(max_width > 0 && width >= max_width) {
                return max_width;
            }
            uint32_t letter      = _ltd_text_encoded_next(cur_txt, &j);
            uint32_t letter_next = _ltd_text_encoded_next(&cur_txt[j], NULL);
            uint32_t letter_w = ltd_font_get_glyph_width(font, letter, letter_next);
            width = width + letter_w + letter_space;
        }
    }

    return width - letter_space;
}

int32_t ltd_textarea_get_expand_height(ltd_obj_t * obj, int32_t width)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;
    if(ltd_ll_get_head(&spans->child_ll) == NULL || width <= 0) {
        return 0;
    }

    /* init draw variable */
    ltd_text_flag_t txt_flag = LTD_TEXT_FLAG_NONE;
    int32_t line_space = ltd_obj_get_style_text_line_space(obj, LTD_PART_MAIN);
    int32_t max_width = width;
    int32_t indent = convert_indent_pct(obj, max_width);
    int32_t max_w  = max_width - indent; /* first line need minus indent */

    /* coords of draw span-txt */
    ltd_point_t txt_pos;
    ltd_point_set(&txt_pos, 0, indent); /* first line need add indent */

    ltd_span_t * cur_span = ltd_ll_get_head(&spans->child_ll);
    const char * cur_txt = cur_span->txt;
    span_text_check(&cur_txt);
    uint32_t cur_txt_ofs = 0;
    ltd_snippet_t snippet;   /* use to save cur_span info and push it to stack */
    memset(&snippet, 0, sizeof(snippet));

    int32_t line_cnt = 0;
    int32_t lines = spans->lines < 0 ? INT32_MAX : spans->lines;
    /* the loop control how many lines need to draw */
    while(cur_span) {
        int snippet_cnt = 0;
        int32_t max_line_h = 0;  /* the max height of span-font when a line have a lot of span */

        /* the loop control to find a line and push the relevant span info into stack  */
        while(1) {
            /* switch to the next span when current is end */
            if(cur_txt[cur_txt_ofs] == '\0') {
                cur_span = ltd_ll_get_next(&spans->child_ll, cur_span);
                if(cur_span == NULL) break;
                cur_txt = cur_span->txt;
                span_text_check(&cur_txt);
                cur_txt_ofs = 0;
                /* maybe also cur_txt[cur_txt_ofs] == '\0' */
                continue;
            }

            /* init span info to snippet. */
            if(cur_txt_ofs == 0) {
                snippet.span = cur_span;
                snippet.font = ltd_span_get_style_text_font(obj, cur_span);
                snippet.letter_space = ltd_span_get_style_text_letter_space(obj, cur_span);
                snippet.line_h = ltd_font_get_line_height(snippet.font) + line_space;
            }

            /* get current span text line info */
            uint32_t next_ofs = 0;
            int32_t use_width = 0;
            bool isfill = ltd_text_get_snippet(&cur_txt[cur_txt_ofs], snippet.font, snippet.letter_space,
                                              max_w, txt_flag, &use_width, &next_ofs);

            /* break word deal width */
            if(isfill && next_ofs > 0 && snippet_cnt > 0) {
                if(max_w < use_width) {
                    break;
                }

                uint32_t tmp_ofs = next_ofs;
                uint32_t letter = _ltd_text_encoded_prev(&cur_txt[cur_txt_ofs], &tmp_ofs);
                if(!(letter == '\0' || letter == '\n' || letter == '\r' || _ltd_text_is_break_char(letter))) {
                    tmp_ofs = 0;
                    letter = _ltd_text_encoded_next(&cur_txt[cur_txt_ofs + next_ofs], &tmp_ofs);
                    if(!(letter == '\0' || letter == '\n'  || letter == '\r' || _ltd_text_is_break_char(letter))) {
                        break;
                    }
                }
            }

            snippet.txt = &cur_txt[cur_txt_ofs];
            snippet.bytes = next_ofs;
            snippet.txt_w = use_width;
            cur_txt_ofs += next_ofs;
            if(max_line_h < snippet.line_h) {
                max_line_h = snippet.line_h;
            }
            snippet_cnt ++;
            max_w = max_w - use_width - snippet.letter_space;
            if(isfill  || max_w <= 0) {
                break;
            }
        }

        /* next line init */
        txt_pos.x = 0;
        txt_pos.y += max_line_h;
        max_w = max_width;
        line_cnt += 1;
        if(line_cnt >= lines) {
            break;
        }
    }
    txt_pos.y -= line_space;

    return txt_pos.y;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/
static void ltd_span_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_span_t* span = (ltd_span_t *)obj;
    ltd_style_init(&span->style);
    span->static_flag = 1;
    span->txt = "";
}

static void ltd_span_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_span_t* span = (ltd_span_t *)obj;
    free(span->txt);
    ltd_style_reset(&span->style);
    free(span);
}

static void ltd_spangroup_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;
    ltd_ll_init(&spans->child_ll, sizeof(ltd_span_t));
    spans->indent = 0;
    spans->lines = -1;
    spans->mode = LTD_SPAN_MODE_EXPAND;
    spans->overflow = LTD_SPAN_OVERFLOW_CLIP;
    spans->cache_w = 0;
    spans->cache_h = 0;
    spans->refresh = 1;
}

static void ltd_spangroup_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;
    ltd_span_t * cur_span = ltd_ll_get_head(&spans->child_ll);
    while(cur_span) {
        ltd_ll_remove(&spans->child_ll, cur_span);
        if(cur_span->txt && cur_span->static_flag == 0) {
            free(cur_span->txt);
            cur_span->txt = NULL;
        }
        ltd_style_reset(&cur_span->style);
        free(cur_span);
        cur_span = ltd_ll_get_head(&spans->child_ll);
    }
}

static void ltd_spangroup_event(const ltd_obj_class_t * class_p, ltd_event_t * e)
{
    /* Call the ancestor's event handler */
    if(ltd_obj_event_base(MY_CLASS, e) != true) return;

    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;

    if(code == GUI_EVENT_DRAW_MAIN) {
        draw_main(e);
    }
    else if(code == GUI_EVENT_STYLE_CHANGED) {
        refresh_self_size(obj);
    }
    else if(code == GUI_EVENT_SIZE_CHANGED) {
        refresh_self_size(obj);
    }
    else if(code == GUI_EVENT_GET_SELF_SIZE) {
        int32_t width = 0;
        int32_t height = 0;
        ltd_point_t * self_size = ltd_event_get_param(e);

        if(spans->mode == LTD_SPAN_MODE_EXPAND) {
            if(spans->refresh) {
                spans->cache_w = (int32_t)ltd_textarea_get_expand_width(obj, 0);
                spans->cache_h = ltd_textarea_get_max_line_height(obj);
                spans->refresh = 0;
            }
            width = spans->cache_w;
            height = spans->cache_h;
        }
        else if(spans->mode == LTD_SPAN_MODE_BREAK) {
            width = ltd_obj_get_content_width(obj);
            if(self_size->y >= 0) {
                if(width != spans->cache_w || spans->refresh) {
                    height = ltd_textarea_get_expand_height(obj, width);
                    spans->cache_w = width;
                    spans->cache_h = height;
                    spans->refresh = 0;
                }
                else {
                    height = spans->cache_h;
                }
            }
        }
        else if(spans->mode == LTD_SPAN_MODE_FIXED) {
            width =  self_size->x >= 0 ? ltd_obj_get_content_width(obj) : 0;
            height = self_size->y >= 0 ? ltd_obj_get_content_height(obj) : 0;
        }
        self_size->x = MAX2(self_size->x, width);
        self_size->y = MAX2(self_size->y, height);
    }
}

static void draw_main(ltd_event_t * e)
{
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_layer_t * layer = ltd_event_get_layer(e);

    ltd_draw_span(obj, layer);
}

/**
 * @return true for txt fill the max_width.
 */
static bool ltd_text_get_snippet(const char * txt, const ltd_font_t * font,
                                int32_t letter_space, int32_t max_width, ltd_text_flag_t flag,
                                int32_t * use_width, uint32_t * end_ofs)
{
    if(txt == NULL || txt[0] == '\0') {
        *end_ofs = 0;
        *use_width = 0;
        return false;
    }

    int32_t real_max_width = max_width;
#if !defined(CONFIG_USE_FONT_PLACEHOLDER)
    /* fix incomplete text display when disable the placeholder. */
    /* workaround by: https://github.com/lvgl/lvgl/issues/3685 */
    real_max_width++;
#endif

    uint32_t ofs = _ltd_text_get_next_line(txt, font, letter_space, real_max_width, use_width, flag);
    *end_ofs = ofs;

    if(txt[ofs] == '\0' && *use_width < max_width) {
        return false;
    }
    else {
        return true;
    }
}

static void ltd_snippet_push(ltd_snippet_t * item)
{
    struct _snippet_stack * stack_p = snippet_stack;
    if(stack_p->index < CONFIG_SPAN_SNIPPET_STACK_SIZE) {
        memcpy(&stack_p->stack[stack_p->index], item, sizeof(ltd_snippet_t));
        stack_p->index++;
    }
    else {
        LTD_LOG_ERROR("span draw stack overflow, please set CONFIG_SPAN_SNIPPET_STACK_SIZE too larger");
    }
}

static uint32_t ltd_get_snippet_count(void)
{
    return snippet_stack->index;
}

static ltd_snippet_t * ltd_get_snippet(uint32_t index)
{
    return &snippet_stack->stack[index];
}

static void ltd_snippet_clear(void)
{
    snippet_stack->index = 0;
}

static const ltd_font_t * ltd_span_get_style_text_font(ltd_obj_t * par, ltd_span_t * span)
{
    const ltd_font_t * font;
    ltd_style_value_t value;
    bool res = ltd_style_get_prop(&span->style, LTD_STYLE_TEXT_FONT, &value);
    if(res != true) {
        font = ltd_obj_get_style_text_font(par, LTD_PART_MAIN);
    }
    else {
        font = (const ltd_font_t *)value.ptr;
    }
    return font;
}

static int32_t ltd_span_get_style_text_letter_space(ltd_obj_t * par, ltd_span_t * span)
{
    int32_t letter_space;
    ltd_style_value_t value;
    bool res = ltd_style_get_prop(&span->style, LTD_STYLE_TEXT_LETTER_SPACE, &value);
    if(res != true) {
        letter_space = ltd_obj_get_style_text_letter_space(par, LTD_PART_MAIN);
    }
    else {
        letter_space = (int32_t)value.num;
    }
    return letter_space;
}

static ltd_color_t ltd_span_get_style_text_color(ltd_obj_t * par, ltd_span_t * span)
{
    ltd_style_value_t value;
    bool res = ltd_style_get_prop(&span->style, LTD_STYLE_TEXT_COLOR, &value);
    if(res != true) {
        value.color = ltd_obj_get_style_text_color(par, LTD_PART_MAIN);
    }
    return value.color;
}

static ltd_opa_t ltd_span_get_style_text_opa(ltd_obj_t * par, ltd_span_t * span)
{
    ltd_opa_t opa;
    ltd_style_value_t value;
    bool res = ltd_style_get_prop(&span->style, LTD_STYLE_TEXT_OPA, &value);
    if(res != true) {
        opa = (ltd_opa_t)ltd_obj_get_style_text_opa(par, LTD_PART_MAIN);
    }
    else {
        opa = (ltd_opa_t)value.num;
    }
    return opa;
}

static ltd_blend_mode_t ltd_span_get_style_text_blend_mode(ltd_obj_t * par, ltd_span_t * span)
{
    ltd_blend_mode_t mode;
    ltd_style_value_t value;
    bool res = ltd_style_get_prop(&span->style, LTD_STYLE_BLEND_MODE, &value);
    if(res != true) {
        mode = (ltd_blend_mode_t)ltd_obj_get_style_blend_mode(par, LTD_PART_MAIN);
    }
    else {
        mode = (ltd_blend_mode_t)value.num;
    }
    return mode;
}

static int32_t ltd_span_get_style_text_decor(ltd_obj_t * par, ltd_span_t * span)
{
    int32_t decor;
    ltd_style_value_t value;
    bool res = ltd_style_get_prop(&span->style, LTD_STYLE_TEXT_DECOR, &value);
    if(res != true) {
        decor = (ltd_text_decor_t)ltd_obj_get_style_text_decor(par, LTD_PART_MAIN);;
    }
    else {
        decor = (int32_t)value.num;
    }
    return decor;
}

static inline void span_text_check(const char ** text)
{
    if(*text == NULL) {
        *text = "";
        LTD_LOG_ERROR("occur an error that span text == NULL");
    }
}

static int32_t convert_indent_pct(ltd_obj_t * obj, int32_t width)
{
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;

    int32_t indent = spans->indent;
    if(LTD_COORD_IS_PCT(spans->indent)) {
        if(spans->mode == LTD_SPAN_MODE_EXPAND) {
            indent = 0;
        }
        else {
            indent = (width * LTD_COORD_GET_PCT(spans->indent)) / 100;
        }
    }

    return indent;
}

/**
 * draw span group
 * @param spans obj handle
 * @param coords coordinates of the label
 * @param mask the label will be drawn only in this area
 */
static void ltd_draw_span(ltd_obj_t * obj, ltd_layer_t * layer)
{

    ltd_area_t coords;
    ltd_obj_get_content_coords(obj, &coords);

    ltd_textarea_t * spans = (ltd_textarea_t *)obj;

    /* return if not span */
    if(ltd_ll_get_head(&spans->child_ll) == NULL) {
        return;
    }

    /* return if no draw area */
    ltd_area_t clip_area;
    if(!_ltd_area_intersect(&clip_area, &coords, &layer->_clip_area))  return;
    const ltd_area_t clip_area_ori = layer->_clip_area;
    layer->_clip_area = clip_area;

    /* init draw variable */
    ltd_text_flag_t txt_flag = LTD_TEXT_FLAG_NONE;
    int32_t line_space = ltd_obj_get_style_text_line_space(obj, LTD_PART_MAIN);;
    int32_t max_width = ltd_area_get_width(&coords);
    int32_t indent = convert_indent_pct(obj, max_width);
    int32_t max_w  = max_width - indent; /* first line need minus indent */
    ltd_opa_t obj_opa = ltd_obj_get_style_opa_recursive(obj, LTD_PART_MAIN);

    /* coords of draw span-txt */
    ltd_point_t txt_pos;
    txt_pos.y = coords.y1;
    txt_pos.x = coords.x1 + indent; /* first line need add indent */

    ltd_span_t * cur_span = ltd_ll_get_head(&spans->child_ll);
    const char * cur_txt = cur_span->txt;
    span_text_check(&cur_txt);
    uint32_t cur_txt_ofs = 0;
    ltd_snippet_t snippet;   /* use to save cur_span info and push it to stack */
    memset(&snippet, 0, sizeof(snippet));

    ltd_draw_label_dsc_t label_draw_dsc;
    ltd_draw_label_dsc_init(&label_draw_dsc);

    bool is_first_line = true;
    /* the loop control how many lines need to draw */
    while(cur_span) {
        bool is_end_line = false;
        bool ellipsis_valid = false;
        int32_t max_line_h = 0;  /* the max height of span-font when a line have a lot of span */
        int32_t max_baseline = 0; /*baseline of the highest span*/
        ltd_snippet_clear();

        /* the loop control to find a line and push the relevant span info into stack  */
        while(1) {
            /* switch to the next span when current is end */
            if(cur_txt[cur_txt_ofs] == '\0') {
                cur_span = ltd_ll_get_next(&spans->child_ll, cur_span);
                if(cur_span == NULL) break;
                cur_txt = cur_span->txt;
                span_text_check(&cur_txt);
                cur_txt_ofs = 0;
                /* maybe also cur_txt[cur_txt_ofs] == '\0' */
                continue;
            }

            /* init span info to snippet. */
            if(cur_txt_ofs == 0) {
                snippet.span = cur_span;
                snippet.font = ltd_span_get_style_text_font(obj, cur_span);
                snippet.letter_space = ltd_span_get_style_text_letter_space(obj, cur_span);
                snippet.line_h = ltd_font_get_line_height(snippet.font) + line_space;
            }

            /* get current span text line info */
            uint32_t next_ofs = 0;
            int32_t use_width = 0;
            bool isfill = ltd_text_get_snippet(&cur_txt[cur_txt_ofs], snippet.font, snippet.letter_space,
                                              max_w, txt_flag, &use_width, &next_ofs);

            if(isfill) {
                if(next_ofs > 0 && ltd_get_snippet_count() > 0) {
                    /* To prevent infinite loops, the _ltd_text_get_next_line() may return incomplete words, */
                    /* This phenomenon should be avoided when ltd_get_snippet_count() > 0 */
                    if(max_w < use_width) {
                        break;
                    }
                    uint32_t tmp_ofs = next_ofs;
                    uint32_t letter = _ltd_text_encoded_prev(&cur_txt[cur_txt_ofs], &tmp_ofs);
                    if(!(letter == '\0' || letter == '\n' || letter == '\r' || _ltd_text_is_break_char(letter))) {
                        tmp_ofs = 0;
                        letter = _ltd_text_encoded_next(&cur_txt[cur_txt_ofs + next_ofs], &tmp_ofs);
                        if(!(letter == '\0' || letter == '\n'  || letter == '\r' || _ltd_text_is_break_char(letter))) {
                            break;
                        }
                    }
                }
            }

            snippet.txt = &cur_txt[cur_txt_ofs];
            snippet.bytes = next_ofs;
            snippet.txt_w = use_width;
            cur_txt_ofs += next_ofs;
            if(max_line_h < snippet.line_h) {
                max_line_h = snippet.line_h;
                max_baseline = snippet.font->base_line;
            }

            ltd_snippet_push(&snippet);
            max_w = max_w - use_width - snippet.letter_space;
            if(isfill || max_w <= 0) {
                break;
            }
        }

        /* start current line deal with */

        uint32_t item_cnt = ltd_get_snippet_count();
        if(item_cnt == 0) {     /* break if stack is empty */
            break;
        }

        /* Whether the current line is the end line and does overflow processing */
        {
            ltd_snippet_t * last_snippet = ltd_get_snippet(item_cnt - 1);
            int32_t next_line_h = last_snippet->line_h;
            if(last_snippet->txt[last_snippet->bytes] == '\0') {
                next_line_h = 0;
                ltd_span_t * next_span = ltd_ll_get_next(&spans->child_ll, last_snippet->span);
                if(next_span) { /* have the next line */
                    next_line_h = ltd_font_get_line_height(ltd_span_get_style_text_font(obj, next_span)) + line_space;
                }
            }
            if(txt_pos.y + max_line_h + next_line_h - line_space > coords.y2 + 1) { /* for overflow if is end line. */
                if(last_snippet->txt[last_snippet->bytes] != '\0') {
                    last_snippet->bytes = strlen(last_snippet->txt);
                    last_snippet->txt_w = ltd_text_get_width(last_snippet->txt, last_snippet->bytes, last_snippet->font,
                                                            last_snippet->letter_space);
                }
                ellipsis_valid = spans->overflow == LTD_SPAN_OVERFLOW_ELLIPSIS;
                is_end_line = true;
            }
        }

        /*Go the first visible line*/
        if(txt_pos.y + max_line_h < clip_area.y1) {
            goto Next_line_init;
        }

        /* align deal with */
        ltd_text_align_t align = ltd_obj_get_style_text_align(obj, LTD_PART_MAIN);
        if(align == LTD_TEXT_ALIGN_CENTER || align == LTD_TEXT_ALIGN_RIGHT) {
            int32_t align_ofs = 0;
            int32_t txts_w = is_first_line ? indent : 0;
            uint32_t i;
            for(i = 0; i < item_cnt; i++) {
                ltd_snippet_t * pinfo = ltd_get_snippet(i);
                txts_w = txts_w + pinfo->txt_w + pinfo->letter_space;
            }
            txts_w -= ltd_get_snippet(item_cnt - 1)->letter_space;
            align_ofs = max_width > txts_w ? max_width - txts_w : 0;
            if(align == LTD_TEXT_ALIGN_CENTER) {
                align_ofs = align_ofs >> 1;
            }
            txt_pos.x += align_ofs;
        }

        /* draw line letters */
        uint32_t i;
        for(i = 0; i < item_cnt; i++) {
            ltd_snippet_t * pinfo = ltd_get_snippet(i);

            /* bidi deal with:todo */
            const char * bidi_txt = pinfo->txt;

            ltd_point_t pos;
            pos.x = txt_pos.x;
            pos.y = txt_pos.y + max_line_h - pinfo->line_h - (max_baseline - pinfo->font->base_line);
            label_draw_dsc.color = ltd_span_get_style_text_color(obj, pinfo->span);
            label_draw_dsc.opa = ltd_span_get_style_text_opa(obj, pinfo->span);
            label_draw_dsc.font = ltd_span_get_style_text_font(obj, pinfo->span);
            label_draw_dsc.blend_mode = ltd_span_get_style_text_blend_mode(obj, pinfo->span);
            if(obj_opa < LTD_OPA_MAX) {
                label_draw_dsc.opa = LTD_OPA_MIX2(label_draw_dsc.opa, obj_opa);
            }
            uint32_t txt_bytes = pinfo->bytes;

            /* overflow */
            uint32_t dot_letter_w = 0;
            uint32_t dot_width = 0;
            if(ellipsis_valid) {
                dot_letter_w = ltd_font_get_glyph_width(pinfo->font, '.', '.');
                dot_width = dot_letter_w * 3;
            }
            int32_t ellipsis_width = coords.x1 + max_width - dot_width;

            uint32_t j = 0;
            while(j < txt_bytes) {
                /* skip invalid fields */
                if(pos.x > clip_area.x2) {
                    break;
                }
                uint32_t letter      = _ltd_text_encoded_next(bidi_txt, &j);
                uint32_t letter_next = _ltd_text_encoded_next(&bidi_txt[j], NULL);
                int32_t letter_w = ltd_font_get_glyph_width(pinfo->font, letter, letter_next);

                /* skip invalid fields */
                if(pos.x + letter_w + pinfo->letter_space < clip_area.x1) {
                    if(letter_w > 0) {
                        pos.x = pos.x + letter_w + pinfo->letter_space;
                    }
                    continue;
                }

                if(ellipsis_valid && pos.x + letter_w + pinfo->letter_space > ellipsis_width) {
                    for(int ell = 0; ell < 3; ell++) {
                        ltd_draw_character(layer, &label_draw_dsc, &pos, '.');
                        pos.x = pos.x + dot_letter_w + pinfo->letter_space;
                    }
                    if(pos.x <= ellipsis_width) {
                        pos.x = ellipsis_width + 1;
                    }
                    break;
                }
                else {
                    ltd_draw_character(layer, &label_draw_dsc, &pos, letter);
                    if(letter_w > 0) {
                        pos.x = pos.x + letter_w + pinfo->letter_space;
                    }
                }
            }

            /* draw decor */
            ltd_text_decor_t decor = ltd_span_get_style_text_decor(obj, pinfo->span);
            if(decor != LTD_TEXT_DECOR_NONE) {
                ltd_draw_line_dsc_t line_dsc;
                ltd_draw_line_dsc_init(&line_dsc);
                line_dsc.color = label_draw_dsc.color;
                line_dsc.width = label_draw_dsc.font->underline_thickness ? pinfo->font->underline_thickness : 1;
                line_dsc.opa = label_draw_dsc.opa;
                line_dsc.blend_mode = label_draw_dsc.blend_mode;

                if(decor & LTD_TEXT_DECOR_STRIKETHROUGH) {
                    int32_t y = pos.y + ((pinfo->line_h - line_space) >> 1)  + (line_dsc.width >> 1);
                    ltd_point_precise_set(&line_dsc.p1, txt_pos.x, y);
                    ltd_point_precise_set(&line_dsc.p2, pos.x, y);
                    ltd_draw_line(layer, &line_dsc);
                }

                if(decor & LTD_TEXT_DECOR_UNDERLINE) {
                    int32_t y = pos.y + pinfo->line_h - line_space - pinfo->font->base_line - pinfo->font->underline_position;
                    ltd_point_precise_set(&line_dsc.p1, txt_pos.x, y);
                    ltd_point_precise_set(&line_dsc.p2, pos.x, y);
                    ltd_draw_line(layer, &line_dsc);
                }
            }
            txt_pos.x = pos.x;
        }

Next_line_init:
        /* next line init */
        is_first_line = false;
        txt_pos.x = coords.x1;
        txt_pos.y += max_line_h;
        if(is_end_line || txt_pos.y > clip_area.y2 + 1) {
            layer->_clip_area = clip_area_ori;
            return;
        }
        max_w = max_width;
    }
    layer->_clip_area = clip_area_ori;
}

static void refresh_self_size(ltd_obj_t * obj)
{
    ltd_textarea_t * spans = (ltd_textarea_t *)obj;
    spans->refresh = 1;
    ltd_obj_invalidate(obj);
    ltd_obj_refresh_self_size(obj);
}


/**
 * PUBLIC FUNCTIONS
 */


ltd_obj_t* ltd_textarea_create(ltd_obj_t* parent, int w, int h)
{
    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_textarea_class, parent);
    ltd_obj_class_init_obj(obj);
    
    ltd_obj_set_width(obj, w);
    ltd_obj_set_height(obj, h);

    ltd_textarea_set_align(obj, LTD_TEXT_ALIGN_LEFT);
    ltd_textarea_set_overflow(obj, LTD_SPAN_OVERFLOW_CLIP);
    ltd_textarea_set_mode(obj, LTD_SPAN_MODE_BREAK);

    return obj;
}

void ltd_textarea_set_indent(ltd_obj_t* area, int indent)
{
    LTD_ASSERT_OBJ(area, MY_CLASS);
    ltd_textarea_t * spans = (ltd_textarea_t *)area;
    if(spans->indent == indent) return;

    spans->indent = indent;

    refresh_self_size(area);
}

ltd_obj_t* ltd_textarea_text_create(ltd_obj_t* area, char* text)
{
    if(area == NULL) {
        return NULL;
    }

    LTD_ASSERT_OBJ(area, MY_CLASS);
    ltd_textarea_t * spans = (ltd_textarea_t *)area;
    ltd_span_t* span = ltd_ll_ins_tail(&spans->child_ll);
    assert(span);

    ltd_style_init(&span->style);
    span->txt = (char *)"";
    span->spangroup = area;
    span->static_flag = 1;

    refresh_self_size(area);

    return (ltd_obj_t*)span;
}

void ltd_textarea_text_update(ltd_obj_t* textobj, char* text)
{
    if(textobj == NULL || text == NULL) {
        return;
    }

    ltd_span_t* span = (ltd_span_t*)textobj;

    size_t text_alloc_len = strlen(text) + 1;

    if(span->txt == NULL || span->static_flag == 1) {
        span->txt = malloc(text_alloc_len);
        assert(span->txt);
    }
    else {
        span->txt = realloc(span->txt, text_alloc_len);
        assert(span->txt);
    }

    if(span->txt == NULL) return;

    span->static_flag = 0;
    memcpy(span->txt, text, text_alloc_len);

    refresh_self_size(span->spangroup);
}

void ltd_textarea_text_set_color(ltd_obj_t* obj, char* rgb)
{
    ltd_span_t* span = (ltd_span_t*)obj;

    strlist* rgblist = strsplit(rgb, ",");

    ltd_return_if_not(rgblist->size == 3);

    int r = str2int(rgblist->data[0]);
    int g = str2int(rgblist->data[1]);
    int b = str2int(rgblist->data[2]);

    ltd_color_t color = ltd_color_make(r, g, b);

    ltd_style_set_text_color(&span->style, color);
}

void ltd_textarea_text_set_font_size(ltd_obj_t* obj, int fontsize)
{
    ltd_span_t* span = (ltd_span_t*)obj;
    ltd_font_t* font = ltd_font_create(NULL, fontsize);

    ltd_style_set_text_font(&span->style, font);
}

void ltd_textarea_text_set_underline(ltd_obj_t* obj, char* underline)
{
    ltd_span_t* span = (ltd_span_t*)obj;

    if(strequal(underline, "true"))
    {
        ltd_style_set_text_decor(&span->style, LTD_TEXT_DECOR_UNDERLINE);
    }
    else if(strequal(underline, "false"))
    {
        ltd_style_set_text_decor(&span->style, LTD_TEXT_DECOR_NONE);
    }
}

void ltd_textarea_text_set_deleteline(ltd_obj_t* obj, char* deleteline)
{
    ltd_span_t* span = (ltd_span_t*)obj;

    if(strequal(deleteline, "true"))
    {
        ltd_style_set_text_decor(&span->style, LTD_TEXT_DECOR_STRIKETHROUGH);
    }
    else if(strequal(deleteline, "false"))
    {
        ltd_style_set_text_decor(&span->style, LTD_TEXT_DECOR_NONE);
    }
}

#endif /*LTD_USE_TEXTAREA*/