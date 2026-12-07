/*************************************************************************************
* 
* LGPL Licence
* 
* Copyright (C) 2024-2029 luzhanhui, BOE. All right reserved.
*
* leetide-ext-gui is free software: you can redistribute it and/or modify 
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
* with leetide-ext-gui. If not, see <https://www.gnu.org/licenses/>.
*
*************************************************************************************/

#include "ltdos/gui/controls/ltd-page.h"
#include "ltdos/assert.h"

#ifdef CONFIG_USE_PAGE

ltd_obj_t* ltd_page_create(ltd_obj_t* parent, int width, int height)
{
    ltd_obj_t* page = ltd_obj_create(parent);
    ltd_obj_set_style_width(page, width, 0);
    ltd_obj_set_style_height(page, height, 0);

    ltd_obj_set_style_pad_top(page, 0, 0);
    ltd_obj_set_style_pad_bottom(page, 0, 0);
    
    ltd_obj_set_style_border_width(page, 0, 0);

    ltd_obj_set_style_outline_width(page, 0, 0);
    ltd_obj_set_style_outline_pad(page, 0, 0);

    ltd_obj_remove_flag(page, LTD_OBJ_FLAG_SCROLLABLE);

    return page;
}


void ltd_page_clean_active()
{
    ltd_obj_t* screen = ltd_display_get_screen_active(ltd_empty_window_get_diaplay());
    ltd_obj_clean(screen);
}


ui_tree* ltd_page_load(char* uifile, char* animation_type, int period_ms)
{
    ui_tree* tree = ltd_load_ui_layout(uifile);
    ui_tree_node* page_node = ltd_find_node_by_name(tree, "page");

    ltd_return_null_if_not(page_node != NULL);

    ltd_page_clean_active();
    
    if(strequal(animation_type, "over left"))
    {
        ltd_screen_load_anim(page_node->object, LTD_SCR_LOAD_ANIM_OVER_LEFT, period_ms, 0, true);
    }
    else if (strequal(animation_type, "over right"))
    {
        ltd_screen_load_anim(page_node->object, LTD_SCR_LOAD_ANIM_OVER_RIGHT, period_ms, 0, true);
    }
    else if (strequal(animation_type, "over top"))
    {
        ltd_screen_load_anim(page_node->object, LTD_SCR_LOAD_ANIM_OVER_TOP, period_ms, 0, true);
    }
    else if (strequal(animation_type, "over bottom"))
    {
        ltd_screen_load_anim(page_node->object, LTD_SCR_LOAD_ANIM_OVER_BOTTOM, period_ms, 0, true);
    }
    else if (strequal(animation_type, "move left"))
    {
        ltd_screen_load_anim(page_node->object, LTD_SCR_LOAD_ANIM_MOVE_LEFT, period_ms, 0, true);
    }
    else if (strequal(animation_type, "move right"))
    {
        ltd_screen_load_anim(page_node->object, LTD_SCR_LOAD_ANIM_MOVE_RIGHT, period_ms, 0, true);
    }
    else if (strequal(animation_type, "move top"))
    {
        ltd_screen_load_anim(page_node->object, LTD_SCR_LOAD_ANIM_MOVE_TOP, period_ms, 0, true);
    }
    else if (strequal(animation_type, "move bottom"))
    {
        ltd_screen_load_anim(page_node->object, LTD_SCR_LOAD_ANIM_MOVE_BOTTOM, period_ms, 0, true);
    }
    else if (strequal(animation_type, "fade in"))
    {
        ltd_screen_load_anim(page_node->object, LTD_SCR_LOAD_ANIM_FADE_IN, period_ms, 0, true);
    }
    else if (strequal(animation_type, "fade out"))
    {
        ltd_screen_load_anim(page_node->object, LTD_SCR_LOAD_ANIM_FADE_OUT, period_ms, 0, true);
    }
    else if (strequal(animation_type, "out left"))
    {
        ltd_screen_load_anim(page_node->object, LTD_SCR_LOAD_ANIM_OUT_LEFT, period_ms, 0, true);
    }
    else if (strequal(animation_type, "out right"))
    {
        ltd_screen_load_anim(page_node->object, LTD_SCR_LOAD_ANIM_OUT_RIGHT, period_ms, 0, true);
    }
    else if (strequal(animation_type, "out top"))
    {
        ltd_screen_load_anim(page_node->object, LTD_SCR_LOAD_ANIM_OUT_TOP, period_ms, 0, true);
    }
    else if (strequal(animation_type, "out bottom"))
    {
        ltd_screen_load_anim(page_node->object, LTD_SCR_LOAD_ANIM_OUT_BOTTOM, period_ms, 0, true);
    }

    return tree;
}

#endif /*CONFIG_USE_PAGE*/