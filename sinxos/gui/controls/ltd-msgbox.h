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


#include "sinxos/gui/ltd-gui.h"
#include "sinxos/gui/core/ltd-obj.h"


typedef struct {
    ltd_obj_t obj;
    ltd_obj_t * header;
    ltd_obj_t * content;
    ltd_obj_t * footer;
    ltd_obj_t * title;
} ltd_msgbox_t;

extern const ltd_obj_class_t ltd_msgbox_class;
extern const ltd_obj_class_t ltd_msgbox_header_class;
extern const ltd_obj_class_t ltd_msgbox_content_class;
extern const ltd_obj_class_t ltd_msgbox_footer_class;
extern const ltd_obj_class_t ltd_msgbox_header_button_class;
extern const ltd_obj_class_t ltd_msgbox_footer_button_class;
extern const ltd_obj_class_t ltd_msgbox_backdrop_class;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create an empty message box
 * @param parent        the parent of the message box
 * @return              the created message box
 */
ltd_obj_t * ltd_msgbox_create(ltd_obj_t * parent);

/**
 * Add title to the message box. It also creates a header for the title.
 * @param obj           pointer to a message box
 * @param title         the text of the tile
 * @return              the created title label
 */
ltd_obj_t * ltd_msgbox_add_title(ltd_obj_t * obj, const char * title);

/**
 * Add a button to the header of to the message box. It also creates a header.
 * @param obj           pointer to a message box
 * @param icon          the icon of the button
 * @return              the created button
 */
ltd_obj_t * ltd_msgbox_add_header_button(ltd_obj_t * obj, const char* text);

/**
 * Add a text to the content area of message box. Multiply texts will be created below each other.
 * @param obj           pointer to a message box
 * @param icon          the icon of the button
 * @return              the created button
 */
ltd_obj_t * ltd_msgbox_add_text(ltd_obj_t * obj, const char * text);

/**
 * Add a button to the footer of to the message box. It also creates a footer.
 * @param obj           pointer to a message box
 * @param text          the text of the button
 * @return              the created button
 */
ltd_obj_t * ltd_msgbox_add_footer_button(ltd_obj_t * obj, const char * text);

/**
 * Add a close button to the message box. It also create a header.
 * @param obj           pointer to a message box
 * @return              the created close button
 */
ltd_obj_t * ltd_msgbox_add_close_button(ltd_obj_t * obj);

/**
 * Get the header widget
 * @param obj           pointer to a message box
 * @return              the header, or NULL if not exists
 */
ltd_obj_t * ltd_msgbox_get_header(ltd_obj_t * obj);

/**
 * Get the footer widget
 * @param obj           pointer to a message box
 * @return              the footer, or NULL if not exists
 */
ltd_obj_t * ltd_msgbox_get_footer(ltd_obj_t * obj);

/**
 * Get the content widget
 * @param obj           pointer to a message box
 * @return              the content, or NULL if not exists
 */
ltd_obj_t * ltd_msgbox_get_content(ltd_obj_t * obj);

/**
 * Get the title label
 * @param obj           pointer to a message box
 * @return              the title, or NULL if not exists
 */
ltd_obj_t * ltd_msgbox_get_title(ltd_obj_t * obj);

/**
 * Close a message box
 * @param obj           pointer to a message box
 */
void ltd_msgbox_close(ltd_obj_t * mbox);

/**
 * Close a message box in the next call of the message box
 * @param obj           pointer to a message box
 */
void ltd_msgbox_close_async(ltd_obj_t * mbox);


#ifdef __cplusplus
} /*extern "C"*/
#endif
