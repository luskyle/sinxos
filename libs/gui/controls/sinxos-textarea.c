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


#include "sinxos/gui/controls/sinxos-textarea.h"
#include "sinxos/gui/controls/sinxos-textarea-private.h"
#include "sinxos/gui/sinxos-gui-global.h"
#include "sinxos/assert.h"


#ifdef CONFIG_USE_TEXTAREA

#define MY_CLASS &sinxos_textarea_class
#define snippet_stack SINXOS_GLOBAL_DEFAULT()->span_snippet_stack


static void sinxos_spangroup_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_spangroup_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_spangroup_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);
static void draw_main(sinxos_event_t * e);
static void refresh_self_size(sinxos_obj_t * obj);

static const sinxos_font_t * sinxos_span_get_style_text_font(sinxos_obj_t * par, sinxos_span_t * span);
static int32_t sinxos_span_get_style_text_letter_space(sinxos_obj_t * par, sinxos_span_t * span);
static sinxos_color_t sinxos_span_get_style_text_color(sinxos_obj_t * par, sinxos_span_t * span);
static sinxos_opa_t sinxos_span_get_style_text_opa(sinxos_obj_t * par, sinxos_span_t * span);
static sinxos_opa_t sinxos_span_get_style_text_blend_mode(sinxos_obj_t * par, sinxos_span_t * span);
static int32_t sinxos_span_get_style_text_decor(sinxos_obj_t * par, sinxos_span_t * span);

static inline void span_text_check(const char ** text);
static void sinxos_draw_span(sinxos_obj_t * obj, sinxos_layer_t * layer);
static bool sinxos_text_get_snippet(const char * txt, const sinxos_font_t * font, int32_t letter_space,
                                int32_t max_width, sinxos_text_flag_t flag, int32_t * use_width,
                                uint32_t * end_ofs);

static void sinxos_snippet_clear(void);
static uint32_t sinxos_get_snippet_count(void);
static void sinxos_snippet_push(sinxos_snippet_t * item);
static sinxos_snippet_t * sinxos_get_snippet(uint32_t index);
static int32_t convert_indent_pct(sinxos_obj_t * spans, int32_t width);


static void sinxos_span_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_span_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
// static void sinxos_span_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);


const sinxos_obj_class_t sinxos_textarea_class  = {
    .base_class = &sinxos_obj_class,
    .constructor_cb = sinxos_spangroup_constructor,
    .destructor_cb = sinxos_spangroup_destructor,
    .event_cb = sinxos_spangroup_event,
    .instance_size = sizeof(sinxos_textarea_t),
    .width_def = SINXOS_SIZE_CONTENT,
    .height_def = SINXOS_SIZE_CONTENT,
    .name = "textarea",
};

const sinxos_obj_class_t sinxos_span_class = {
    .base_class = &sinxos_obj_class,
    .constructor_cb = sinxos_span_constructor,
    .destructor_cb = sinxos_span_destructor,
    .event_cb = sinxos_spangroup_event,
    .instance_size = sizeof(sinxos_span_t),
    .width_def = SINXOS_SIZE_CONTENT,
    .height_def = SINXOS_SIZE_CONTENT,
    .name = "span",
};


void sinxos_span_stack_init(void)
{
    struct _snippet_stack * stack = snippet_stack = malloc(sizeof(struct _snippet_stack));
    assert(stack);
    if(!stack) {
        SINXOS_LOG_ERROR("malloc failed for snippet_stack");
    }
}

void sinxos_span_stack_deinit(void)
{
    free(snippet_stack);
}

void sinxos_textarea_delete_span(sinxos_obj_t * obj, sinxos_obj_t * span)
{
    if(obj == NULL || span == NULL) {
        return;
    }

    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;
    sinxos_span_t * cur_span;
    SINXOS_LL_READ(&spans->child_ll, cur_span) {
        if(cur_span == (sinxos_span_t*)span) {
            sinxos_ll_remove(&spans->child_ll, cur_span);
            if(cur_span->txt && cur_span->static_flag == 0) {
                free(cur_span->txt);
                cur_span->txt = NULL;
            }
            sinxos_style_reset(&cur_span->style);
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

void sinxos_span_set_text_static(sinxos_obj_t * obj, const char * text)
{
    if(obj == NULL || text == NULL) {
        return;
    }

    sinxos_span_t* span = (sinxos_span_t*)obj;

    if(span->txt && span->static_flag == 0) {
        free(span->txt);
        span->txt = NULL;
    }
    span->static_flag = 1;
    span->txt = (char *)text;

    refresh_self_size(span->spangroup);
}

void sinxos_textarea_set_align(sinxos_obj_t * obj, sinxos_text_align_t align)
{
    sinxos_obj_set_style_text_align(obj, align, SINXOS_PART_MAIN);
}

void sinxos_textarea_set_overflow(sinxos_obj_t * obj, sinxos_span_overflow_t overflow)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;
    if(spans->overflow == overflow) return;
    if(overflow >= _SINXOS_SPAN_OVERFLOW_LAST) return;
    spans->overflow = overflow;
    sinxos_obj_invalidate(obj);
}

void sinxos_textarea_set_mode(sinxos_obj_t * obj, sinxos_span_mode_t mode)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;

    if(mode >= _SINXOS_SPAN_MODE_LAST) return;

    spans->mode = mode;
    sinxos_textarea_refr_mode(obj);
}

void sinxos_textarea_set_max_lines(sinxos_obj_t * obj, int32_t lines)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;
    spans->lines = lines;
    sinxos_textarea_refr_mode(obj);
}

/*=====================
 * Getter functions
 *====================*/

sinxos_obj_t * sinxos_textarea_get_child(const sinxos_obj_t * obj, int32_t id)
{
    if(obj == NULL) {
        return NULL;
    }

    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;
    sinxos_ll_t * linked_list = &spans->child_ll;

    bool traverse_forwards = (id >= 0);
    int32_t cur_idx = 0;
    sinxos_ll_node_t * cur_node = linked_list->head;

    /*If using a negative index, start from the tail and use cur -1 to indicate the end*/
    if(!traverse_forwards) {
        cur_idx = -1;
        cur_node = linked_list->tail;
    }

    while(cur_node != NULL) {
        if(cur_idx == id) {
            return (sinxos_obj_t*)(sinxos_span_t *) cur_node;
        }
        if(traverse_forwards) {
            cur_node = (sinxos_ll_node_t *) sinxos_ll_get_next(linked_list, cur_node);
            cur_idx++;
        }
        else {
            cur_node = (sinxos_ll_node_t *) sinxos_ll_get_prev(linked_list, cur_node);
            cur_idx--;
        }
    }

    return NULL;
}

uint32_t sinxos_textarea_get_span_count(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    if(obj == NULL) {
        return 0;
    }

    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;
    return sinxos_ll_get_len(&(spans->child_ll));
}

sinxos_text_align_t sinxos_textarea_get_align(sinxos_obj_t * obj)
{
    return sinxos_obj_get_style_text_align(obj, SINXOS_PART_MAIN);
}

sinxos_span_overflow_t sinxos_textarea_get_overflow(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;
    return spans->overflow;
}

int32_t sinxos_textarea_get_indent(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;
    return spans->indent;
}

sinxos_span_mode_t sinxos_textarea_get_mode(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;
    return spans->mode;
}

int32_t sinxos_textarea_get_max_lines(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;
    return spans->lines;
}

void sinxos_textarea_refr_mode(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;

    if(spans->mode == SINXOS_SPAN_MODE_EXPAND) {
        sinxos_obj_set_width(obj, SINXOS_SIZE_CONTENT);
        sinxos_obj_set_height(obj, SINXOS_SIZE_CONTENT);
    }
    else if(spans->mode == SINXOS_SPAN_MODE_BREAK) {
        if(sinxos_obj_get_style_width(obj, SINXOS_PART_MAIN) == SINXOS_SIZE_CONTENT) {
            sinxos_obj_set_width(obj, 100);
        }
        sinxos_obj_set_height(obj, SINXOS_SIZE_CONTENT);
    }
    else if(spans->mode == SINXOS_SPAN_MODE_FIXED) {
        /* use this mode, The user needs to set the size. */
        /* This is just to prevent an infinite loop. */
        if(sinxos_obj_get_style_width(obj, SINXOS_PART_MAIN) == SINXOS_SIZE_CONTENT) {
            sinxos_obj_set_width(obj, 100);
        }
        if(sinxos_obj_get_style_height(obj, SINXOS_PART_MAIN) == SINXOS_SIZE_CONTENT) {
            int32_t width = sinxos_obj_get_style_width(obj, SINXOS_PART_MAIN);
            if(SINXOS_COORD_IS_PCT(width)) {
                width = 100;
            }
            int32_t height = sinxos_textarea_get_expand_height(obj, width);
            sinxos_obj_set_content_height(obj, height);
        }
    }

    refresh_self_size(obj);
}

int32_t sinxos_textarea_get_max_line_height(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;

    int32_t max_line_h = 0;
    sinxos_span_t * cur_span;
    SINXOS_LL_READ(&spans->child_ll, cur_span) {
        const sinxos_font_t * font = sinxos_span_get_style_text_font(obj, cur_span);
        int32_t line_h = sinxos_font_get_line_height(font);
        if(line_h > max_line_h) {
            max_line_h = line_h;
        }
    }

    return max_line_h;
}

uint32_t sinxos_textarea_get_expand_width(sinxos_obj_t * obj, uint32_t max_width)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;

    if(sinxos_ll_get_head(&spans->child_ll) == NULL) {
        return 0;
    }

    uint32_t width = SINXOS_COORD_IS_PCT(spans->indent) ? 0 : spans->indent;
    sinxos_span_t * cur_span;
    int32_t letter_space = 0;
    SINXOS_LL_READ(&spans->child_ll, cur_span) {
        const sinxos_font_t * font = sinxos_span_get_style_text_font(obj, cur_span);
        letter_space = sinxos_span_get_style_text_letter_space(obj, cur_span);
        uint32_t j = 0;
        const char * cur_txt = cur_span->txt;
        span_text_check(&cur_txt);
        while(cur_txt[j] != '\0') {
            if(max_width > 0 && width >= max_width) {
                return max_width;
            }
            uint32_t letter      = _sinxos_text_encoded_next(cur_txt, &j);
            uint32_t letter_next = _sinxos_text_encoded_next(&cur_txt[j], NULL);
            uint32_t letter_w = sinxos_font_get_glyph_width(font, letter, letter_next);
            width = width + letter_w + letter_space;
        }
    }

    return width - letter_space;
}

int32_t sinxos_textarea_get_expand_height(sinxos_obj_t * obj, int32_t width)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;
    if(sinxos_ll_get_head(&spans->child_ll) == NULL || width <= 0) {
        return 0;
    }

    /* init draw variable */
    sinxos_text_flag_t txt_flag = SINXOS_TEXT_FLAG_NONE;
    int32_t line_space = sinxos_obj_get_style_text_line_space(obj, SINXOS_PART_MAIN);
    int32_t max_width = width;
    int32_t indent = convert_indent_pct(obj, max_width);
    int32_t max_w  = max_width - indent; /* first line need minus indent */

    /* coords of draw span-txt */
    sinxos_point_t txt_pos;
    sinxos_point_set(&txt_pos, 0, indent); /* first line need add indent */

    sinxos_span_t * cur_span = sinxos_ll_get_head(&spans->child_ll);
    const char * cur_txt = cur_span->txt;
    span_text_check(&cur_txt);
    uint32_t cur_txt_ofs = 0;
    sinxos_snippet_t snippet;   /* use to save cur_span info and push it to stack */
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
                cur_span = sinxos_ll_get_next(&spans->child_ll, cur_span);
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
                snippet.font = sinxos_span_get_style_text_font(obj, cur_span);
                snippet.letter_space = sinxos_span_get_style_text_letter_space(obj, cur_span);
                snippet.line_h = sinxos_font_get_line_height(snippet.font) + line_space;
            }

            /* get current span text line info */
            uint32_t next_ofs = 0;
            int32_t use_width = 0;
            bool isfill = sinxos_text_get_snippet(&cur_txt[cur_txt_ofs], snippet.font, snippet.letter_space,
                                              max_w, txt_flag, &use_width, &next_ofs);

            /* break word deal width */
            if(isfill && next_ofs > 0 && snippet_cnt > 0) {
                if(max_w < use_width) {
                    break;
                }

                uint32_t tmp_ofs = next_ofs;
                uint32_t letter = _sinxos_text_encoded_prev(&cur_txt[cur_txt_ofs], &tmp_ofs);
                if(!(letter == '\0' || letter == '\n' || letter == '\r' || _sinxos_text_is_break_char(letter))) {
                    tmp_ofs = 0;
                    letter = _sinxos_text_encoded_next(&cur_txt[cur_txt_ofs + next_ofs], &tmp_ofs);
                    if(!(letter == '\0' || letter == '\n'  || letter == '\r' || _sinxos_text_is_break_char(letter))) {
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
static void sinxos_span_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_span_t* span = (sinxos_span_t *)obj;
    sinxos_style_init(&span->style);
    span->static_flag = 1;
    span->txt = "";
}

static void sinxos_span_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_span_t* span = (sinxos_span_t *)obj;
    free(span->txt);
    sinxos_style_reset(&span->style);
    free(span);
}

static void sinxos_spangroup_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;
    sinxos_ll_init(&spans->child_ll, sizeof(sinxos_span_t));
    spans->indent = 0;
    spans->lines = -1;
    spans->mode = SINXOS_SPAN_MODE_EXPAND;
    spans->overflow = SINXOS_SPAN_OVERFLOW_CLIP;
    spans->cache_w = 0;
    spans->cache_h = 0;
    spans->refresh = 1;
}

static void sinxos_spangroup_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;
    sinxos_span_t * cur_span = sinxos_ll_get_head(&spans->child_ll);
    while(cur_span) {
        sinxos_ll_remove(&spans->child_ll, cur_span);
        if(cur_span->txt && cur_span->static_flag == 0) {
            free(cur_span->txt);
            cur_span->txt = NULL;
        }
        sinxos_style_reset(&cur_span->style);
        free(cur_span);
        cur_span = sinxos_ll_get_head(&spans->child_ll);
    }
}

static void sinxos_spangroup_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    /* Call the ancestor's event handler */
    if(sinxos_obj_event_base(MY_CLASS, e) != true) return;

    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;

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
        sinxos_point_t * self_size = sinxos_event_get_param(e);

        if(spans->mode == SINXOS_SPAN_MODE_EXPAND) {
            if(spans->refresh) {
                spans->cache_w = (int32_t)sinxos_textarea_get_expand_width(obj, 0);
                spans->cache_h = sinxos_textarea_get_max_line_height(obj);
                spans->refresh = 0;
            }
            width = spans->cache_w;
            height = spans->cache_h;
        }
        else if(spans->mode == SINXOS_SPAN_MODE_BREAK) {
            width = sinxos_obj_get_content_width(obj);
            if(self_size->y >= 0) {
                if(width != spans->cache_w || spans->refresh) {
                    height = sinxos_textarea_get_expand_height(obj, width);
                    spans->cache_w = width;
                    spans->cache_h = height;
                    spans->refresh = 0;
                }
                else {
                    height = spans->cache_h;
                }
            }
        }
        else if(spans->mode == SINXOS_SPAN_MODE_FIXED) {
            width =  self_size->x >= 0 ? sinxos_obj_get_content_width(obj) : 0;
            height = self_size->y >= 0 ? sinxos_obj_get_content_height(obj) : 0;
        }
        self_size->x = MAX2(self_size->x, width);
        self_size->y = MAX2(self_size->y, height);
    }
}

static void draw_main(sinxos_event_t * e)
{
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_layer_t * layer = sinxos_event_get_layer(e);

    sinxos_draw_span(obj, layer);
}

/**
 * @return true for txt fill the max_width.
 */
static bool sinxos_text_get_snippet(const char * txt, const sinxos_font_t * font,
                                int32_t letter_space, int32_t max_width, sinxos_text_flag_t flag,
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

    uint32_t ofs = _sinxos_text_get_next_line(txt, font, letter_space, real_max_width, use_width, flag);
    *end_ofs = ofs;

    if(txt[ofs] == '\0' && *use_width < max_width) {
        return false;
    }
    else {
        return true;
    }
}

static void sinxos_snippet_push(sinxos_snippet_t * item)
{
    struct _snippet_stack * stack_p = snippet_stack;
    if(stack_p->index < CONFIG_SPAN_SNIPPET_STACK_SIZE) {
        memcpy(&stack_p->stack[stack_p->index], item, sizeof(sinxos_snippet_t));
        stack_p->index++;
    }
    else {
        SINXOS_LOG_ERROR("span draw stack overflow, please set CONFIG_SPAN_SNIPPET_STACK_SIZE too larger");
    }
}

static uint32_t sinxos_get_snippet_count(void)
{
    return snippet_stack->index;
}

static sinxos_snippet_t * sinxos_get_snippet(uint32_t index)
{
    return &snippet_stack->stack[index];
}

static void sinxos_snippet_clear(void)
{
    snippet_stack->index = 0;
}

static const sinxos_font_t * sinxos_span_get_style_text_font(sinxos_obj_t * par, sinxos_span_t * span)
{
    const sinxos_font_t * font;
    sinxos_style_value_t value;
    bool res = sinxos_style_get_prop(&span->style, SINXOS_STYLE_TEXT_FONT, &value);
    if(res != true) {
        font = sinxos_obj_get_style_text_font(par, SINXOS_PART_MAIN);
    }
    else {
        font = (const sinxos_font_t *)value.ptr;
    }
    return font;
}

static int32_t sinxos_span_get_style_text_letter_space(sinxos_obj_t * par, sinxos_span_t * span)
{
    int32_t letter_space;
    sinxos_style_value_t value;
    bool res = sinxos_style_get_prop(&span->style, SINXOS_STYLE_TEXT_LETTER_SPACE, &value);
    if(res != true) {
        letter_space = sinxos_obj_get_style_text_letter_space(par, SINXOS_PART_MAIN);
    }
    else {
        letter_space = (int32_t)value.num;
    }
    return letter_space;
}

static sinxos_color_t sinxos_span_get_style_text_color(sinxos_obj_t * par, sinxos_span_t * span)
{
    sinxos_style_value_t value;
    bool res = sinxos_style_get_prop(&span->style, SINXOS_STYLE_TEXT_COLOR, &value);
    if(res != true) {
        value.color = sinxos_obj_get_style_text_color(par, SINXOS_PART_MAIN);
    }
    return value.color;
}

static sinxos_opa_t sinxos_span_get_style_text_opa(sinxos_obj_t * par, sinxos_span_t * span)
{
    sinxos_opa_t opa;
    sinxos_style_value_t value;
    bool res = sinxos_style_get_prop(&span->style, SINXOS_STYLE_TEXT_OPA, &value);
    if(res != true) {
        opa = (sinxos_opa_t)sinxos_obj_get_style_text_opa(par, SINXOS_PART_MAIN);
    }
    else {
        opa = (sinxos_opa_t)value.num;
    }
    return opa;
}

static sinxos_blend_mode_t sinxos_span_get_style_text_blend_mode(sinxos_obj_t * par, sinxos_span_t * span)
{
    sinxos_blend_mode_t mode;
    sinxos_style_value_t value;
    bool res = sinxos_style_get_prop(&span->style, SINXOS_STYLE_BLEND_MODE, &value);
    if(res != true) {
        mode = (sinxos_blend_mode_t)sinxos_obj_get_style_blend_mode(par, SINXOS_PART_MAIN);
    }
    else {
        mode = (sinxos_blend_mode_t)value.num;
    }
    return mode;
}

static int32_t sinxos_span_get_style_text_decor(sinxos_obj_t * par, sinxos_span_t * span)
{
    int32_t decor;
    sinxos_style_value_t value;
    bool res = sinxos_style_get_prop(&span->style, SINXOS_STYLE_TEXT_DECOR, &value);
    if(res != true) {
        decor = (sinxos_text_decor_t)sinxos_obj_get_style_text_decor(par, SINXOS_PART_MAIN);;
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
        SINXOS_LOG_ERROR("occur an error that span text == NULL");
    }
}

static int32_t convert_indent_pct(sinxos_obj_t * obj, int32_t width)
{
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;

    int32_t indent = spans->indent;
    if(SINXOS_COORD_IS_PCT(spans->indent)) {
        if(spans->mode == SINXOS_SPAN_MODE_EXPAND) {
            indent = 0;
        }
        else {
            indent = (width * SINXOS_COORD_GET_PCT(spans->indent)) / 100;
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
static void sinxos_draw_span(sinxos_obj_t * obj, sinxos_layer_t * layer)
{

    sinxos_area_t coords;
    sinxos_obj_get_content_coords(obj, &coords);

    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;

    /* return if not span */
    if(sinxos_ll_get_head(&spans->child_ll) == NULL) {
        return;
    }

    /* return if no draw area */
    sinxos_area_t clip_area;
    if(!_sinxos_area_intersect(&clip_area, &coords, &layer->_clip_area))  return;
    const sinxos_area_t clip_area_ori = layer->_clip_area;
    layer->_clip_area = clip_area;

    /* init draw variable */
    sinxos_text_flag_t txt_flag = SINXOS_TEXT_FLAG_NONE;
    int32_t line_space = sinxos_obj_get_style_text_line_space(obj, SINXOS_PART_MAIN);;
    int32_t max_width = sinxos_area_get_width(&coords);
    int32_t indent = convert_indent_pct(obj, max_width);
    int32_t max_w  = max_width - indent; /* first line need minus indent */
    sinxos_opa_t obj_opa = sinxos_obj_get_style_opa_recursive(obj, SINXOS_PART_MAIN);

    /* coords of draw span-txt */
    sinxos_point_t txt_pos;
    txt_pos.y = coords.y1;
    txt_pos.x = coords.x1 + indent; /* first line need add indent */

    sinxos_span_t * cur_span = sinxos_ll_get_head(&spans->child_ll);
    const char * cur_txt = cur_span->txt;
    span_text_check(&cur_txt);
    uint32_t cur_txt_ofs = 0;
    sinxos_snippet_t snippet;   /* use to save cur_span info and push it to stack */
    memset(&snippet, 0, sizeof(snippet));

    sinxos_draw_label_dsc_t label_draw_dsc;
    sinxos_draw_label_dsc_init(&label_draw_dsc);

    bool is_first_line = true;
    /* the loop control how many lines need to draw */
    while(cur_span) {
        bool is_end_line = false;
        bool ellipsis_valid = false;
        int32_t max_line_h = 0;  /* the max height of span-font when a line have a lot of span */
        int32_t max_baseline = 0; /*baseline of the highest span*/
        sinxos_snippet_clear();

        /* the loop control to find a line and push the relevant span info into stack  */
        while(1) {
            /* switch to the next span when current is end */
            if(cur_txt[cur_txt_ofs] == '\0') {
                cur_span = sinxos_ll_get_next(&spans->child_ll, cur_span);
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
                snippet.font = sinxos_span_get_style_text_font(obj, cur_span);
                snippet.letter_space = sinxos_span_get_style_text_letter_space(obj, cur_span);
                snippet.line_h = sinxos_font_get_line_height(snippet.font) + line_space;
            }

            /* get current span text line info */
            uint32_t next_ofs = 0;
            int32_t use_width = 0;
            bool isfill = sinxos_text_get_snippet(&cur_txt[cur_txt_ofs], snippet.font, snippet.letter_space,
                                              max_w, txt_flag, &use_width, &next_ofs);

            if(isfill) {
                if(next_ofs > 0 && sinxos_get_snippet_count() > 0) {
                    /* To prevent infinite loops, the _sinxos_text_get_next_line() may return incomplete words, */
                    /* This phenomenon should be avoided when sinxos_get_snippet_count() > 0 */
                    if(max_w < use_width) {
                        break;
                    }
                    uint32_t tmp_ofs = next_ofs;
                    uint32_t letter = _sinxos_text_encoded_prev(&cur_txt[cur_txt_ofs], &tmp_ofs);
                    if(!(letter == '\0' || letter == '\n' || letter == '\r' || _sinxos_text_is_break_char(letter))) {
                        tmp_ofs = 0;
                        letter = _sinxos_text_encoded_next(&cur_txt[cur_txt_ofs + next_ofs], &tmp_ofs);
                        if(!(letter == '\0' || letter == '\n'  || letter == '\r' || _sinxos_text_is_break_char(letter))) {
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

            sinxos_snippet_push(&snippet);
            max_w = max_w - use_width - snippet.letter_space;
            if(isfill || max_w <= 0) {
                break;
            }
        }

        /* start current line deal with */

        uint32_t item_cnt = sinxos_get_snippet_count();
        if(item_cnt == 0) {     /* break if stack is empty */
            break;
        }

        /* Whether the current line is the end line and does overflow processing */
        {
            sinxos_snippet_t * last_snippet = sinxos_get_snippet(item_cnt - 1);
            int32_t next_line_h = last_snippet->line_h;
            if(last_snippet->txt[last_snippet->bytes] == '\0') {
                next_line_h = 0;
                sinxos_span_t * next_span = sinxos_ll_get_next(&spans->child_ll, last_snippet->span);
                if(next_span) { /* have the next line */
                    next_line_h = sinxos_font_get_line_height(sinxos_span_get_style_text_font(obj, next_span)) + line_space;
                }
            }
            if(txt_pos.y + max_line_h + next_line_h - line_space > coords.y2 + 1) { /* for overflow if is end line. */
                if(last_snippet->txt[last_snippet->bytes] != '\0') {
                    last_snippet->bytes = strlen(last_snippet->txt);
                    last_snippet->txt_w = sinxos_text_get_width(last_snippet->txt, last_snippet->bytes, last_snippet->font,
                                                            last_snippet->letter_space);
                }
                ellipsis_valid = spans->overflow == SINXOS_SPAN_OVERFLOW_ELLIPSIS;
                is_end_line = true;
            }
        }

        /*Go the first visible line*/
        if(txt_pos.y + max_line_h < clip_area.y1) {
            goto Next_line_init;
        }

        /* align deal with */
        sinxos_text_align_t align = sinxos_obj_get_style_text_align(obj, SINXOS_PART_MAIN);
        if(align == SINXOS_TEXT_ALIGN_CENTER || align == SINXOS_TEXT_ALIGN_RIGHT) {
            int32_t align_ofs = 0;
            int32_t txts_w = is_first_line ? indent : 0;
            uint32_t i;
            for(i = 0; i < item_cnt; i++) {
                sinxos_snippet_t * pinfo = sinxos_get_snippet(i);
                txts_w = txts_w + pinfo->txt_w + pinfo->letter_space;
            }
            txts_w -= sinxos_get_snippet(item_cnt - 1)->letter_space;
            align_ofs = max_width > txts_w ? max_width - txts_w : 0;
            if(align == SINXOS_TEXT_ALIGN_CENTER) {
                align_ofs = align_ofs >> 1;
            }
            txt_pos.x += align_ofs;
        }

        /* draw line letters */
        uint32_t i;
        for(i = 0; i < item_cnt; i++) {
            sinxos_snippet_t * pinfo = sinxos_get_snippet(i);

            /* bidi deal with:todo */
            const char * bidi_txt = pinfo->txt;

            sinxos_point_t pos;
            pos.x = txt_pos.x;
            pos.y = txt_pos.y + max_line_h - pinfo->line_h - (max_baseline - pinfo->font->base_line);
            label_draw_dsc.color = sinxos_span_get_style_text_color(obj, pinfo->span);
            label_draw_dsc.opa = sinxos_span_get_style_text_opa(obj, pinfo->span);
            label_draw_dsc.font = sinxos_span_get_style_text_font(obj, pinfo->span);
            label_draw_dsc.blend_mode = sinxos_span_get_style_text_blend_mode(obj, pinfo->span);
            if(obj_opa < SINXOS_OPA_MAX) {
                label_draw_dsc.opa = SINXOS_OPA_MIX2(label_draw_dsc.opa, obj_opa);
            }
            uint32_t txt_bytes = pinfo->bytes;

            /* overflow */
            uint32_t dot_letter_w = 0;
            uint32_t dot_width = 0;
            if(ellipsis_valid) {
                dot_letter_w = sinxos_font_get_glyph_width(pinfo->font, '.', '.');
                dot_width = dot_letter_w * 3;
            }
            int32_t ellipsis_width = coords.x1 + max_width - dot_width;

            uint32_t j = 0;
            while(j < txt_bytes) {
                /* skip invalid fields */
                if(pos.x > clip_area.x2) {
                    break;
                }
                uint32_t letter      = _sinxos_text_encoded_next(bidi_txt, &j);
                uint32_t letter_next = _sinxos_text_encoded_next(&bidi_txt[j], NULL);
                int32_t letter_w = sinxos_font_get_glyph_width(pinfo->font, letter, letter_next);

                /* skip invalid fields */
                if(pos.x + letter_w + pinfo->letter_space < clip_area.x1) {
                    if(letter_w > 0) {
                        pos.x = pos.x + letter_w + pinfo->letter_space;
                    }
                    continue;
                }

                if(ellipsis_valid && pos.x + letter_w + pinfo->letter_space > ellipsis_width) {
                    for(int ell = 0; ell < 3; ell++) {
                        sinxos_draw_character(layer, &label_draw_dsc, &pos, '.');
                        pos.x = pos.x + dot_letter_w + pinfo->letter_space;
                    }
                    if(pos.x <= ellipsis_width) {
                        pos.x = ellipsis_width + 1;
                    }
                    break;
                }
                else {
                    sinxos_draw_character(layer, &label_draw_dsc, &pos, letter);
                    if(letter_w > 0) {
                        pos.x = pos.x + letter_w + pinfo->letter_space;
                    }
                }
            }

            /* draw decor */
            sinxos_text_decor_t decor = sinxos_span_get_style_text_decor(obj, pinfo->span);
            if(decor != SINXOS_TEXT_DECOR_NONE) {
                sinxos_draw_line_dsc_t line_dsc;
                sinxos_draw_line_dsc_init(&line_dsc);
                line_dsc.color = label_draw_dsc.color;
                line_dsc.width = label_draw_dsc.font->underline_thickness ? pinfo->font->underline_thickness : 1;
                line_dsc.opa = label_draw_dsc.opa;
                line_dsc.blend_mode = label_draw_dsc.blend_mode;

                if(decor & SINXOS_TEXT_DECOR_STRIKETHROUGH) {
                    int32_t y = pos.y + ((pinfo->line_h - line_space) >> 1)  + (line_dsc.width >> 1);
                    sinxos_point_precise_set(&line_dsc.p1, txt_pos.x, y);
                    sinxos_point_precise_set(&line_dsc.p2, pos.x, y);
                    sinxos_draw_line(layer, &line_dsc);
                }

                if(decor & SINXOS_TEXT_DECOR_UNDERLINE) {
                    int32_t y = pos.y + pinfo->line_h - line_space - pinfo->font->base_line - pinfo->font->underline_position;
                    sinxos_point_precise_set(&line_dsc.p1, txt_pos.x, y);
                    sinxos_point_precise_set(&line_dsc.p2, pos.x, y);
                    sinxos_draw_line(layer, &line_dsc);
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

static void refresh_self_size(sinxos_obj_t * obj)
{
    sinxos_textarea_t * spans = (sinxos_textarea_t *)obj;
    spans->refresh = 1;
    sinxos_obj_invalidate(obj);
    sinxos_obj_refresh_self_size(obj);
}


/**
 * PUBLIC FUNCTIONS
 */


sinxos_obj_t* sinxos_textarea_create(sinxos_obj_t* parent, int w, int h)
{
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_textarea_class, parent);
    sinxos_obj_class_init_obj(obj);
    
    sinxos_obj_set_width(obj, w);
    sinxos_obj_set_height(obj, h);

    sinxos_textarea_set_align(obj, SINXOS_TEXT_ALIGN_LEFT);
    sinxos_textarea_set_overflow(obj, SINXOS_SPAN_OVERFLOW_CLIP);
    sinxos_textarea_set_mode(obj, SINXOS_SPAN_MODE_BREAK);

    return obj;
}

void sinxos_textarea_set_indent(sinxos_obj_t* area, int indent)
{
    SINXOS_ASSERT_OBJ(area, MY_CLASS);
    sinxos_textarea_t * spans = (sinxos_textarea_t *)area;
    if(spans->indent == indent) return;

    spans->indent = indent;

    refresh_self_size(area);
}

sinxos_obj_t* sinxos_textarea_text_create(sinxos_obj_t* area, char* text)
{
    if(area == NULL) {
        return NULL;
    }

    SINXOS_ASSERT_OBJ(area, MY_CLASS);
    sinxos_textarea_t * spans = (sinxos_textarea_t *)area;
    sinxos_span_t* span = sinxos_ll_ins_tail(&spans->child_ll);
    assert(span);

    sinxos_style_init(&span->style);
    span->txt = (char *)"";
    span->spangroup = area;
    span->static_flag = 1;

    refresh_self_size(area);

    return (sinxos_obj_t*)span;
}

void sinxos_textarea_text_update(sinxos_obj_t* textobj, char* text)
{
    if(textobj == NULL || text == NULL) {
        return;
    }

    sinxos_span_t* span = (sinxos_span_t*)textobj;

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

void sinxos_textarea_text_set_color(sinxos_obj_t* obj, char* rgb)
{
    sinxos_span_t* span = (sinxos_span_t*)obj;

    strlist* rgblist = strsplit(rgb, ",");

    sinxos_return_if_not(rgblist->size == 3);

    int r = str2int(rgblist->data[0]);
    int g = str2int(rgblist->data[1]);
    int b = str2int(rgblist->data[2]);

    sinxos_color_t color = sinxos_color_make(r, g, b);

    sinxos_style_set_text_color(&span->style, color);
}

void sinxos_textarea_text_set_font_size(sinxos_obj_t* obj, int fontsize)
{
    sinxos_span_t* span = (sinxos_span_t*)obj;
    sinxos_font_t* font = sinxos_font_create(NULL, fontsize);

    sinxos_style_set_text_font(&span->style, font);
}

void sinxos_textarea_text_set_underline(sinxos_obj_t* obj, char* underline)
{
    sinxos_span_t* span = (sinxos_span_t*)obj;

    if(strequal(underline, "true"))
    {
        sinxos_style_set_text_decor(&span->style, SINXOS_TEXT_DECOR_UNDERLINE);
    }
    else if(strequal(underline, "false"))
    {
        sinxos_style_set_text_decor(&span->style, SINXOS_TEXT_DECOR_NONE);
    }
}

void sinxos_textarea_text_set_deleteline(sinxos_obj_t* obj, char* deleteline)
{
    sinxos_span_t* span = (sinxos_span_t*)obj;

    if(strequal(deleteline, "true"))
    {
        sinxos_style_set_text_decor(&span->style, SINXOS_TEXT_DECOR_STRIKETHROUGH);
    }
    else if(strequal(deleteline, "false"))
    {
        sinxos_style_set_text_decor(&span->style, SINXOS_TEXT_DECOR_NONE);
    }
}

#endif /*SINXOS_USE_TEXTAREA*/