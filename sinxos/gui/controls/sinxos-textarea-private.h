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

#pragma once

#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/core/sinxos-obj.h"

/*A line text can contain maximum num of span descriptor */
#define CONFIG_SPAN_SNIPPET_STACK_SIZE 64


typedef struct _sinxos_span_t{
    sinxos_obj_t obj;
    char * txt;             /* a pointer to display text */
    sinxos_obj_t * spangroup;   /* a pointer to spangroup */
    sinxos_style_t style;       /* display text style */
    uint32_t static_flag : 1;/* the text is static flag */
} sinxos_span_t;

/** Data of label*/
typedef struct {
    sinxos_obj_t obj;
    int32_t lines;
    int32_t indent;      /* first line indent */
    int32_t cache_w;     /* the cache automatically calculates the width */
    int32_t cache_h;     /* similar cache_w */
    sinxos_ll_t  child_ll;
    uint32_t mode : 2;       /* details see sinxos_span_mode_t */
    uint32_t overflow : 1;   /* details see sinxos_span_overflow_t */
    uint32_t refresh : 1;    /* the spangroup need refresh cache_w and cache_h */
} sinxos_textarea_t;

typedef struct {
    sinxos_span_t * span;
    const char * txt;
    const sinxos_font_t * font;
    uint32_t   bytes;
    int32_t txt_w;
    int32_t line_h;
    int32_t letter_space;
} sinxos_snippet_t;

struct _snippet_stack {
    sinxos_snippet_t    stack[CONFIG_SPAN_SNIPPET_STACK_SIZE];
    uint32_t        index;
};

enum _lv_span_mode_t {
    SINXOS_SPAN_MODE_FIXED,     /**< fixed the obj size*/
    SINXOS_SPAN_MODE_EXPAND,    /**< Expand the object size to the text size*/
    SINXOS_SPAN_MODE_BREAK,     /**< Keep width, break the too long lines and expand height*/
    _SINXOS_SPAN_MODE_LAST      /**< Fence member*/
};

typedef uint32_t sinxos_span_mode_t;

enum _lv_span_overflow_t {
    SINXOS_SPAN_OVERFLOW_CLIP,
    SINXOS_SPAN_OVERFLOW_ELLIPSIS,
    _SINXOS_SPAN_OVERFLOW_LAST,  /**< Fence member*/
};

typedef uint32_t sinxos_span_overflow_t;


void sinxos_span_stack_init(void);
void sinxos_span_stack_deinit(void);


/**
 * Set a static text. It will not be saved by the span so the 'text' variable
 * has to be 'alive' while the span exist.
 * @param span  pointer to a span.
 * @param text  pointer to a text.
 */
void sinxos_span_set_text_static(sinxos_obj_t * span, const char * text);

/**
 * Set maximum lines of the spangroup.
 * @param obj       pointer to a spangroup object.
 * @param lines     max lines that can be displayed in SINXOS_SPAN_MODE_BREAK mode. < 0 means no limit.
 */
void sinxos_textarea_set_max_lines(sinxos_obj_t * obj, int32_t lines);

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
sinxos_obj_t * sinxos_textarea_get_child(const sinxos_obj_t * obj, int32_t id);

/**
 * Get number of spans
 * @param obj   the spangroup object to get the child count of.
 * @return      the span count of the spangroup.
 */
uint32_t sinxos_textarea_get_span_count(const sinxos_obj_t * obj);

/**
 * Get the align of the spangroup.
 * @param obj   pointer to a spangroup object.
 * @return      the align value.
 */
sinxos_text_align_t sinxos_textarea_get_align(sinxos_obj_t * obj);

/**
 * Get the overflow of the spangroup.
 * @param obj   pointer to a spangroup object.
 * @return      the overflow value.
 */
sinxos_span_overflow_t sinxos_textarea_get_overflow(sinxos_obj_t * obj);

/**
 * Get the indent of the spangroup.
 * @param obj   pointer to a spangroup object.
 * @return      the indent value.
 */
int32_t sinxos_textarea_get_indent(sinxos_obj_t * obj);

/**
 * Get the mode of the spangroup.
 * @param obj   pointer to a spangroup object.
 */
sinxos_span_mode_t sinxos_textarea_get_mode(sinxos_obj_t * obj);

/**
 * Get maximum lines of the spangroup.
 * @param obj   pointer to a spangroup object.
 * @return      the max lines value.
 */
int32_t sinxos_textarea_get_max_lines(sinxos_obj_t * obj);

/**
 * Get max line height of all span in the spangroup.
 * @param obj   pointer to a spangroup object.
 */
int32_t sinxos_textarea_get_max_line_height(sinxos_obj_t * obj);

/**
 * Get the text content width when all span of spangroup on a line.
 * @param obj       pointer to a spangroup object.
 * @param max_width if text content width >= max_width, return max_width
 * to reduce computation, if max_width == 0, returns the text content width.
 * @return text     content width or max_width.
 */
uint32_t sinxos_textarea_get_expand_width(sinxos_obj_t * obj, uint32_t max_width);

/**
 * Get the text content height with width fixed.
 * @param obj       pointer to a spangroup object.
 * @param width     the width of the span group.

 */
int32_t sinxos_textarea_get_expand_height(sinxos_obj_t * obj, int32_t width);

/**
 * Update the mode of the spangroup.
 * @param obj   pointer to a spangroup object.
 */
void sinxos_textarea_refr_mode(sinxos_obj_t * obj);

/**
 * Set the mode of the spangroup.
 * @param obj       pointer to a spangroup object.
 * @param mode      see sinxos_span_mode_t for details.
 */
void sinxos_textarea_set_mode(sinxos_obj_t * obj, sinxos_span_mode_t mode);

/**
 * Remove the span from the spangroup and free memory.
 * @param obj   pointer to a spangroup object.
 * @param span  pointer to a span.
 */
void sinxos_textarea_delete_span(sinxos_obj_t * obj, sinxos_obj_t * span);

/**
 * Set the align of the spangroup.
 * @param obj   pointer to a spangroup object.
 * @param align see sinxos_text_align_t for details.
 */
void sinxos_textarea_set_align(sinxos_obj_t * obj, sinxos_text_align_t align);

/**
 * Set the overflow of the spangroup.
 * @param obj       pointer to a spangroup object.
 * @param overflow  see sinxos_span_overflow_t for details.
 */
void sinxos_textarea_set_overflow(sinxos_obj_t * obj, sinxos_span_overflow_t overflow);