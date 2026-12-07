/*************************************************************************************
* 
* LGPL Licence
* 
* Copyright (C) 2024-2029 luzhanhui, BOE. All right reserved.
*
* leetide-ext-gui is free software: you can redistribute it and/or modify 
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
* with leetide-ext-gui. If not, see <https://www.gnu.org/licenses/>.
*
*************************************************************************************/

#pragma once

#include "ltdos/gui/ltd-gui.h"
#include "ltdos/gui/core/ltd-obj.h"

/*A line text can contain maximum num of span descriptor */
#define CONFIG_SPAN_SNIPPET_STACK_SIZE 64


typedef struct _ltd_span_t{
    ltd_obj_t obj;
    char * txt;             /* a pointer to display text */
    ltd_obj_t * spangroup;   /* a pointer to spangroup */
    ltd_style_t style;       /* display text style */
    uint32_t static_flag : 1;/* the text is static flag */
} ltd_span_t;

/** Data of label*/
typedef struct {
    ltd_obj_t obj;
    int32_t lines;
    int32_t indent;      /* first line indent */
    int32_t cache_w;     /* the cache automatically calculates the width */
    int32_t cache_h;     /* similar cache_w */
    ltd_ll_t  child_ll;
    uint32_t mode : 2;       /* details see ltd_span_mode_t */
    uint32_t overflow : 1;   /* details see ltd_span_overflow_t */
    uint32_t refresh : 1;    /* the spangroup need refresh cache_w and cache_h */
} ltd_textarea_t;

typedef struct {
    ltd_span_t * span;
    const char * txt;
    const ltd_font_t * font;
    uint32_t   bytes;
    int32_t txt_w;
    int32_t line_h;
    int32_t letter_space;
} ltd_snippet_t;

struct _snippet_stack {
    ltd_snippet_t    stack[CONFIG_SPAN_SNIPPET_STACK_SIZE];
    uint32_t        index;
};

enum _lv_span_mode_t {
    LTD_SPAN_MODE_FIXED,     /**< fixed the obj size*/
    LTD_SPAN_MODE_EXPAND,    /**< Expand the object size to the text size*/
    LTD_SPAN_MODE_BREAK,     /**< Keep width, break the too long lines and expand height*/
    _LTD_SPAN_MODE_LAST      /**< Fence member*/
};

typedef uint32_t ltd_span_mode_t;

enum _lv_span_overflow_t {
    LTD_SPAN_OVERFLOW_CLIP,
    LTD_SPAN_OVERFLOW_ELLIPSIS,
    _LTD_SPAN_OVERFLOW_LAST,  /**< Fence member*/
};

typedef uint32_t ltd_span_overflow_t;


void ltd_span_stack_init(void);
void ltd_span_stack_deinit(void);


/**
 * Set a static text. It will not be saved by the span so the 'text' variable
 * has to be 'alive' while the span exist.
 * @param span  pointer to a span.
 * @param text  pointer to a text.
 */
void ltd_span_set_text_static(ltd_obj_t * span, const char * text);

/**
 * Set maximum lines of the spangroup.
 * @param obj       pointer to a spangroup object.
 * @param lines     max lines that can be displayed in LTD_SPAN_MODE_BREAK mode. < 0 means no limit.
 */
void ltd_textarea_set_max_lines(ltd_obj_t * obj, int32_t lines);

/*=====================
 * Getter functions
 *====================*/

/**
 * Get a spangroup child by its index.
 *
 * @param obj   The spangroup object
 * @param id    the index of the child.
 *              0: the oldest (firstly created) child
 *              1: the second oldest
 *              child count-1: the youngest
 *              -1: the youngest
 *              -2: the second youngest
 * @return      The child span at index `id`, or NULL if the ID does not exist
 */
ltd_obj_t * ltd_textarea_get_child(const ltd_obj_t * obj, int32_t id);

/**
 * Get number of spans
 * @param obj   the spangroup object to get the child count of.
 * @return      the span count of the spangroup.
 */
uint32_t ltd_textarea_get_span_count(const ltd_obj_t * obj);

/**
 * Get the align of the spangroup.
 * @param obj   pointer to a spangroup object.
 * @return      the align value.
 */
ltd_text_align_t ltd_textarea_get_align(ltd_obj_t * obj);

/**
 * Get the overflow of the spangroup.
 * @param obj   pointer to a spangroup object.
 * @return      the overflow value.
 */
ltd_span_overflow_t ltd_textarea_get_overflow(ltd_obj_t * obj);

/**
 * Get the indent of the spangroup.
 * @param obj   pointer to a spangroup object.
 * @return      the indent value.
 */
int32_t ltd_textarea_get_indent(ltd_obj_t * obj);

/**
 * Get the mode of the spangroup.
 * @param obj   pointer to a spangroup object.
 */
ltd_span_mode_t ltd_textarea_get_mode(ltd_obj_t * obj);

/**
 * Get maximum lines of the spangroup.
 * @param obj   pointer to a spangroup object.
 * @return      the max lines value.
 */
int32_t ltd_textarea_get_max_lines(ltd_obj_t * obj);

/**
 * Get max line height of all span in the spangroup.
 * @param obj   pointer to a spangroup object.
 */
int32_t ltd_textarea_get_max_line_height(ltd_obj_t * obj);

/**
 * Get the text content width when all span of spangroup on a line.
 * @param obj       pointer to a spangroup object.
 * @param max_width if text content width >= max_width, return max_width
 * to reduce computation, if max_width == 0, returns the text content width.
 * @return text     content width or max_width.
 */
uint32_t ltd_textarea_get_expand_width(ltd_obj_t * obj, uint32_t max_width);

/**
 * Get the text content height with width fixed.
 * @param obj       pointer to a spangroup object.
 * @param width     the width of the span group.

 */
int32_t ltd_textarea_get_expand_height(ltd_obj_t * obj, int32_t width);

/**
 * Update the mode of the spangroup.
 * @param obj   pointer to a spangroup object.
 */
void ltd_textarea_refr_mode(ltd_obj_t * obj);

/**
 * Set the mode of the spangroup.
 * @param obj       pointer to a spangroup object.
 * @param mode      see ltd_span_mode_t for details.
 */
void ltd_textarea_set_mode(ltd_obj_t * obj, ltd_span_mode_t mode);

/**
 * Remove the span from the spangroup and free memory.
 * @param obj   pointer to a spangroup object.
 * @param span  pointer to a span.
 */
void ltd_textarea_delete_span(ltd_obj_t * obj, ltd_obj_t * span);

/**
 * Set the align of the spangroup.
 * @param obj   pointer to a spangroup object.
 * @param align see ltd_text_align_t for details.
 */
void ltd_textarea_set_align(ltd_obj_t * obj, ltd_text_align_t align);

/**
 * Set the overflow of the spangroup.
 * @param obj       pointer to a spangroup object.
 * @param overflow  see ltd_span_overflow_t for details.
 */
void ltd_textarea_set_overflow(ltd_obj_t * obj, ltd_span_overflow_t overflow);