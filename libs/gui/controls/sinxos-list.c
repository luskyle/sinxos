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
#include "sinxos/gui/controls/ltd-text-private.h"
#include "sinxos/gui/controls/ltd-image.h"
#include "sinxos/gui/controls/ltd-button.h"
#include "sinxos/log/ltd-log.h"
#include "sinxos/assert.h"
#include "sinxos/gui/controls/image-decoder/ltd-gif-decoder.h"
#include "sinxos/gui/controls/ltd-lottie.h"

#ifdef CONFIG_USE_LIST

const ltd_obj_class_t ltd_list_class = {
    .base_class = &ltd_obj_class,
    .width_def = (CONFIG_DPI * 3) / 2,
    .height_def = CONFIG_DPI * 2,
    .name = "list",
};

const ltd_obj_class_t ltd_list_button_class = {
    .base_class = &ltd_button_class,
    .width_def = LTD_PCT(100),
    .height_def = LTD_SIZE_CONTENT,
    .name = "list-btn",
};

const ltd_obj_class_t ltd_list_text_class = {
    .base_class = &ltd_text_class,
    .width_def = LTD_PCT(100),
    .height_def = LTD_SIZE_CONTENT,
    .name = "list-text",
};


ltd_obj_t* ltd_list_create(ltd_obj_t* parent, int w, int h, char* direction)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_list_class, parent);
    ltd_obj_class_init_obj(obj);

    if(strequal(direction, "h"))
    {
        ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_ROW);
    }
    else
    {
        ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_COLUMN);
    }

    ltd_obj_set_size(obj, w, h);

    return obj;
}

ltd_obj_t * ltd_list_create_simple(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_list_class, parent);
    ltd_obj_class_init_obj(obj);
    ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_COLUMN);
    return obj;
}

ltd_obj_t * ltd_list_add_text(ltd_obj_t * list, const char * txt)
{
    ltd_return_null_if_not(list != NULL);
    LTD_LOG_INFO("begin");

    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_list_text_class, list);
    ltd_obj_class_init_obj(obj);
    ltd_text_set_text(obj, txt);
    return obj;
}

ltd_obj_t * ltd_list_add_button_simple(ltd_obj_t * list, const void * icon, const char * txt)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_list_button_class, list);
    ltd_obj_class_init_obj(obj);
    ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_ROW);

#ifdef CONFIG_USE_IMAGE
    if(icon) {
        ltd_obj_t * img = ltd_image_create(obj, icon);
    }
#endif

    if(txt) {
        ltd_obj_t * label = ltd_text_create(obj, txt);
        ltd_text_set_long_mode(label, LTD_LABEL_LONG_SCROLL_CIRCULAR);
        ltd_obj_set_flex_grow(label, 1);
    }

    return obj;
}

ltd_obj_t * ltd_list_add_button(ltd_obj_t * list,
                                    char* direction,
                                    char* icon_src, int icon_w, int icon_h, char* icon_mode, 
                                    const char * txt)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_list_button_class, list);
    ltd_obj_class_init_obj(obj);

    if(strequal(direction, "v"))
    {
        ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_COLUMN);
    }
    else
    {
        ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_ROW);
    }
    ltd_obj_set_flex_align(obj, LTD_FLEX_ALIGN_START, LTD_FLEX_ALIGN_CENTER, 0);

#ifdef CONFIG_USE_IMAGE

    ltd_obj_t* img = NULL;

    if(strendwith(icon_src, ".png") || strendwith(icon_src, ".jpg"))
    {
        img = ltd_image_create(obj, icon_src);
    }
    else if(strendwith(icon_src, ".json"))
    {
        img = ltd_lottie_create_from_file(obj, icon_w, icon_h, icon_src);
        ltd_lottie_set_play_mode(img, LTD_RLOTTIE_CTRL_LOOP);
    }
    else if(strendwith(icon_src, ".gif"))
    {
        img = ltd_gif_create(obj);
        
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

    if(txt) {
        ltd_obj_t * label = ltd_text_create(obj, txt);
        ltd_text_set_long_mode(label, LTD_LABEL_LONG_SCROLL_CIRCULAR);
    }

    return obj;
}

const char * ltd_list_get_button_text(ltd_obj_t * list, ltd_obj_t * btn)
{
    uint32_t i;
    for(i = 0; i < ltd_obj_get_child_count(btn); i++) {
        ltd_obj_t * child = ltd_obj_get_child(btn, i);
        if(ltd_obj_check_type(child, &ltd_text_class)) {
            return ltd_text_get_text(child);
        }
    }

    return "";
}

void ltd_list_set_button_text(ltd_obj_t * list, ltd_obj_t * btn, const char * txt)
{
    uint32_t i;
    for(i = 0; i < ltd_obj_get_child_count(btn); i++) {
        ltd_obj_t * child = ltd_obj_get_child(btn, i);
        if(ltd_obj_check_type(child, &ltd_text_class)) {
            ltd_text_set_text(child, txt);
            return;
        }
    }
}

void ltd_list_set_scrollable(ltd_obj_t* list, char* scrollable)
{
    if(strequal(scrollable, "false"))
    {
        ltd_obj_remove_flag(list, LTD_OBJ_FLAG_SCROLLABLE);
    }
    else if(strequal(scrollable, "true"))
    {
        ltd_obj_add_flag(list, LTD_OBJ_FLAG_SCROLLABLE);
    }
}

#endif /*CONFIG_USE_LIST*/