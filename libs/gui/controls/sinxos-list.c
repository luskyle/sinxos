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
#include "sinxos/gui/controls/sinxos-text-private.h"
#include "sinxos/gui/controls/sinxos-image.h"
#include "sinxos/gui/controls/sinxos-button.h"
#include "sinxos/log/sinxos-log.h"
#include "sinxos/assert.h"
#include "sinxos/gui/controls/image-decoder/sinxos-gif-decoder.h"
#include "sinxos/gui/controls/sinxos-lottie.h"

#ifdef CONFIG_USE_LIST

const sinxos_obj_class_t sinxos_list_class = {
    .base_class = &sinxos_obj_class,
    .width_def = (CONFIG_DPI * 3) / 2,
    .height_def = CONFIG_DPI * 2,
    .name = "list",
};

const sinxos_obj_class_t sinxos_list_button_class = {
    .base_class = &sinxos_button_class,
    .width_def = SINXOS_PCT(100),
    .height_def = SINXOS_SIZE_CONTENT,
    .name = "list-btn",
};

const sinxos_obj_class_t sinxos_list_text_class = {
    .base_class = &sinxos_text_class,
    .width_def = SINXOS_PCT(100),
    .height_def = SINXOS_SIZE_CONTENT,
    .name = "list-text",
};


sinxos_obj_t* sinxos_list_create(sinxos_obj_t* parent, int w, int h, char* direction)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_list_class, parent);
    sinxos_obj_class_init_obj(obj);

    if(strequal(direction, "h"))
    {
        sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_ROW);
    }
    else
    {
        sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_COLUMN);
    }

    sinxos_obj_set_size(obj, w, h);

    return obj;
}

sinxos_obj_t * sinxos_list_create_simple(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_list_class, parent);
    sinxos_obj_class_init_obj(obj);
    sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_COLUMN);
    return obj;
}

sinxos_obj_t * sinxos_list_add_text(sinxos_obj_t * list, const char * txt)
{
    sinxos_return_null_if_not(list != NULL);
    SINXOS_LOG_INFO("begin");

    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_list_text_class, list);
    sinxos_obj_class_init_obj(obj);
    sinxos_text_set_text(obj, txt);
    return obj;
}

sinxos_obj_t * sinxos_list_add_button_simple(sinxos_obj_t * list, const void * icon, const char * txt)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_list_button_class, list);
    sinxos_obj_class_init_obj(obj);
    sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_ROW);

#ifdef CONFIG_USE_IMAGE
    if(icon) {
        sinxos_obj_t * img = sinxos_image_create(obj, icon);
    }
#endif

    if(txt) {
        sinxos_obj_t * label = sinxos_text_create(obj, txt);
        sinxos_text_set_long_mode(label, SINXOS_LABEL_LONG_SCROLL_CIRCULAR);
        sinxos_obj_set_flex_grow(label, 1);
    }

    return obj;
}

sinxos_obj_t * sinxos_list_add_button(sinxos_obj_t * list,
                                    char* direction,
                                    char* icon_src, int icon_w, int icon_h, char* icon_mode, 
                                    const char * txt)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_list_button_class, list);
    sinxos_obj_class_init_obj(obj);

    if(strequal(direction, "v"))
    {
        sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_COLUMN);
    }
    else
    {
        sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_ROW);
    }
    sinxos_obj_set_flex_align(obj, SINXOS_FLEX_ALIGN_START, SINXOS_FLEX_ALIGN_CENTER, 0);

#ifdef CONFIG_USE_IMAGE

    sinxos_obj_t* img = NULL;

    if(strendwith(icon_src, ".png") || strendwith(icon_src, ".jpg"))
    {
        img = sinxos_image_create(obj, icon_src);
    }
    else if(strendwith(icon_src, ".json"))
    {
        img = sinxos_lottie_create_from_file(obj, icon_w, icon_h, icon_src);
        sinxos_lottie_set_play_mode(img, SINXOS_RLOTTIE_CTRL_LOOP);
    }
    else if(strendwith(icon_src, ".gif"))
    {
        img = sinxos_gif_create(obj);
        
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

    if(txt) {
        sinxos_obj_t * label = sinxos_text_create(obj, txt);
        sinxos_text_set_long_mode(label, SINXOS_LABEL_LONG_SCROLL_CIRCULAR);
    }

    return obj;
}

const char * sinxos_list_get_button_text(sinxos_obj_t * list, sinxos_obj_t * btn)
{
    uint32_t i;
    for(i = 0; i < sinxos_obj_get_child_count(btn); i++) {
        sinxos_obj_t * child = sinxos_obj_get_child(btn, i);
        if(sinxos_obj_check_type(child, &sinxos_text_class)) {
            return sinxos_text_get_text(child);
        }
    }

    return "";
}

void sinxos_list_set_button_text(sinxos_obj_t * list, sinxos_obj_t * btn, const char * txt)
{
    uint32_t i;
    for(i = 0; i < sinxos_obj_get_child_count(btn); i++) {
        sinxos_obj_t * child = sinxos_obj_get_child(btn, i);
        if(sinxos_obj_check_type(child, &sinxos_text_class)) {
            sinxos_text_set_text(child, txt);
            return;
        }
    }
}

void sinxos_list_set_scrollable(sinxos_obj_t* list, char* scrollable)
{
    if(strequal(scrollable, "false"))
    {
        sinxos_obj_remove_flag(list, SINXOS_OBJ_FLAG_SCROLLABLE);
    }
    else if(strequal(scrollable, "true"))
    {
        sinxos_obj_add_flag(list, SINXOS_OBJ_FLAG_SCROLLABLE);
    }
}

#endif /*CONFIG_USE_LIST*/