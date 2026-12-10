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

#include "../main.h"



static void main_page_btn_call_pressed_cb(sinxos_event_t* e);

static void main_page_guesture_cb(sinxos_event_t* e);

void regedit_main_page_event(ui_tree* tree)
{
    ui_tree_node* page_node = sinxos_find_node_by_name(tree, "page");
    sinxos_event_add_gesture(page_node->object, main_page_guesture_cb);

    ui_tree_node* btn_call_node = sinxos_find_node_by_name(tree, "btn_call");
    sinxos_event_add_pressed(btn_call_node->object, main_page_btn_call_pressed_cb);
}

void main_page_guesture_cb(sinxos_event_t* e)
{
    // sinxos_obj_t * screen = sinxos_event_get_current_target(e);
    sinxos_dir_t dir = sinxos_indev_get_gesture_dir(sinxos_indev_active());

    if(dir == SINXOS_DIR_LEFT)
    {
        printf("gusture: left \n");

        ui_tree* tree = sinxos_page_load("ui/apps_page.xml", "fade in", 200);
        regedit_apps_page_event(tree);

        // ui_tree_node* applist_node = sinxos_find_node_by_name(tree, "applist");
        // sinxos_list_add_button(applist_node->object, "images/lighting.json", 50, 50, 1, "test");
        // sinxos_list_add_button(applist_node->object, "", 0, 0, 0, "test");
        // sinxos_list_add_button(applist_node->object, "", 0, 0, 0, "test");
        // sinxos_list_add_button(applist_node->object, "", 0, 0, 0, "test");
        // sinxos_list_add_button(applist_node->object, "", 0, 0, 0, "test");
        // sinxos_list_add_button(applist_node->object, "", 0, 0, 0, "test");

        // sinxos_color_t bgcolor = sinxos_get_color_from_hex(COLOR_BOE_BLACK);
        // sinxos_obj_set_style_bg_color(applist_node->object, bgcolor, 0);
    }
    else if(dir == SINXOS_DIR_RIGHT)
    {
        printf("gusture: right \n");

        sinxos_display_t* disp = sinxos_empty_window_get_diaplay();
        sinxos_sdl_screen_set_theme(disp, 0);
    }
    else if(dir == SINXOS_DIR_TOP)
    {
        printf("gusture: top \n");

        sinxos_display_t* disp = sinxos_empty_window_get_diaplay();
        sinxos_sdl_screen_set_theme(disp, 1);
    }
    else if(dir == SINXOS_DIR_BOTTOM)
    {
        printf("gusture: bottom \n");
    }
}

void main_page_btn_call_pressed_cb(sinxos_event_t* e)
{
    printf("pressed\n");
    ui_tree* tree = sinxos_page_load("ui/sos_page.xml", "fade in", 200);
    regedit_sos_page_event(tree);
}

#endif