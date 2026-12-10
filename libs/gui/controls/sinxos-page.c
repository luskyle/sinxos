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

#include "sinxos/gui/controls/sinxos-page.h"
#include "sinxos/assert.h"

#ifdef CONFIG_USE_PAGE

sinxos_obj_t* sinxos_page_create(sinxos_obj_t* parent, int width, int height)
{
    sinxos_obj_t* page = sinxos_obj_create(parent);
    sinxos_obj_set_style_width(page, width, 0);
    sinxos_obj_set_style_height(page, height, 0);

    sinxos_obj_set_style_pad_top(page, 0, 0);
    sinxos_obj_set_style_pad_bottom(page, 0, 0);
    
    sinxos_obj_set_style_border_width(page, 0, 0);

    sinxos_obj_set_style_outline_width(page, 0, 0);
    sinxos_obj_set_style_outline_pad(page, 0, 0);

    sinxos_obj_remove_flag(page, SINXOS_OBJ_FLAG_SCROLLABLE);

    return page;
}


void sinxos_page_clean_active()
{
    sinxos_obj_t* screen = sinxos_display_get_screen_active(sinxos_empty_window_get_diaplay());
    sinxos_obj_clean(screen);
}


ui_tree* sinxos_page_load(char* uifile, char* animation_type, int period_ms)
{
    ui_tree* tree = sinxos_load_ui_layout(uifile);
    ui_tree_node* page_node = sinxos_find_node_by_name(tree, "page");

    sinxos_return_null_if_not(page_node != NULL);

    sinxos_page_clean_active();
    
    if(strequal(animation_type, "over left"))
    {
        sinxos_screen_load_anim(page_node->object, SINXOS_SCR_LOAD_ANIM_OVER_LEFT, period_ms, 0, true);
    }
    else if (strequal(animation_type, "over right"))
    {
        sinxos_screen_load_anim(page_node->object, SINXOS_SCR_LOAD_ANIM_OVER_RIGHT, period_ms, 0, true);
    }
    else if (strequal(animation_type, "over top"))
    {
        sinxos_screen_load_anim(page_node->object, SINXOS_SCR_LOAD_ANIM_OVER_TOP, period_ms, 0, true);
    }
    else if (strequal(animation_type, "over bottom"))
    {
        sinxos_screen_load_anim(page_node->object, SINXOS_SCR_LOAD_ANIM_OVER_BOTTOM, period_ms, 0, true);
    }
    else if (strequal(animation_type, "move left"))
    {
        sinxos_screen_load_anim(page_node->object, SINXOS_SCR_LOAD_ANIM_MOVE_LEFT, period_ms, 0, true);
    }
    else if (strequal(animation_type, "move right"))
    {
        sinxos_screen_load_anim(page_node->object, SINXOS_SCR_LOAD_ANIM_MOVE_RIGHT, period_ms, 0, true);
    }
    else if (strequal(animation_type, "move top"))
    {
        sinxos_screen_load_anim(page_node->object, SINXOS_SCR_LOAD_ANIM_MOVE_TOP, period_ms, 0, true);
    }
    else if (strequal(animation_type, "move bottom"))
    {
        sinxos_screen_load_anim(page_node->object, SINXOS_SCR_LOAD_ANIM_MOVE_BOTTOM, period_ms, 0, true);
    }
    else if (strequal(animation_type, "fade in"))
    {
        sinxos_screen_load_anim(page_node->object, SINXOS_SCR_LOAD_ANIM_FADE_IN, period_ms, 0, true);
    }
    else if (strequal(animation_type, "fade out"))
    {
        sinxos_screen_load_anim(page_node->object, SINXOS_SCR_LOAD_ANIM_FADE_OUT, period_ms, 0, true);
    }
    else if (strequal(animation_type, "out left"))
    {
        sinxos_screen_load_anim(page_node->object, SINXOS_SCR_LOAD_ANIM_OUT_LEFT, period_ms, 0, true);
    }
    else if (strequal(animation_type, "out right"))
    {
        sinxos_screen_load_anim(page_node->object, SINXOS_SCR_LOAD_ANIM_OUT_RIGHT, period_ms, 0, true);
    }
    else if (strequal(animation_type, "out top"))
    {
        sinxos_screen_load_anim(page_node->object, SINXOS_SCR_LOAD_ANIM_OUT_TOP, period_ms, 0, true);
    }
    else if (strequal(animation_type, "out bottom"))
    {
        sinxos_screen_load_anim(page_node->object, SINXOS_SCR_LOAD_ANIM_OUT_BOTTOM, period_ms, 0, true);
    }

    return tree;
}

#endif /*CONFIG_USE_PAGE*/