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



void sos_page_guesture_cb(sinxos_event_t* e)
{
    // sinxos_obj_t * screen = sinxos_event_get_current_target(e);
    sinxos_dir_t dir = sinxos_indev_get_gesture_dir(sinxos_indev_active());

    if(dir == SINXOS_DIR_LEFT)
    {
        printf("gusture: left \n");
    }
    else if(dir == SINXOS_DIR_RIGHT)
    {
        printf("gusture: right \n");
        ui_tree* tree = sinxos_page_load("ui/main_page.xml", "fade out", 200);
        regedit_main_page_event(tree);
    }
    else if(dir == SINXOS_DIR_TOP)
    {
        printf("gusture: top \n");
    }
    else if(dir == SINXOS_DIR_BOTTOM)
    {
        printf("gusture: bottom \n");
    }
}


void regedit_sos_page_event(ui_tree* tree)
{
    ui_tree_node* page_node = sinxos_find_node_by_name(tree, "page");
    sinxos_event_add_gesture(page_node->object, sos_page_guesture_cb);
}

#endif