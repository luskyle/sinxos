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

#include "sinxos/gui/controls/ltd-button.h"
#include "sinxos/gui/controls/ltd-image.h"
#include "sinxos/gui/controls/ltd-button-private.h"
#include "sinxos/gui/controls/image-decoder/ltd-gif-decoder.h"
#include "sinxos/gui/controls/ltd-lottie.h"
#include "sinxos/gui/controls/ltd-text.h"

#ifdef CONFIG_USE_BUTTON

#define MY_CLASS &ltd_button_class

static void ltd_button_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);

const ltd_obj_class_t ltd_button_class  = {
    .constructor_cb = ltd_button_constructor,
    .width_def = LTD_SIZE_CONTENT,
    .height_def = LTD_SIZE_CONTENT,
    .group_def = LTD_OBJ_CLASS_GROUP_DEF_TRUE,
    .instance_size = sizeof(ltd_button_t),
    .base_class = &ltd_obj_class,
    .name = "btn",
};

static void ltd_button_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_SCROLLABLE);
    ltd_obj_add_flag(obj, LTD_OBJ_FLAG_SCROLL_ON_FOCUS);

    LTD_TRACE_OBJ_CREATE("finished");
}


static void ltd_button_style_init(ltd_style_t *style, int bgcolor, int color)
{
    ltd_color_t bgcolor_obj = ltd_get_color_from_hex(bgcolor);
    ltd_color_t color_obj = ltd_get_color_from_hex(color);

    ltd_style_set_bg_color(style, bgcolor_obj);
    ltd_style_set_border_width(style, 1);
    ltd_style_set_border_color(style, bgcolor_obj);
    ltd_style_set_border_opa(style, LTD_OPA_20);
    ltd_style_set_text_color(style, color_obj);
}

ltd_style_t* get_primary_style_from_level(int level)
{
    ltd_style_t *style = (ltd_style_t *)malloc(sizeof(ltd_style_t));
    ltd_style_init(style);

    switch (level)
    {
    case GUI_BRAND_COLOR: 
        ltd_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL9, COLOR_BOE_WHITE);
        break;
    case GUI_BRAND_COLOR_LEVEL_1:
        ltd_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL1, COLOR_BOE_BRAND_MAIN);
        break;
    case GUI_BRAND_COLOR_LEVEL_2:
        ltd_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL2, COLOR_BOE_BRAND_MAIN);
        break;
    case GUI_BRAND_COLOR_LEVEL_3:
        ltd_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL3, COLOR_BOE_BRAND_MAIN);
        break;
    case GUI_BRAND_COLOR_LEVEL_4:
        ltd_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL4, COLOR_BOE_BRAND_MAIN);
        break;
    case GUI_BRAND_COLOR_LEVEL_5:
        ltd_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL5, COLOR_BOE_BRAND_MAIN);
        break;
    case GUI_BRAND_COLOR_LEVEL_6:
        ltd_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL6, COLOR_BOE_WHITE);
        break;
    case GUI_BRAND_COLOR_LEVEL_7:
        ltd_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL7, COLOR_BOE_WHITE);
        break;
    case GUI_BRAND_COLOR_LEVEL_8:
        ltd_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL8, COLOR_BOE_WHITE);
        break;
    case GUI_BRAND_COLOR_LEVEL_9:
        ltd_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL9, COLOR_BOE_WHITE);
        break;
    default:
        ltd_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL9, COLOR_BOE_WHITE);
        break;
    }

    return style;
}

ltd_style_t* get_success_style_from_level(int level)
{
    ltd_style_t *style = (ltd_style_t *)malloc(sizeof(ltd_style_t));
    ltd_style_init(style);

    switch (level)
    {
    case GUI_SUCCESS_COLOR: 
        ltd_button_style_init(style, COLOR_BOE_SUCCESS, COLOR_BOE_WHITE);
        break;
    case GUI_SUCCESS_COLOR_LEVEL_1:
        ltd_button_style_init(style, COLOR_BOE_SUCCESS_LEVEL1, COLOR_BOE_SUCCESS);
        break;
    case GUI_SUCCESS_COLOR_LEVEL_2:
        ltd_button_style_init(style, COLOR_BOE_SUCCESS_LEVEL2, COLOR_BOE_SUCCESS);
        break;
    default:
        ltd_button_style_init(style, COLOR_BOE_SUCCESS, COLOR_BOE_WHITE);
        break;
    }

    return style;
}

ltd_style_t* get_warning_style_from_level(int level)
{
    ltd_style_t *style = (ltd_style_t *)malloc(sizeof(ltd_style_t));
    ltd_style_init(style);

    switch (level)
    {
    case GUI_WARNING_COLOR: 
        ltd_button_style_init(style, COLOR_BOE_WARNING, COLOR_BOE_WHITE);
        break;
    case GUI_WARNING_COLOR_LEVEL_1:
        ltd_button_style_init(style, COLOR_BOE_WARNING_LEVEL1, COLOR_BOE_WARNING);
        break;
    case GUI_WARNING_COLOR_LEVEL_2:
        ltd_button_style_init(style, COLOR_BOE_WARNING_LEVEL2, COLOR_BOE_WARNING);
        break;
    default:
        ltd_button_style_init(style, COLOR_BOE_WARNING, COLOR_BOE_WHITE);
        break;
    }

    return style;
}

ltd_style_t* get_info_style_from_level(int level)
{
    ltd_style_t *style = (ltd_style_t *)malloc(sizeof(ltd_style_t));
    ltd_style_init(style);

    switch (level)
    {
    case GUI_INFO_COLOR: 
        ltd_button_style_init(style, COLOR_BOE_INFO, COLOR_BOE_WHITE);
        break;
    case GUI_INFO_COLOR_LEVEL_1:
        ltd_button_style_init(style, COLOR_BOE_INFO_LEVEL1, COLOR_BOE_INFO);
        break;
    case GUI_INFO_COLOR_LEVEL_2:
        ltd_button_style_init(style, COLOR_BOE_INFO_LEVEL2, COLOR_BOE_INFO);
        break;
    default:
        ltd_button_style_init(style, COLOR_BOE_INFO, COLOR_BOE_WHITE);
        break;
    }

    return style;
}

ltd_style_t* get_danger_style_from_level(int level)
{
    ltd_style_t *style = (ltd_style_t *)malloc(sizeof(ltd_style_t));
    ltd_style_init(style);

    switch (level)
    {
    case GUI_DANGER_COLOR: 
        ltd_button_style_init(style, COLOR_BOE_DANGER, COLOR_BOE_WHITE);
        break;
    case GUI_INFO_COLOR_LEVEL_1:
        ltd_button_style_init(style, COLOR_BOE_DANGER_LEVEL1, COLOR_BOE_DANGER);
        break;
    case GUI_INFO_COLOR_LEVEL_2:
        ltd_button_style_init(style, COLOR_BOE_DANGER_LEVEL2, COLOR_BOE_DANGER);
        break;
    default:
        ltd_button_style_init(style, COLOR_BOE_DANGER, COLOR_BOE_WHITE);
        break;
    }

    return style;
}

/**
 * PUBLIC FUNCTIONS
 */


ltd_obj_t* ltd_button_create(ltd_obj_t* handle, char* style, int level)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * btn = ltd_obj_class_create_obj(MY_CLASS, handle);
    ltd_obj_class_init_obj(btn);

    ltd_style_t* style_obj;

    if(strequal(style, "primary"))
    {
        style_obj = get_primary_style_from_level(level);
    }
    else if (strequal(style, "success"))
    {
        style_obj = get_success_style_from_level(level);
    }
    else if (strequal(style, "info"))
    {
        style_obj = get_info_style_from_level(level);
    }
    else if (strequal(style, "warning"))
    {
        style_obj = get_warning_style_from_level(level);
    }
    else if (strequal(style, "danger"))
    {
        style_obj = get_danger_style_from_level(level);
    }
    else
    {
        style_obj = get_primary_style_from_level(level);
    }

    ltd_obj_add_style(btn, style_obj, LTD_STATE_DEFAULT);
    return btn;
}

void ltd_button_set_size(ltd_obj_t* button, int w, int h)
{
    assert(button != NULL);
    ltd_obj_set_size(button, w, h);
}

void ltd_button_set_radius(ltd_obj_t* button, int radius)
{
    assert(button != NULL);

    ltd_obj_set_size(button, radius, radius);
    ltd_obj_set_style_radius(button, radius, 0);
}

void ltd_button_set_text(ltd_obj_t* button, char* text)
{
    ltd_obj_t* label = ltd_text_create(button, text);
    ltd_obj_center(label);
}

void ltd_button_set_img(ltd_obj_t* obj, char* icon_src, int icon_w, int icon_h, char* mode)
{
    ltd_obj_t* img = NULL;

    if(strendwith(icon_src, ".png") || strendwith(icon_src, ".jpg"))
    {
        img = ltd_image_create(obj, icon_src);
    }

#ifdef CONFIG_USE_RLOTTIE
    else if(strendwith(icon_src, ".json"))
    {
        img = ltd_lottie_create_from_file(obj, icon_w, icon_h, icon_src);
        ltd_lottie_set_play_mode(img, LTD_RLOTTIE_CTRL_LOOP);
    }
#endif /*CONFIG_USE_RLOTTIE*/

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
        ltd_image_set_size(img, icon_w, icon_h, mode);
        ltd_obj_center(img);
    }
}

#endif /*CONFIG_USE_BUTTON*/