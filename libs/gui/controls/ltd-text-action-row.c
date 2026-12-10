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

#include "sinxos/gui/controls/ltd-list.h"
#include "sinxos/gui/core/ltd-display.h"
#include "sinxos/gui/controls/ltd-flex.h"
#include "sinxos/gui/controls/ltd-text.h"
#include "sinxos/gui/controls/ltd-image.h"
#include "sinxos/gui/controls/ltd-button.h"
#include "sinxos/gui/controls/ltd-image.h"
#include "sinxos/log/ltd-log.h"

#ifdef CONFIG_USE_TEXT_ACTION_ROW

const ltd_obj_class_t ltd_text_row_class = {
    .base_class = &ltd_button_class,
    .width_def = 400,
    .height_def = LTD_SIZE_CONTENT,
    .name = "text-row",
};

const ltd_obj_class_t ltd_text_row_title_class = {
    .base_class = &ltd_text_class,
    .width_def = LTD_SIZE_CONTENT,
    .height_def = LTD_SIZE_CONTENT,
    .name = "text-row-title",
};

const ltd_obj_class_t ltd_text_row_text_class = {
    .base_class = &ltd_text_class,
    .width_def = LTD_PCT(20),
    .height_def = LTD_SIZE_CONTENT,
    .name = "text-row-text",
};


ltd_obj_t* ltd_text_row_create(ltd_obj_t* parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_text_row_class, parent);
    ltd_obj_class_init_obj(obj);
    ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_ROW);
    ltd_obj_set_flex_align(obj, LTD_FLEX_ALIGN_START, LTD_FLEX_ALIGN_CENTER, 0);
    ltd_obj_set_style_pad_column(obj, 20, 0);

    return obj;
}

void ltd_text_row_set_image_simple(ltd_obj_t * btn, const void * icon)
{
#ifdef CONFIG_USE_IMAGE
    if(icon) {
        ltd_obj_t * img = ltd_image_create(btn, icon);
    }
#endif
}

void ltd_text_row_set_image(ltd_obj_t* btn, char* icon_src, int icon_w, int icon_h, char* icon_mode)
{
#ifdef CONFIG_USE_IMAGE

    ltd_obj_t* img = NULL;

    if(strendwith(icon_src, ".png") || strendwith(icon_src, ".jpg"))
    {
        img = ltd_image_create(btn, icon_src);
    }
    else if(strendwith(icon_src, ".json"))
    {
        img = ltd_lottie_create_from_file(btn, icon_w, icon_h, icon_src);
        ltd_lottie_set_play_mode(img, LTD_RLOTTIE_CTRL_LOOP);
    }
    else if(strendwith(icon_src, ".gif"))
    {
        img = ltd_gif_create(btn);
        
        char driver_path[3] = {
            LTD_FS_STDIO_LETTER,
            ':',
            '\0'
        };

        char* src_path = strcat(driver_path, icon_src);
        ltd_gif_set_src(img, src_path);
    }

    if(img != NULL)
    {
        ltd_image_set_size(img, icon_w, icon_h, icon_mode);
    }
#endif
}

void ltd_text_row_set_title(ltd_obj_t* btn, char* title)
{
    if(title) {
        ltd_obj_t* label = ltd_text_create(btn, title);
        ltd_text_set_long_mode(label, LTD_LABEL_LONG_WRAP);
        ltd_obj_set_flex_grow(label, 2);
    }
}

void ltd_text_row_set_text(ltd_obj_t* btn, char* text)
{
    if(text) {

        ltd_obj_t* label = ltd_obj_class_create_obj(&ltd_text_row_text_class, btn);
        ltd_obj_class_init_obj(label);

        ltd_text_set_text(label, text);
        ltd_text_set_long_mode(label, LTD_LABEL_LONG_WRAP);
        ltd_obj_set_flex_grow(label, 2);
        ltd_obj_set_style_text_align(label, LTD_TEXT_ALIGN_RIGHT, 0);
    }
}

#endif /*CONFIG_USE_TEXT_ACTION_ROW*/