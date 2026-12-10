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

#ifdef __cplusplus
extern "C" {
#endif

#include "sinxos/gui/ltd-gui.h"
#include "sinxos/gui/core/ltd-obj.h"
#include "sinxos/arch/stdarg.h"
#include "sinxos/gui/core/font/ltd-font.h"
#include "sinxos/gui/core/misc/ltd-misc-text.h"
#include "sinxos/gui/core/draw/ltd-draw.h"


/** Long mode behaviors. Used in 'lv_label_ext_t'*/
enum _ltd_text_long_mode_t {
    LTD_LABEL_LONG_WRAP,             /**< Keep the object width, wrap lines longer than object width and expand the object height*/
    LTD_LABEL_LONG_DOT,              /**< Keep the size and write dots at the end if the text is too long*/
    LTD_LABEL_LONG_SCROLL,           /**< Keep the size and roll the text back and forth*/
    LTD_LABEL_LONG_SCROLL_CIRCULAR,  /**< Keep the size and roll the text circularly*/
    LTD_LABEL_LONG_CLIP,             /**< Keep the size and clip the text out of it*/
};

typedef uint8_t ltd_text_long_mode_t;

extern const ltd_obj_class_t ltd_text_class;


/**
 * PUBLIC FUNCTIONS
 */


ltd_obj_t* ltd_text_create(ltd_obj_t* parent, const char* text);

/**
 * Set a new text for a label. Memory will be allocated to store the text by the label.
 * @param obj           pointer to a label object
 * @param text          '\0' terminated character string. NULL to refresh with the current text.
 */
void ltd_text_set_text(ltd_obj_t * obj, const char * text);

/**
 * Get the text of a label
 * @param obj       pointer to a label object
 * @return          the text of the label
 */
char * ltd_text_get_text(const ltd_obj_t * obj);

/**
 * Set a new formatted text for a label. Memory will be allocated to store the text by the label.
 * @param obj           pointer to a label object
 * @param fmt           `printf`-like format
 * @example ltd_text_set_text_fmt(label1, "%d user", user_num);
 */
void ltd_text_set_text_fmt(ltd_obj_t * obj, const char * fmt, ...) LTD_FORMAT_ATTRIBUTE(2, 3);

void ltd_text_set_color(ltd_obj_t* obj, char* rgb);

void ltd_text_set_font_size(ltd_obj_t* obj, int fontsize);


#ifdef __cplusplus
} /*extern "C"*/
#endif