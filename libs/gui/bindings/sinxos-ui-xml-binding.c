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

#include "sinxos/gui/ltd-gui-xml-binding.h"
#include "sinxos/gui/controls/image-decoder/ltd-gif-decoder.h"

#include "sinxos/gui/controls/ltd-arc.h"
#include "sinxos/gui/controls/ltd-bar.h"
#include "sinxos/gui/controls/ltd-barcode.h"
#include "sinxos/gui/controls/ltd-button.h"
#include "sinxos/gui/controls/ltd-buttonmatrix.h"
#include "sinxos/gui/controls/ltd-calendar-header-arrow.h"
#include "sinxos/gui/controls/ltd-calendar-header-dropdown.h"
#include "sinxos/gui/controls/ltd-calendar.h"
#include "sinxos/gui/controls/ltd-canvas.h"
#include "sinxos/gui/controls/ltd-chart.h"
#include "sinxos/gui/controls/ltd-checkbox.h"
#include "sinxos/gui/controls/ltd-dropdown.h"
#include "sinxos/gui/controls/ltd-file-explorer.h"
#include "sinxos/gui/controls/ltd-flex.h"
#include "sinxos/gui/controls/ltd-fragment.h"
#include "sinxos/gui/controls/ltd-grid.h"
#include "sinxos/gui/controls/ltd-gridnav.h"
#include "sinxos/gui/controls/ltd-image.h"
#include "sinxos/gui/controls/ltd-ime-pinyin.h"
#include "sinxos/gui/controls/ltd-input.h"
#include "sinxos/gui/controls/ltd-keyboard.h"
#include "sinxos/gui/controls/ltd-layout.h"
#include "sinxos/gui/controls/ltd-line.h"
#include "sinxos/gui/controls/ltd-list.h"
#include "sinxos/gui/controls/ltd-lottie.h"
#include "sinxos/gui/controls/ltd-menu.h"
#include "sinxos/gui/controls/ltd-msgbox.h"
#include "sinxos/gui/controls/ltd-page.h"
#include "sinxos/gui/controls/ltd-qrcode.h"
#include "sinxos/gui/controls/ltd-roller.h"
#include "sinxos/gui/controls/ltd-scale.h"
#include "sinxos/gui/controls/ltd-slider.h"
#include "sinxos/gui/controls/ltd-spinbox.h"
#include "sinxos/gui/controls/ltd-switch.h"
#include "sinxos/gui/controls/ltd-table.h"
#include "sinxos/gui/controls/ltd-tablist.h"
#include "sinxos/gui/controls/ltd-text-action-row.h"
#include "sinxos/gui/controls/ltd-text.h"
#include "sinxos/gui/controls/ltd-textarea.h"
#include "sinxos/gui/controls/ltd-tileview.h"
#include "sinxos/gui/controls/ltd-window.h"


static ltd_obj_t* ui_create_object(ui_tree_node* node);

void ui_set_common_attribute(ltd_obj_t* obj, ui_tree_node* node)
{
    char* x = ltd_ui_node_get_attribute(node, "x");
    char* y = ltd_ui_node_get_attribute(node, "y");
    char* margin_top = ltd_ui_node_get_attribute(node, "margin-top");
    char* margin_bottom = ltd_ui_node_get_attribute(node, "margin-bottom");
    char* margin_left = ltd_ui_node_get_attribute(node, "margin-left");
    char* margin_right = ltd_ui_node_get_attribute(node, "margin-right");
    char* padding_top = ltd_ui_node_get_attribute(node, "padding-top");
    char* padding_bottom = ltd_ui_node_get_attribute(node, "padding-bottom");
    char* padding_left = ltd_ui_node_get_attribute(node, "padding-left");
    char* padding_right = ltd_ui_node_get_attribute(node, "padding-right");

    if(!strempty(x))
    {
        ltd_obj_set_x(obj, str2int(x));
    }

    if(!strempty(y))
    {
        ltd_obj_set_y(obj, str2int(y));
    }

    if(!strempty(margin_top))
    {
        ltd_obj_set_style_margin_top(obj, str2int(margin_top), 0);
    }

    if(!strempty(margin_bottom))
    {
        ltd_obj_set_style_margin_bottom(obj, str2int(margin_bottom), 0);
    }

    if(!strempty(margin_left))
    {
        ltd_obj_set_style_margin_left(obj, str2int(margin_left), 0);
    }

    if(!strempty(margin_right))
    {
        ltd_obj_set_style_margin_right(obj, str2int(margin_right), 0);
    }

    if(!strempty(padding_top))
    {
        ltd_obj_set_style_pad_top(obj, str2int(padding_top), 0);
    }

    if(!strempty(padding_bottom))
    {
        ltd_obj_set_style_pad_bottom(obj, str2int(padding_bottom), 0);
    }

    if(!strempty(padding_left))
    {
        ltd_obj_set_style_pad_left(obj, str2int(padding_left), 0);
    }

    if(!strempty(padding_right))
    {
        ltd_obj_set_style_pad_right(obj, str2int(padding_right), 0);
    }
}


ltd_obj_t* ui_create_window(ui_tree_node* node)
{
    char* width = ltd_ui_node_get_attribute(node, "width");
    char* height = ltd_ui_node_get_attribute(node, "height");
    char* title = ltd_ui_node_get_attribute(node, "title");

    ltd_obj_t* window = NULL;

    if(ltd_screen_active() == NULL)
    {
        window = ltd_empty_window_create(str2int(width), str2int(height));

        ltd_display_t* display = ltd_empty_window_get_diaplay();
        ltd_empty_window_set_title(display, title);
    }
    else
    {
        window = ltd_screen_active();
    }

    return window;
}

ltd_obj_t* ui_create_button(ui_tree_node* node)
{
    ltd_obj_t* obj = NULL;

    char* width = ltd_ui_node_get_attribute(node, "width");
    char* height = ltd_ui_node_get_attribute(node, "height");
    char* text = ltd_ui_node_get_attribute(node, "text");
    char* style = ltd_ui_node_get_attribute(node, "style");
    char* level = ltd_ui_node_get_attribute(node, "level");

    char* src = ltd_ui_node_get_attribute(node, "src");
    char* imgw = ltd_ui_node_get_attribute(node, "image-width");
    char* imgh = ltd_ui_node_get_attribute(node, "image-height");
    char* mode = ltd_ui_node_get_attribute(node, "image-mode");
    

    if(node->logic_parent->object == NULL)
    {
        ltd_obj_t* parent = ui_create_object(node->logic_parent);
        obj = ltd_button_create(parent, style, str2int(level));
    }
    else
    {
        obj = ltd_button_create(node->logic_parent->object, style, str2int(level));
    }

    ltd_return_null_if_not(obj != NULL);

    if(!strequal(text, ""))
    {
        ltd_button_set_text(obj, text);
    }

    if(!strequal(src, ""))
    {
        int imgwidth = strempty(imgw) ? 20: str2int(imgw);
        int imgheight = strempty(imgh) ? 20: str2int(imgh);
        ltd_button_set_img(obj, src, imgwidth, imgheight, mode);
    }

    ltd_button_set_size(obj, str2int(width), str2int(height));
    ui_set_common_attribute(obj, node);

    return obj;
}

// ltd_obj_t* ui_create_round_button(ui_tree_node* node)
// {
//     ltd_obj_t* obj = NULL;

//     char* radius = ltd_ui_node_get_attribute(node, "radius");
//     char* text = ltd_ui_node_get_attribute(node, "text");
//     char* style = ltd_ui_node_get_attribute(node, "style");
//     char* level = ltd_ui_node_get_attribute(node, "level");

//     char* src = ltd_ui_node_get_attribute(node, "src");
//     char* imgw = ltd_ui_node_get_attribute(node, "image-width");
//     char* imgh = ltd_ui_node_get_attribute(node, "image-height");
//     char* mode = ltd_ui_node_get_attribute(node, "image-mode");

//     if(node->logic_parent->object == NULL)
//     {
//         ltd_obj_t* parent = ui_create_object(node->logic_parent);
//         obj = ltd_rdbutton_create(parent, style, str2int(level));
//     }
//     else
//     {
//         obj = ltd_rdbutton_create(node->logic_parent->object, style, str2int(level));
//     }

//     ltd_return_null_if_not(obj != NULL);

//     if(!strequal(text, ""))
//     {
//         ltd_rdbutton_set_text(obj, text);
//     }

//     if(!strequal(src, ""))
//     {
//         int imgwidth = strempty(imgw) ? 20: str2int(imgw);
//         int imgheight = strempty(imgh) ? 20: str2int(imgh);
//         ltd_rdbutton_set_img(obj, src, imgwidth, imgheight, mode);
//     }

//     ltd_rdbutton_set_size(obj, str2int(radius));
//     ui_set_common_attribute(obj, node);

//     return obj;
// }

ltd_obj_t* ui_create_image(ui_tree_node* node)
{
    ltd_obj_t* obj = NULL;

    char* width = ltd_ui_node_get_attribute(node, "width");
    char* height = ltd_ui_node_get_attribute(node, "height");
    char* x = ltd_ui_node_get_attribute(node, "x");
    char* y = ltd_ui_node_get_attribute(node, "y");
    char* src = ltd_ui_node_get_attribute(node, "src");
    char* mode = ltd_ui_node_get_attribute(node, "mode");

    ltd_obj_t* parent = NULL;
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
        obj = ltd_image_create(parent, src);
    }
    else if(strendwith(src, ".bin"))
    {
        char driver_path[3] = {
            LTD_FS_STDIO_LETTER,
            ':',
            '\0'
        };

        char* src_path = strcat(driver_path, src);
        obj = ltd_image_create(parent, src_path);
    }
    else if(strendwith(src, ".json"))
    {
        obj = ltd_lottie_create_from_file(obj, iwidth, iheight, src);
        ltd_lottie_set_play_mode(obj, LTD_RLOTTIE_CTRL_LOOP);
    }
    else if(strendwith(src, ".gif"))
    {
        obj = ltd_gif_create(parent);
        
        char driver_path[3] = {
            LTD_FS_STDIO_LETTER,
            ':',
            '\0'
        };

        char* src_path = strcat(driver_path, src);
        ltd_gif_set_src(obj, src_path);
    }

    ltd_return_null_if_not(obj != NULL);

width_setting:
    if(iwidth > 0 && iheight > 0)
    {
        ltd_image_set_size(obj, str2int(width), str2int(height), mode);
    }

position_setting:
    ltd_obj_set_pos(obj, str2int(x), str2int(y));

end_setting:

    return obj;
}

ltd_obj_t* ui_create_text(ui_tree_node* node)
{
    ltd_obj_t* obj = NULL;

    char* x = ltd_ui_node_get_attribute(node, "x");
    char* y = ltd_ui_node_get_attribute(node, "y");
    char* text = ltd_ui_node_get_attribute(node, "text");
    char* color = ltd_ui_node_get_attribute(node, "color");
    char* fontsize = ltd_ui_node_get_attribute(node, "fontsize");

    ltd_obj_t* parent = NULL;
    if(node->logic_parent->object == NULL)
    {
        parent = ui_create_object(node->logic_parent);
    }
    else
    {
        parent = node->logic_parent->object;
    }

    obj = ltd_text_create(parent, text);

    ltd_return_null_if_not(obj != NULL);

    ltd_obj_set_pos(obj, str2int(x), str2int(y));

    if(!strempty(color))
    {
        ltd_text_set_color(obj, color);
    }

    if(!strempty(fontsize))
    {
        ltd_text_set_font_size(obj, str2int(fontsize));
    }

    return obj;
}

ltd_obj_t* ui_create_page(ui_tree_node* node)
{
    ltd_obj_t* obj = NULL;

    char* width = ltd_ui_node_get_attribute(node, "width");
    char* height = ltd_ui_node_get_attribute(node, "height");

    ltd_obj_t* parent = NULL;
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
        char* p_width = ltd_ui_node_get_attribute(node->logic_parent, "width");
        char* p_height = ltd_ui_node_get_attribute(node->logic_parent, "height");

        obj = ltd_page_create(parent, str2int(p_width), str2int(p_height));
    }
    else
    {
        obj = ltd_page_create(parent, str2int(width), str2int(height));
    }

    ltd_return_null_if_not(obj != NULL);

    return obj;
}

ltd_obj_t* ui_create_list(ui_tree_node* node)
{
    ltd_obj_t* obj = NULL;

    char* width = ltd_ui_node_get_attribute(node, "width");
    char* height = ltd_ui_node_get_attribute(node, "height");
    char* x = ltd_ui_node_get_attribute(node, "x");
    char* y = ltd_ui_node_get_attribute(node, "y");
    char* direction = ltd_ui_node_get_attribute(node, "direction");
    char* scrollable = ltd_ui_node_get_attribute(node, "scrollable");

    ltd_obj_t* parent = NULL;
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
        char* p_width = ltd_ui_node_get_attribute(node->logic_parent, "width");
        char* p_height = ltd_ui_node_get_attribute(node->logic_parent, "height");

        obj = ltd_list_create(parent, str2int(width), str2int(height), direction);
    }
    else
    {
        obj = ltd_list_create(parent, str2int(width), str2int(height), direction);
    }

    ltd_return_null_if_not(obj != NULL);

    ltd_obj_set_pos(obj, str2int(x), str2int(y));
    ltd_list_set_scrollable(obj, scrollable);

    return obj;
}

ltd_obj_t* ui_create_list_button(ui_tree_node* node)
{
    ltd_return_null_if_not(strequal(node->logic_parent->tag, "list"));

    ltd_obj_t* obj = NULL;

    char* icon_src = ltd_ui_node_get_attribute(node, "icon-src");
    char* icon_width = ltd_ui_node_get_attribute(node, "icon-width");
    char* icon_height = ltd_ui_node_get_attribute(node, "icon-height");
    char* icon_mode = ltd_ui_node_get_attribute(node, "icon-mode");
    char* text = ltd_ui_node_get_attribute(node, "text");
    char* direction = ltd_ui_node_get_attribute(node, "direction");

    ltd_obj_t* parent = parent = node->logic_parent->object;

    if(strempty(icon_src))
    {
        obj = ltd_list_add_button(parent, direction, "", 0, 0, icon_mode, text);
    }
    else
    {
        ltd_return_null_if_not(!strempty(icon_width));
        ltd_return_null_if_not(!strempty(icon_height));
        obj = ltd_list_add_button(parent, direction, icon_src, str2int(icon_width), str2int(icon_height), icon_mode, text);
    }

    ltd_return_null_if_not(obj != NULL);

    ui_set_common_attribute(obj, node);

    return obj;
}

ltd_obj_t* ui_create_textarea(ui_tree_node* node)
{
    ltd_obj_t* obj = NULL;

    char* width = ltd_ui_node_get_attribute(node, "width");
    char* height = ltd_ui_node_get_attribute(node, "height");
    char* x = ltd_ui_node_get_attribute(node, "x");
    char* y = ltd_ui_node_get_attribute(node, "y");
    char* indent = ltd_ui_node_get_attribute(node, "indent");

    ltd_obj_t* parent = NULL;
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
        char* p_width = ltd_ui_node_get_attribute(node->logic_parent, "width");
        char* p_height = ltd_ui_node_get_attribute(node->logic_parent, "height");

        obj = ltd_textarea_create(parent, str2int(width), str2int(height));
    }
    else
    {
        obj = ltd_textarea_create(parent, str2int(width), str2int(height));
    }

    ltd_return_null_if_not(obj != NULL);

    if(!strempty(indent))
    {
        ltd_textarea_set_indent(obj, str2int(indent));
    }

    ltd_obj_set_pos(obj, str2int(x), str2int(y));

    return obj;
}

ltd_obj_t* ui_create_textarea_text(ui_tree_node* node)
{
    ltd_obj_t* obj = NULL;

    char* text = ltd_ui_node_get_attribute(node, "text");
    char* color = ltd_ui_node_get_attribute(node, "color");
    char* fontsize = ltd_ui_node_get_attribute(node, "fontsize");
    char* underline = ltd_ui_node_get_attribute(node, "underline");
    char* deleteline = ltd_ui_node_get_attribute(node, "deleteline");

    if(strequal(node->logic_parent->tag, "textarea"))
    {
        ltd_obj_t* parent = node->logic_parent->object;

        obj = ltd_textarea_text_create(parent, text);
    }

    ltd_return_null_if_not(obj != NULL);

    ltd_textarea_text_update(obj, text);

    if(!strempty(color))
    {
        ltd_textarea_text_set_color(obj, color);
    }

    if(!strempty(fontsize))
    {
        ltd_textarea_text_set_font_size(obj, str2int(fontsize));
    }

    if(!strempty(underline))
    {
        ltd_textarea_text_set_underline(obj, underline);
    }
    else if(!strempty(deleteline))
    {
        ltd_textarea_text_set_deleteline(obj, deleteline);
    }

    return obj;
}

ltd_obj_t* ui_create_textrow(ui_tree_node* node)
{
    ltd_obj_t* obj = NULL;

    char* width = ltd_ui_node_get_attribute(node, "width");
    char* height = ltd_ui_node_get_attribute(node, "height");

    char* src = ltd_ui_node_get_attribute(node, "src");
    char* imgw = ltd_ui_node_get_attribute(node, "image-width");
    char* imgh = ltd_ui_node_get_attribute(node, "image-height");
    char* mode = ltd_ui_node_get_attribute(node, "image-mode");

    char* title = ltd_ui_node_get_attribute(node, "title");
    char* text = ltd_ui_node_get_attribute(node, "text");

    if(node->logic_parent->object == NULL)
    {
        ltd_obj_t* parent = ui_create_object(node->logic_parent);
        obj = ltd_text_row_create(parent);
    }
    else
    {
        obj = ltd_text_row_create(node->logic_parent->object);
    }

    ltd_return_null_if_not(obj != NULL);

    if(!strequal(src, ""))
    {
        int imgwidth = strempty(imgw) ? 20: str2int(imgw);
        int imgheight = strempty(imgh) ? 20: str2int(imgh);
        ltd_text_row_set_image(obj, src, imgwidth, imgheight, mode);
    }

    ltd_text_row_set_title(obj, title);
    ltd_text_row_set_text(obj, text);

    if(!strempty(width))
    {
        ltd_obj_set_width(obj, str2int(width));
    }
    if(!strempty(height))
    {
        ltd_obj_set_height(obj, str2int(height));
    }

    ui_set_common_attribute(obj, node);

    return obj;
}


ltd_obj_t* ui_create_object(ui_tree_node* node)
{
    ltd_obj_t* obj = NULL;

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

void ltd_ui_create(ui_command_list* cmdlist)
{
    for (int i = 0; i < cmdlist->size; i++)
    {
        char* tag = cmdlist->data[i]->object->tag;
        char* child_tag = cmdlist->data[i]->child->tag;

        ui_create_object(cmdlist->data[i]->child);
    }
}

ui_tree* ltd_load_ui_layout(char* xmlpath)
{
    ltd_xml_doc* doc = ltd_xml_doc_create(xmlpath);
    ui_tree* tree = ui_nary_tree_build(doc);

    ui_command_list* cmdlist = build_ui_command_list(tree);
    ltd_ui_create(cmdlist);

    return tree;
}