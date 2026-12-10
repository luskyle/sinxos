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

#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/arch/stdarg.h"
#include "sinxos/gui/core/font/sinxos-font.h"
#include "sinxos/gui/core/misc/sinxos-misc-text.h"
#include "sinxos/gui/core/draw/sinxos-draw.h"


/** Long mode behaviors. Used in 'lv_label_ext_t'*/
enum _sinxos_text_long_mode_t {
    SINXOS_LABEL_LONG_WRAP,             /**< Keep the object width, wrap lines longer than object width and expand the object height*/
    SINXOS_LABEL_LONG_DOT,              /**< Keep the size and write dots at the end if the text is too long*/
    SINXOS_LABEL_LONG_SCROLL,           /**< Keep the size and roll the text back and forth*/
    SINXOS_LABEL_LONG_SCROLL_CIRCULAR,  /**< Keep the size and roll the text circularly*/
    SINXOS_LABEL_LONG_CLIP,             /**< Keep the size and clip the text out of it*/
};

typedef uint8_t sinxos_text_long_mode_t;

extern const sinxos_obj_class_t sinxos_text_class;


/**
 * PUBLIC FUNCTIONS
 */


sinxos_obj_t* sinxos_text_create(sinxos_obj_t* parent, const char* text);

/**
 * Set a new text for a label. Memory will be allocated to store the text by the label.
 * @param obj           pointer to a label object
 * @param text          '\0' terminated character string. NULL to refresh with the current text.
 */
void sinxos_text_set_text(sinxos_obj_t * obj, const char * text);

/**
 * Get the text of a label
 * @param obj       pointer to a label object
 * @return          the text of the label
 */
char * sinxos_text_get_text(const sinxos_obj_t * obj);

/**
 * Set a new formatted text for a label. Memory will be allocated to store the text by the label.
 * @param obj           pointer to a label object
 * @param fmt           `printf`-like format
 * @example sinxos_text_set_text_fmt(label1, "%d user", user_num);
 */
void sinxos_text_set_text_fmt(sinxos_obj_t * obj, const char * fmt, ...) SINXOS_FORMAT_ATTRIBUTE(2, 3);

void sinxos_text_set_color(sinxos_obj_t* obj, char* rgb);

void sinxos_text_set_font_size(sinxos_obj_t* obj, int fontsize);


#ifdef __cplusplus
} /*extern "C"*/
#endif