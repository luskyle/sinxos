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

#include "sinxos/gui/controls/sinxos-list.h"
#include "sinxos/gui/core/sinxos-display.h"
#include "sinxos/gui/controls/sinxos-flex.h"
#include "sinxos/gui/controls/sinxos-text.h"
#include "sinxos/gui/controls/sinxos-image.h"
#include "sinxos/gui/controls/sinxos-button.h"
#include "sinxos/gui/controls/sinxos-image.h"
#include "sinxos/log/sinxos-log.h"

#ifdef CONFIG_USE_TEXT_ACTION_ROW

const sinxos_obj_class_t sinxos_text_row_class = {
    .base_class = &sinxos_button_class,
    .width_def = 400,
    .height_def = SINXOS_SIZE_CONTENT,
    .name = "text-row",
};

const sinxos_obj_class_t sinxos_text_row_title_class = {
    .base_class = &sinxos_text_class,
    .width_def = SINXOS_SIZE_CONTENT,
    .height_def = SINXOS_SIZE_CONTENT,
    .name = "text-row-title",
};

const sinxos_obj_class_t sinxos_text_row_text_class = {
    .base_class = &sinxos_text_class,
    .width_def = SINXOS_PCT(20),
    .height_def = SINXOS_SIZE_CONTENT,
    .name = "text-row-text",
};


sinxos_obj_t* sinxos_text_row_create(sinxos_obj_t* parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_text_row_class, parent);
    sinxos_obj_class_init_obj(obj);
    sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_ROW);
    sinxos_obj_set_flex_align(obj, SINXOS_FLEX_ALIGN_START, SINXOS_FLEX_ALIGN_CENTER, 0);
    sinxos_obj_set_style_pad_column(obj, 20, 0);

    return obj;
}

void sinxos_text_row_set_image_simple(sinxos_obj_t * btn, const void * icon)
{
#ifdef CONFIG_USE_IMAGE
    if(icon) {
        sinxos_obj_t * img = sinxos_image_create(btn, icon);
    }
#endif
}

void sinxos_text_row_set_image(sinxos_obj_t* btn, char* icon_src, int icon_w, int icon_h, char* icon_mode)
{
#ifdef CONFIG_USE_IMAGE

    sinxos_obj_t* img = NULL;

    if(strendwith(icon_src, ".png") || strendwith(icon_src, ".jpg"))
    {
        img = sinxos_image_create(btn, icon_src);
    }
    else if(strendwith(icon_src, ".json"))
    {
        img = sinxos_lottie_create_from_file(btn, icon_w, icon_h, icon_src);
        sinxos_lottie_set_play_mode(img, SINXOS_RLOTTIE_CTRL_LOOP);
    }
    else if(strendwith(icon_src, ".gif"))
    {
        img = sinxos_gif_create(btn);
        
        char driver_path[3] = {
            SINXOS_FS_STDIO_LETTER,
            ':',
            '\0'
        };

        char* src_path = strcat(driver_path, icon_src);
        sinxos_gif_set_src(img, src_path);
    }

    if(img != NULL)
    {
        sinxos_image_set_size(img, icon_w, icon_h, icon_mode);
    }
#endif
}

void sinxos_text_row_set_title(sinxos_obj_t* btn, char* title)
{
    if(title) {
        sinxos_obj_t* label = sinxos_text_create(btn, title);
        sinxos_text_set_long_mode(label, SINXOS_LABEL_LONG_WRAP);
        sinxos_obj_set_flex_grow(label, 2);
    }
}

void sinxos_text_row_set_text(sinxos_obj_t* btn, char* text)
{
    if(text) {

        sinxos_obj_t* label = sinxos_obj_class_create_obj(&sinxos_text_row_text_class, btn);
        sinxos_obj_class_init_obj(label);

        sinxos_text_set_text(label, text);
        sinxos_text_set_long_mode(label, SINXOS_LABEL_LONG_WRAP);
        sinxos_obj_set_flex_grow(label, 2);
        sinxos_obj_set_style_text_align(label, SINXOS_TEXT_ALIGN_RIGHT, 0);
    }
}

#endif /*CONFIG_USE_TEXT_ACTION_ROW*/