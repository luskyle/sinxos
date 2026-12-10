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

#include "sinxos/gui/controls/sinxos-button.h"
#include "sinxos/gui/controls/sinxos-image.h"
#include "sinxos/gui/controls/sinxos-button-private.h"
#include "sinxos/gui/controls/image-decoder/sinxos-gif-decoder.h"
#include "sinxos/gui/controls/sinxos-lottie.h"
#include "sinxos/gui/controls/sinxos-text.h"

#ifdef CONFIG_USE_BUTTON

#define MY_CLASS &sinxos_button_class

static void sinxos_button_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);

const sinxos_obj_class_t sinxos_button_class  = {
    .constructor_cb = sinxos_button_constructor,
    .width_def = SINXOS_SIZE_CONTENT,
    .height_def = SINXOS_SIZE_CONTENT,
    .group_def = SINXOS_OBJ_CLASS_GROUP_DEF_TRUE,
    .instance_size = sizeof(sinxos_button_t),
    .base_class = &sinxos_obj_class,
    .name = "btn",
};

static void sinxos_button_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_SCROLLABLE);
    sinxos_obj_add_flag(obj, SINXOS_OBJ_FLAG_SCROLL_ON_FOCUS);

    SINXOS_TRACE_OBJ_CREATE("finished");
}


static void sinxos_button_style_init(sinxos_style_t *style, int bgcolor, int color)
{
    sinxos_color_t bgcolor_obj = sinxos_get_color_from_hex(bgcolor);
    sinxos_color_t color_obj = sinxos_get_color_from_hex(color);

    sinxos_style_set_bg_color(style, bgcolor_obj);
    sinxos_style_set_border_width(style, 1);
    sinxos_style_set_border_color(style, bgcolor_obj);
    sinxos_style_set_border_opa(style, SINXOS_OPA_20);
    sinxos_style_set_text_color(style, color_obj);
}

sinxos_style_t* get_primary_style_from_level(int level)
{
    sinxos_style_t *style = (sinxos_style_t *)malloc(sizeof(sinxos_style_t));
    sinxos_style_init(style);

    switch (level)
    {
    case GUI_BRAND_COLOR: 
        sinxos_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL9, COLOR_BOE_WHITE);
        break;
    case GUI_BRAND_COLOR_LEVEL_1:
        sinxos_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL1, COLOR_BOE_BRAND_MAIN);
        break;
    case GUI_BRAND_COLOR_LEVEL_2:
        sinxos_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL2, COLOR_BOE_BRAND_MAIN);
        break;
    case GUI_BRAND_COLOR_LEVEL_3:
        sinxos_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL3, COLOR_BOE_BRAND_MAIN);
        break;
    case GUI_BRAND_COLOR_LEVEL_4:
        sinxos_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL4, COLOR_BOE_BRAND_MAIN);
        break;
    case GUI_BRAND_COLOR_LEVEL_5:
        sinxos_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL5, COLOR_BOE_BRAND_MAIN);
        break;
    case GUI_BRAND_COLOR_LEVEL_6:
        sinxos_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL6, COLOR_BOE_WHITE);
        break;
    case GUI_BRAND_COLOR_LEVEL_7:
        sinxos_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL7, COLOR_BOE_WHITE);
        break;
    case GUI_BRAND_COLOR_LEVEL_8:
        sinxos_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL8, COLOR_BOE_WHITE);
        break;
    case GUI_BRAND_COLOR_LEVEL_9:
        sinxos_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL9, COLOR_BOE_WHITE);
        break;
    default:
        sinxos_button_style_init(style, COLOR_BOE_BRAND_MAIN_LEVEL9, COLOR_BOE_WHITE);
        break;
    }

    return style;
}

sinxos_style_t* get_success_style_from_level(int level)
{
    sinxos_style_t *style = (sinxos_style_t *)malloc(sizeof(sinxos_style_t));
    sinxos_style_init(style);

    switch (level)
    {
    case GUI_SUCCESS_COLOR: 
        sinxos_button_style_init(style, COLOR_BOE_SUCCESS, COLOR_BOE_WHITE);
        break;
    case GUI_SUCCESS_COLOR_LEVEL_1:
        sinxos_button_style_init(style, COLOR_BOE_SUCCESS_LEVEL1, COLOR_BOE_SUCCESS);
        break;
    case GUI_SUCCESS_COLOR_LEVEL_2:
        sinxos_button_style_init(style, COLOR_BOE_SUCCESS_LEVEL2, COLOR_BOE_SUCCESS);
        break;
    default:
        sinxos_button_style_init(style, COLOR_BOE_SUCCESS, COLOR_BOE_WHITE);
        break;
    }

    return style;
}

sinxos_style_t* get_warning_style_from_level(int level)
{
    sinxos_style_t *style = (sinxos_style_t *)malloc(sizeof(sinxos_style_t));
    sinxos_style_init(style);

    switch (level)
    {
    case GUI_WARNING_COLOR: 
        sinxos_button_style_init(style, COLOR_BOE_WARNING, COLOR_BOE_WHITE);
        break;
    case GUI_WARNING_COLOR_LEVEL_1:
        sinxos_button_style_init(style, COLOR_BOE_WARNING_LEVEL1, COLOR_BOE_WARNING);
        break;
    case GUI_WARNING_COLOR_LEVEL_2:
        sinxos_button_style_init(style, COLOR_BOE_WARNING_LEVEL2, COLOR_BOE_WARNING);
        break;
    default:
        sinxos_button_style_init(style, COLOR_BOE_WARNING, COLOR_BOE_WHITE);
        break;
    }

    return style;
}

sinxos_style_t* get_info_style_from_level(int level)
{
    sinxos_style_t *style = (sinxos_style_t *)malloc(sizeof(sinxos_style_t));
    sinxos_style_init(style);

    switch (level)
    {
    case GUI_INFO_COLOR: 
        sinxos_button_style_init(style, COLOR_BOE_INFO, COLOR_BOE_WHITE);
        break;
    case GUI_INFO_COLOR_LEVEL_1:
        sinxos_button_style_init(style, COLOR_BOE_INFO_LEVEL1, COLOR_BOE_INFO);
        break;
    case GUI_INFO_COLOR_LEVEL_2:
        sinxos_button_style_init(style, COLOR_BOE_INFO_LEVEL2, COLOR_BOE_INFO);
        break;
    default:
        sinxos_button_style_init(style, COLOR_BOE_INFO, COLOR_BOE_WHITE);
        break;
    }

    return style;
}

sinxos_style_t* get_danger_style_from_level(int level)
{
    sinxos_style_t *style = (sinxos_style_t *)malloc(sizeof(sinxos_style_t));
    sinxos_style_init(style);

    switch (level)
    {
    case GUI_DANGER_COLOR: 
        sinxos_button_style_init(style, COLOR_BOE_DANGER, COLOR_BOE_WHITE);
        break;
    case GUI_INFO_COLOR_LEVEL_1:
        sinxos_button_style_init(style, COLOR_BOE_DANGER_LEVEL1, COLOR_BOE_DANGER);
        break;
    case GUI_INFO_COLOR_LEVEL_2:
        sinxos_button_style_init(style, COLOR_BOE_DANGER_LEVEL2, COLOR_BOE_DANGER);
        break;
    default:
        sinxos_button_style_init(style, COLOR_BOE_DANGER, COLOR_BOE_WHITE);
        break;
    }

    return style;
}

/**
 * PUBLIC FUNCTIONS
 */


sinxos_obj_t* sinxos_button_create(sinxos_obj_t* handle, char* style, int level)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * btn = sinxos_obj_class_create_obj(MY_CLASS, handle);
    sinxos_obj_class_init_obj(btn);

    sinxos_style_t* style_obj;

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

    sinxos_obj_add_style(btn, style_obj, SINXOS_STATE_DEFAULT);
    return btn;
}

void sinxos_button_set_size(sinxos_obj_t* button, int w, int h)
{
    assert(button != NULL);
    sinxos_obj_set_size(button, w, h);
}

void sinxos_button_set_radius(sinxos_obj_t* button, int radius)
{
    assert(button != NULL);

    sinxos_obj_set_size(button, radius, radius);
    sinxos_obj_set_style_radius(button, radius, 0);
}

void sinxos_button_set_text(sinxos_obj_t* button, char* text)
{
    sinxos_obj_t* label = sinxos_text_create(button, text);
    sinxos_obj_center(label);
}

void sinxos_button_set_img(sinxos_obj_t* obj, char* icon_src, int icon_w, int icon_h, char* mode)
{
    sinxos_obj_t* img = NULL;

    if(strendwith(icon_src, ".png") || strendwith(icon_src, ".jpg"))
    {
        img = sinxos_image_create(obj, icon_src);
    }

#ifdef CONFIG_USE_RLOTTIE
    else if(strendwith(icon_src, ".json"))
    {
        img = sinxos_lottie_create_from_file(obj, icon_w, icon_h, icon_src);
        sinxos_lottie_set_play_mode(img, SINXOS_RLOTTIE_CTRL_LOOP);
    }
#endif /*CONFIG_USE_RLOTTIE*/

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
        sinxos_image_set_size(img, icon_w, icon_h, mode);
        sinxos_obj_center(img);
    }
}

#endif /*CONFIG_USE_BUTTON*/