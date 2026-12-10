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

#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/core/sinxos-obj.h"


typedef struct {
    sinxos_obj_t obj;
    sinxos_obj_t * header;
    sinxos_obj_t * content;
    sinxos_obj_t * footer;
    sinxos_obj_t * title;
} sinxos_msgbox_t;

extern const sinxos_obj_class_t sinxos_msgbox_class;
extern const sinxos_obj_class_t sinxos_msgbox_header_class;
extern const sinxos_obj_class_t sinxos_msgbox_content_class;
extern const sinxos_obj_class_t sinxos_msgbox_footer_class;
extern const sinxos_obj_class_t sinxos_msgbox_header_button_class;
extern const sinxos_obj_class_t sinxos_msgbox_footer_button_class;
extern const sinxos_obj_class_t sinxos_msgbox_backdrop_class;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create an empty message box
 * @param parent        the parent of the message box
 * @return              the created message box
 */
sinxos_obj_t * sinxos_msgbox_create(sinxos_obj_t * parent);

/**
 * Add title to the message box. It also creates a header for the title.
 * @param obj           pointer to a message box
 * @param title         the text of the tile
 * @return              the created title label
 */
sinxos_obj_t * sinxos_msgbox_add_title(sinxos_obj_t * obj, const char * title);

/**
 * Add a button to the header of to the message box. It also creates a header.
 * @param obj           pointer to a message box
 * @param icon          the icon of the button
 * @return              the created button
 */
sinxos_obj_t * sinxos_msgbox_add_header_button(sinxos_obj_t * obj, const char* text);

/**
 * Add a text to the content area of message box. Multiply texts will be created below each other.
 * @param obj           pointer to a message box
 * @param icon          the icon of the button
 * @return              the created button
 */
sinxos_obj_t * sinxos_msgbox_add_text(sinxos_obj_t * obj, const char * text);

/**
 * Add a button to the footer of to the message box. It also creates a footer.
 * @param obj           pointer to a message box
 * @param text          the text of the button
 * @return              the created button
 */
sinxos_obj_t * sinxos_msgbox_add_footer_button(sinxos_obj_t * obj, const char * text);

/**
 * Add a close button to the message box. It also create a header.
 * @param obj           pointer to a message box
 * @return              the created close button
 */
sinxos_obj_t * sinxos_msgbox_add_close_button(sinxos_obj_t * obj);

/**
 * Get the header widget
 * @param obj           pointer to a message box
 * @return              the header, or NULL if not exists
 */
sinxos_obj_t * sinxos_msgbox_get_header(sinxos_obj_t * obj);

/**
 * Get the footer widget
 * @param obj           pointer to a message box
 * @return              the footer, or NULL if not exists
 */
sinxos_obj_t * sinxos_msgbox_get_footer(sinxos_obj_t * obj);

/**
 * Get the content widget
 * @param obj           pointer to a message box
 * @return              the content, or NULL if not exists
 */
sinxos_obj_t * sinxos_msgbox_get_content(sinxos_obj_t * obj);

/**
 * Get the title label
 * @param obj           pointer to a message box
 * @return              the title, or NULL if not exists
 */
sinxos_obj_t * sinxos_msgbox_get_title(sinxos_obj_t * obj);

/**
 * Close a message box
 * @param obj           pointer to a message box
 */
void sinxos_msgbox_close(sinxos_obj_t * mbox);

/**
 * Close a message box in the next call of the message box
 * @param obj           pointer to a message box
 */
void sinxos_msgbox_close_async(sinxos_obj_t * mbox);


#ifdef __cplusplus
} /*extern "C"*/
#endif
