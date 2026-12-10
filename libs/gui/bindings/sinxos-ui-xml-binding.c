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

#include "sinxos/gui/sinxos-gui-xml-binding.h"
#include "sinxos/gui/controls/image-decoder/sinxos-gif-decoder.h"

#include "sinxos/gui/controls/sinxos-arc.h"
#include "sinxos/gui/controls/sinxos-bar.h"
#include "sinxos/gui/controls/sinxos-barcode.h"
#include "sinxos/gui/controls/sinxos-button.h"
#include "sinxos/gui/controls/sinxos-buttonmatrix.h"
#include "sinxos/gui/controls/sinxos-calendar-header-arrow.h"
#include "sinxos/gui/controls/sinxos-calendar-header-dropdown.h"
#include "sinxos/gui/controls/sinxos-calendar.h"
#include "sinxos/gui/controls/sinxos-canvas.h"
#include "sinxos/gui/controls/sinxos-chart.h"
#include "sinxos/gui/controls/sinxos-checkbox.h"
#include "sinxos/gui/controls/sinxos-dropdown.h"
#include "sinxos/gui/controls/sinxos-file-explorer.h"
#include "sinxos/gui/controls/sinxos-flex.h"
#include "sinxos/gui/controls/sinxos-fragment.h"
#include "sinxos/gui/controls/sinxos-grid.h"
#include "sinxos/gui/controls/sinxos-gridnav.h"
#include "sinxos/gui/controls/sinxos-image.h"
#include "sinxos/gui/controls/sinxos-ime-pinyin.h"
#include "sinxos/gui/controls/sinxos-input.h"
#include "sinxos/gui/controls/sinxos-keyboard.h"
#include "sinxos/gui/controls/sinxos-layout.h"
#include "sinxos/gui/controls/sinxos-line.h"
#include "sinxos/gui/controls/sinxos-list.h"
#include "sinxos/gui/controls/sinxos-lottie.h"
#include "sinxos/gui/controls/sinxos-menu.h"
#include "sinxos/gui/controls/sinxos-msgbox.h"
#include "sinxos/gui/controls/sinxos-page.h"
#include "sinxos/gui/controls/sinxos-qrcode.h"
#include "sinxos/gui/controls/sinxos-roller.h"
#include "sinxos/gui/controls/sinxos-scale.h"
#include "sinxos/gui/controls/sinxos-slider.h"
#include "sinxos/gui/controls/sinxos-spinbox.h"
#include "sinxos/gui/controls/sinxos-switch.h"
#include "sinxos/gui/controls/sinxos-table.h"
#include "sinxos/gui/controls/sinxos-tablist.h"
#include "sinxos/gui/controls/sinxos-text-action-row.h"
#include "sinxos/gui/controls/sinxos-text.h"
#include "sinxos/gui/controls/sinxos-textarea.h"
#include "sinxos/gui/controls/sinxos-tileview.h"
#include "sinxos/gui/controls/sinxos-window.h"


static sinxos_obj_t* ui_create_object(ui_tree_node* node);

void ui_set_common_attribute(sinxos_obj_t* obj, ui_tree_node* node)
{
    char* x = sinxos_ui_node_get_attribute(node, "x");
    char* y = sinxos_ui_node_get_attribute(node, "y");
    char* margin_top = sinxos_ui_node_get_attribute(node, "margin-top");
    char* margin_bottom = sinxos_ui_node_get_attribute(node, "margin-bottom");
    char* margin_left = sinxos_ui_node_get_attribute(node, "margin-left");
    char* margin_right = sinxos_ui_node_get_attribute(node, "margin-right");
    char* padding_top = sinxos_ui_node_get_attribute(node, "padding-top");
    char* padding_bottom = sinxos_ui_node_get_attribute(node, "padding-bottom");
    char* padding_left = sinxos_ui_node_get_attribute(node, "padding-left");
    char* padding_right = sinxos_ui_node_get_attribute(node, "padding-right");

    if(!strempty(x))
    {
        sinxos_obj_set_x(obj, str2int(x));
    }

    if(!strempty(y))
    {
        sinxos_obj_set_y(obj, str2int(y));
    }

    if(!strempty(margin_top))
    {
        sinxos_obj_set_style_margin_top(obj, str2int(margin_top), 0);
    }

    if(!strempty(margin_bottom))
    {
        sinxos_obj_set_style_margin_bottom(obj, str2int(margin_bottom), 0);
    }

    if(!strempty(margin_left))
    {
        sinxos_obj_set_style_margin_left(obj, str2int(margin_left), 0);
    }

    if(!strempty(margin_right))
    {
        sinxos_obj_set_style_margin_right(obj, str2int(margin_right), 0);
    }

    if(!strempty(padding_top))
    {
        sinxos_obj_set_style_pad_top(obj, str2int(padding_top), 0);
    }

    if(!strempty(padding_bottom))
    {
        sinxos_obj_set_style_pad_bottom(obj, str2int(padding_bottom), 0);
    }

    if(!strempty(padding_left))
    {
        sinxos_obj_set_style_pad_left(obj, str2int(padding_left), 0);
    }

    if(!strempty(padding_right))
    {
        sinxos_obj_set_style_pad_right(obj, str2int(padding_right), 0);
    }
}


sinxos_obj_t* ui_create_window(ui_tree_node* node)
{
    char* width = sinxos_ui_node_get_attribute(node, "width");
    char* height = sinxos_ui_node_get_attribute(node, "height");
    char* title = sinxos_ui_node_get_attribute(node, "title");

    sinxos_obj_t* window = NULL;

    if(sinxos_screen_active() == NULL)
    {
        window = sinxos_empty_window_create(str2int(width), str2int(height));

        sinxos_display_t* display = sinxos_empty_window_get_diaplay();
        sinxos_empty_window_set_title(display, title);
    }
    else
    {
        window = sinxos_screen_active();
    }

    return window;
}

sinxos_obj_t* ui_create_button(ui_tree_node* node)
{
    sinxos_obj_t* obj = NULL;

    char* width = sinxos_ui_node_get_attribute(node, "width");
    char* height = sinxos_ui_node_get_attribute(node, "height");
    char* text = sinxos_ui_node_get_attribute(node, "text");
    char* style = sinxos_ui_node_get_attribute(node, "style");
    char* level = sinxos_ui_node_get_attribute(node, "level");

    char* src = sinxos_ui_node_get_attribute(node, "src");
    char* imgw = sinxos_ui_node_get_attribute(node, "image-width");
    char* imgh = sinxos_ui_node_get_attribute(node, "image-height");
    char* mode = sinxos_ui_node_get_attribute(node, "image-mode");
    

    if(node->logic_parent->object == NULL)
    {
        sinxos_obj_t* parent = ui_create_object(node->logic_parent);
        obj = sinxos_button_create(parent, style, str2int(level));
    }
    else
    {
        obj = sinxos_button_create(node->logic_parent->object, style, str2int(level));
    }

    sinxos_return_null_if_not(obj != NULL);

    if(!strequal(text, ""))
    {
        sinxos_button_set_text(obj, text);
    }

    if(!strequal(src, ""))
    {
        int imgwidth = strempty(imgw) ? 20: str2int(imgw);
        int imgheight = strempty(imgh) ? 20: str2int(imgh);
        sinxos_button_set_img(obj, src, imgwidth, imgheight, mode);
    }

    sinxos_button_set_size(obj, str2int(width), str2int(height));
    ui_set_common_attribute(obj, node);

    return obj;
}

// sinxos_obj_t* ui_create_round_button(ui_tree_node* node)
// {
//     sinxos_obj_t* obj = NULL;

//     char* radius = sinxos_ui_node_get_attribute(node, "radius");
//     char* text = sinxos_ui_node_get_attribute(node, "text");
//     char* style = sinxos_ui_node_get_attribute(node, "style");
//     char* level = sinxos_ui_node_get_attribute(node, "level");

//     char* src = sinxos_ui_node_get_attribute(node, "src");
//     char* imgw = sinxos_ui_node_get_attribute(node, "image-width");
//     char* imgh = sinxos_ui_node_get_attribute(node, "image-height");
//     char* mode = sinxos_ui_node_get_attribute(node, "image-mode");

//     if(node->logic_parent->object == NULL)
//     {
//         sinxos_obj_t* parent = ui_create_object(node->logic_parent);
//         obj = sinxos_rdbutton_create(parent, style, str2int(level));
//     }
//     else
//     {
//         obj = sinxos_rdbutton_create(node->logic_parent->object, style, str2int(level));
//     }

//     sinxos_return_null_if_not(obj != NULL);

//     if(!strequal(text, ""))
//     {
//         sinxos_rdbutton_set_text(obj, text);
//     }

//     if(!strequal(src, ""))
//     {
//         int imgwidth = strempty(imgw) ? 20: str2int(imgw);
//         int imgheight = strempty(imgh) ? 20: str2int(imgh);
//         sinxos_rdbutton_set_img(obj, src, imgwidth, imgheight, mode);
//     }

//     sinxos_rdbutton_set_size(obj, str2int(radius));
//     ui_set_common_attribute(obj, node);

//     return obj;
// }

sinxos_obj_t* ui_create_image(ui_tree_node* node)
{
    sinxos_obj_t* obj = NULL;

    char* width = sinxos_ui_node_get_attribute(node, "width");
    char* height = sinxos_ui_node_get_attribute(node, "height");
    char* x = sinxos_ui_node_get_attribute(node, "x");
    char* y = sinxos_ui_node_get_attribute(node, "y");
    char* src = sinxos_ui_node_get_attribute(node, "src");
    char* mode = sinxos_ui_node_get_attribute(node, "mode");

    sinxos_obj_t* parent = NULL;
    if(node->logic_parent->object == NULL)
    {
        parent = ui_create_object(node->logic_parent);
    }
    else
    {
        parent = node->logic_parent->object;
    }

    int iwidth = str2int(width);
    int iheight = str2int(height);

    if(strendwith(src, ".png") || strendwith(src, ".jpg"))
    {
        obj = sinxos_image_create(parent, src);
    }
    else if(strendwith(src, ".bin"))
    {
        char driver_path[3] = {
            SINXOS_FS_STDIO_LETTER,
            ':',
            '\0'
        };

        char* src_path = strcat(driver_path, src);
        obj = sinxos_image_create(parent, src_path);
    }
    else if(strendwith(src, ".json"))
    {
        obj = sinxos_lottie_create_from_file(obj, iwidth, iheight, src);
        sinxos_lottie_set_play_mode(obj, SINXOS_RLOTTIE_CTRL_LOOP);
    }
    else if(strendwith(src, ".gif"))
    {
        obj = sinxos_gif_create(parent);
        
        char driver_path[3] = {
            SINXOS_FS_STDIO_LETTER,
            ':',
            '\0'
        };

        char* src_path = strcat(driver_path, src);
        sinxos_gif_set_src(obj, src_path);
    }

    sinxos_return_null_if_not(obj != NULL);

width_setting:
    if(iwidth > 0 && iheight > 0)
    {
        sinxos_image_set_size(obj, str2int(width), str2int(height), mode);
    }

position_setting:
    sinxos_obj_set_pos(obj, str2int(x), str2int(y));

end_setting:

    return obj;
}

sinxos_obj_t* ui_create_text(ui_tree_node* node)
{
    sinxos_obj_t* obj = NULL;

    char* x = sinxos_ui_node_get_attribute(node, "x");
    char* y = sinxos_ui_node_get_attribute(node, "y");
    char* text = sinxos_ui_node_get_attribute(node, "text");
    char* color = sinxos_ui_node_get_attribute(node, "color");
    char* fontsize = sinxos_ui_node_get_attribute(node, "fontsize");

    sinxos_obj_t* parent = NULL;
    if(node->logic_parent->object == NULL)
    {
        parent = ui_create_object(node->logic_parent);
    }
    else
    {
        parent = node->logic_parent->object;
    }

    obj = sinxos_text_create(parent, text);

    sinxos_return_null_if_not(obj != NULL);

    sinxos_obj_set_pos(obj, str2int(x), str2int(y));

    if(!strempty(color))
    {
        sinxos_text_set_color(obj, color);
    }

    if(!strempty(fontsize))
    {
        sinxos_text_set_font_size(obj, str2int(fontsize));
    }

    return obj;
}

sinxos_obj_t* ui_create_page(ui_tree_node* node)
{
    sinxos_obj_t* obj = NULL;

    char* width = sinxos_ui_node_get_attribute(node, "width");
    char* height = sinxos_ui_node_get_attribute(node, "height");

    sinxos_obj_t* parent = NULL;
    if(strequal(node->logic_parent->tag, "root"))
    {
        parent = NULL;
    }
    else
    {
        parent = node->logic_parent->object;
    }

    if(strempty(width) && strempty(height))
    {
        char* p_width = sinxos_ui_node_get_attribute(node->logic_parent, "width");
        char* p_height = sinxos_ui_node_get_attribute(node->logic_parent, "height");

        obj = sinxos_page_create(parent, str2int(p_width), str2int(p_height));
    }
    else
    {
        obj = sinxos_page_create(parent, str2int(width), str2int(height));
    }

    sinxos_return_null_if_not(obj != NULL);

    return obj;
}

sinxos_obj_t* ui_create_list(ui_tree_node* node)
{
    sinxos_obj_t* obj = NULL;

    char* width = sinxos_ui_node_get_attribute(node, "width");
    char* height = sinxos_ui_node_get_attribute(node, "height");
    char* x = sinxos_ui_node_get_attribute(node, "x");
    char* y = sinxos_ui_node_get_attribute(node, "y");
    char* direction = sinxos_ui_node_get_attribute(node, "direction");
    char* scrollable = sinxos_ui_node_get_attribute(node, "scrollable");

    sinxos_obj_t* parent = NULL;
    if(strequal(node->logic_parent->tag, "root"))
    {
        parent = NULL;
    }
    else
    {
        parent = node->logic_parent->object;
    }

    if(strempty(width) && strempty(height))
    {
        char* p_width = sinxos_ui_node_get_attribute(node->logic_parent, "width");
        char* p_height = sinxos_ui_node_get_attribute(node->logic_parent, "height");

        obj = sinxos_list_create(parent, str2int(width), str2int(height), direction);
    }
    else
    {
        obj = sinxos_list_create(parent, str2int(width), str2int(height), direction);
    }

    sinxos_return_null_if_not(obj != NULL);

    sinxos_obj_set_pos(obj, str2int(x), str2int(y));
    sinxos_list_set_scrollable(obj, scrollable);

    return obj;
}

sinxos_obj_t* ui_create_list_button(ui_tree_node* node)
{
    sinxos_return_null_if_not(strequal(node->logic_parent->tag, "list"));

    sinxos_obj_t* obj = NULL;

    char* icon_src = sinxos_ui_node_get_attribute(node, "icon-src");
    char* icon_width = sinxos_ui_node_get_attribute(node, "icon-width");
    char* icon_height = sinxos_ui_node_get_attribute(node, "icon-height");
    char* icon_mode = sinxos_ui_node_get_attribute(node, "icon-mode");
    char* text = sinxos_ui_node_get_attribute(node, "text");
    char* direction = sinxos_ui_node_get_attribute(node, "direction");

    sinxos_obj_t* parent = parent = node->logic_parent->object;

    if(strempty(icon_src))
    {
        obj = sinxos_list_add_button(parent, direction, "", 0, 0, icon_mode, text);
    }
    else
    {
        sinxos_return_null_if_not(!strempty(icon_width));
        sinxos_return_null_if_not(!strempty(icon_height));
        obj = sinxos_list_add_button(parent, direction, icon_src, str2int(icon_width), str2int(icon_height), icon_mode, text);
    }

    sinxos_return_null_if_not(obj != NULL);

    ui_set_common_attribute(obj, node);

    return obj;
}

sinxos_obj_t* ui_create_textarea(ui_tree_node* node)
{
    sinxos_obj_t* obj = NULL;

    char* width = sinxos_ui_node_get_attribute(node, "width");
    char* height = sinxos_ui_node_get_attribute(node, "height");
    char* x = sinxos_ui_node_get_attribute(node, "x");
    char* y = sinxos_ui_node_get_attribute(node, "y");
    char* indent = sinxos_ui_node_get_attribute(node, "indent");

    sinxos_obj_t* parent = NULL;
    if(node->logic_parent->object == NULL)
    {
        parent = ui_create_object(node->logic_parent);
    }
    else
    {
        parent = node->logic_parent->object;
    }

    if(strempty(width) && strempty(height))
    {
        char* p_width = sinxos_ui_node_get_attribute(node->logic_parent, "width");
        char* p_height = sinxos_ui_node_get_attribute(node->logic_parent, "height");

        obj = sinxos_textarea_create(parent, str2int(width), str2int(height));
    }
    else
    {
        obj = sinxos_textarea_create(parent, str2int(width), str2int(height));
    }

    sinxos_return_null_if_not(obj != NULL);

    if(!strempty(indent))
    {
        sinxos_textarea_set_indent(obj, str2int(indent));
    }

    sinxos_obj_set_pos(obj, str2int(x), str2int(y));

    return obj;
}

sinxos_obj_t* ui_create_textarea_text(ui_tree_node* node)
{
    sinxos_obj_t* obj = NULL;

    char* text = sinxos_ui_node_get_attribute(node, "text");
    char* color = sinxos_ui_node_get_attribute(node, "color");
    char* fontsize = sinxos_ui_node_get_attribute(node, "fontsize");
    char* underline = sinxos_ui_node_get_attribute(node, "underline");
    char* deleteline = sinxos_ui_node_get_attribute(node, "deleteline");

    if(strequal(node->logic_parent->tag, "textarea"))
    {
        sinxos_obj_t* parent = node->logic_parent->object;

        obj = sinxos_textarea_text_create(parent, text);
    }

    sinxos_return_null_if_not(obj != NULL);

    sinxos_textarea_text_update(obj, text);

    if(!strempty(color))
    {
        sinxos_textarea_text_set_color(obj, color);
    }

    if(!strempty(fontsize))
    {
        sinxos_textarea_text_set_font_size(obj, str2int(fontsize));
    }

    if(!strempty(underline))
    {
        sinxos_textarea_text_set_underline(obj, underline);
    }
    else if(!strempty(deleteline))
    {
        sinxos_textarea_text_set_deleteline(obj, deleteline);
    }

    return obj;
}

sinxos_obj_t* ui_create_textrow(ui_tree_node* node)
{
    sinxos_obj_t* obj = NULL;

    char* width = sinxos_ui_node_get_attribute(node, "width");
    char* height = sinxos_ui_node_get_attribute(node, "height");

    char* src = sinxos_ui_node_get_attribute(node, "src");
    char* imgw = sinxos_ui_node_get_attribute(node, "image-width");
    char* imgh = sinxos_ui_node_get_attribute(node, "image-height");
    char* mode = sinxos_ui_node_get_attribute(node, "image-mode");

    char* title = sinxos_ui_node_get_attribute(node, "title");
    char* text = sinxos_ui_node_get_attribute(node, "text");

    if(node->logic_parent->object == NULL)
    {
        sinxos_obj_t* parent = ui_create_object(node->logic_parent);
        obj = sinxos_text_row_create(parent);
    }
    else
    {
        obj = sinxos_text_row_create(node->logic_parent->object);
    }

    sinxos_return_null_if_not(obj != NULL);

    if(!strequal(src, ""))
    {
        int imgwidth = strempty(imgw) ? 20: str2int(imgw);
        int imgheight = strempty(imgh) ? 20: str2int(imgh);
        sinxos_text_row_set_image(obj, src, imgwidth, imgheight, mode);
    }

    sinxos_text_row_set_title(obj, title);
    sinxos_text_row_set_text(obj, text);

    if(!strempty(width))
    {
        sinxos_obj_set_width(obj, str2int(width));
    }
    if(!strempty(height))
    {
        sinxos_obj_set_height(obj, str2int(height));
    }

    ui_set_common_attribute(obj, node);

    return obj;
}


sinxos_obj_t* ui_create_object(ui_tree_node* node)
{
    sinxos_obj_t* obj = NULL;

    if (strequal(node->tag, "window"))
    {
        obj = ui_create_window(node);
    }
    else if (strequal(node->tag, "button"))
    {
        obj = ui_create_button(node);
    }
    else if(strequal(node->tag, "image"))
    {
        obj = ui_create_image(node);
    }
    else if(strequal(node->tag, "text"))
    {
        obj = ui_create_text(node);
    }
    else if(strequal(node->tag, "page"))
    {
        obj = ui_create_page(node);
    }
    else if(strequal(node->tag, "list"))
    {
        obj = ui_create_list(node);
    }
    else if(strequal(node->tag, "list.button"))
    {
        obj = ui_create_list_button(node);
    }
    // else if(strequal(node->tag, "round-button"))
    // {
    //     obj = ui_create_round_button(node);
    // }
    else if(strequal(node->tag, "textarea"))
    {
        obj = ui_create_textarea(node);
    }
    else if(strequal(node->tag, "textarea.text"))
    {
        obj = ui_create_textarea_text(node);
    }
    else if(strequal(node->tag, "textrow"))
    {
        obj = ui_create_textrow(node);
    }

    node->object = obj;

    return obj;
}

void sinxos_ui_create(ui_command_list* cmdlist)
{
    for (int i = 0; i < cmdlist->size; i++)
    {
        char* tag = cmdlist->data[i]->object->tag;
        char* child_tag = cmdlist->data[i]->child->tag;

        ui_create_object(cmdlist->data[i]->child);
    }
}

ui_tree* sinxos_load_ui_layout(char* xmlpath)
{
    sinxos_xml_doc* doc = sinxos_xml_doc_create(xmlpath);
    ui_tree* tree = ui_nary_tree_build(doc);

    ui_command_list* cmdlist = build_ui_command_list(tree);
    sinxos_ui_create(cmdlist);

    return tree;
}