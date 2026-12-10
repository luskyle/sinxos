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


#include "sinxos/gui/controls/sinxos-tablist.h"
#include "sinxos/gui/controls/sinxos-button.h"
#include "sinxos/gui/controls/sinxos-text.h"
#include "sinxos/gui/controls/sinxos-tablist-private.h"
#include "sinxos/stdio.h"


#ifdef CONFIG_USE_TABLIST

sinxos_tablist* sinxos_tablist_init()
{
    sinxos_tablist* list = (sinxos_tablist*)malloc(sizeof(sinxos_tablist));
    list->heap_size = 1;
    list->size = 0;
    list->data = (sinxos_tab**)malloc(sizeof(sinxos_tab*) * list->heap_size);

    return list;
}

void sinxos_tablist_add(sinxos_tablist* list, sinxos_tab* node)
{
    while (list->size >= list->heap_size) {
        list->heap_size *= 2;
        list->data = (sinxos_tab**) realloc(list->data, sizeof(sinxos_tab*) * list->heap_size);
    }

    list->data[list->size++] = node;
}

void sinxos_tablist_free(sinxos_tablist* list)
{
    for (int i = 0; i < list->size; i++)
    {
        free(list->data[i]);
    }
    free(list);
}


#define MY_CLASS    &sinxos_tablist_class

static void sinxos_tabview_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_tabview_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);
static void button_clicked_event_cb(sinxos_event_t * e);
static void cont_scroll_end_event_cb(sinxos_event_t * e);

/**********************
 *  STATIC VARIABLES
 **********************/
const sinxos_obj_class_t sinxos_tablist_class = {
    .constructor_cb = sinxos_tabview_constructor,
    .event_cb = sinxos_tabview_event,
    .width_def = SINXOS_PCT(100),
    .height_def = SINXOS_PCT(100),
    .base_class = &sinxos_obj_class,
    .instance_size = sizeof(sinxos_tab),
    .name = "tabview",
};

void sinxos_tablist_set_active(sinxos_obj_t * obj, uint32_t idx, sinxos_anim_enable_t anim_en)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_tablist * tabview = (sinxos_tablist *)obj;

    sinxos_obj_t * cont = sinxos_tablist_get_content(obj);
    sinxos_obj_t * tab_bar = sinxos_tablist_get_tab_bar(obj);

    uint32_t tab_cnt = sinxos_tablist_get_tab_count(obj);
    if(idx >= tab_cnt) {
        idx = tab_cnt - 1;
    }

    /*To be sure sinxos_obj_get_content_width will return valid value*/
    sinxos_obj_update_layout(obj);

    if(cont == NULL) return;

    if((tabview->direction & SINXOS_DIR_VER) != 0) {
        int32_t gap = sinxos_obj_get_style_pad_column(cont, SINXOS_PART_MAIN);
        int32_t w = sinxos_obj_get_content_width(cont);
        if(sinxos_obj_get_style_base_dir(obj, SINXOS_PART_MAIN) != SINXOS_BASE_DIR_RTL) {
            sinxos_obj_scroll_to_x(cont, idx * (gap + w), anim_en);
        }
        else {
            int32_t id_rtl = -(int32_t)idx;
            sinxos_obj_scroll_to_x(cont, (gap + w) * id_rtl, anim_en);
        }
    }
    else {
        int32_t gap = sinxos_obj_get_style_pad_row(cont, SINXOS_PART_MAIN);
        int32_t h = sinxos_obj_get_content_height(cont);
        sinxos_obj_scroll_to_y(cont, idx * (gap + h), anim_en);
    }

    uint32_t i = 0;
    sinxos_obj_t * button = sinxos_obj_get_child_by_type(tab_bar, i, &sinxos_button_class);
    while(button) {
        sinxos_obj_set_state(button, SINXOS_STATE_CHECKED, i == idx);
        i++;
        button = sinxos_obj_get_child_by_type(tab_bar, (int32_t)i, &sinxos_button_class);
    }

    tabview->active_index = idx;
}

void sinxos_tablist_set_direction(sinxos_obj_t * obj, sinxos_dir_t dir)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_tablist * tabview = (sinxos_tablist *)obj;

    switch(dir) {
        case SINXOS_DIR_TOP:
            sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_COLUMN);
            break;
        case SINXOS_DIR_BOTTOM:
            sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_COLUMN_REVERSE);
            break;
        case SINXOS_DIR_LEFT:
            sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_ROW);
            break;
        case SINXOS_DIR_RIGHT:
            sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_ROW_REVERSE);
            break;
    }

    sinxos_obj_t * tab_bar = sinxos_tablist_get_tab_bar(obj);
    sinxos_obj_t * cont = sinxos_tablist_get_content(obj);

    switch(dir) {
        case SINXOS_DIR_TOP:
        case SINXOS_DIR_BOTTOM:
            sinxos_obj_set_width(cont, SINXOS_PCT(100));
            sinxos_obj_set_flex_grow(cont, 1);
            sinxos_obj_set_flex_flow(tab_bar, SINXOS_FLEX_FLOW_ROW);
            sinxos_obj_set_flex_flow(cont, SINXOS_FLEX_FLOW_ROW);
            sinxos_obj_set_scroll_snap_x(cont, SINXOS_SCROLL_SNAP_CENTER);
            sinxos_obj_set_scroll_snap_y(cont, SINXOS_SCROLL_SNAP_NONE);
            break;
        case SINXOS_DIR_LEFT:
        case SINXOS_DIR_RIGHT:
            sinxos_obj_set_height(cont, SINXOS_PCT(100));
            sinxos_obj_set_flex_grow(cont, 1);
            sinxos_obj_set_flex_flow(tab_bar, SINXOS_FLEX_FLOW_COLUMN);
            sinxos_obj_set_flex_flow(cont, SINXOS_FLEX_FLOW_COLUMN);
            sinxos_obj_set_scroll_snap_x(cont, SINXOS_SCROLL_SNAP_NONE);
            sinxos_obj_set_scroll_snap_y(cont, SINXOS_SCROLL_SNAP_CENTER);
            break;
    }

    bool was_ver = tabview->direction & SINXOS_DIR_VER;
    bool now_ver = dir & SINXOS_DIR_VER;

    if(was_ver != now_ver) {
        int32_t dpi = sinxos_display_get_dpi(sinxos_obj_get_display(obj));
        if(now_ver) {
            sinxos_obj_set_size(tab_bar, sinxos_pct(100), dpi / 2);
        }
        else {
            sinxos_obj_set_size(tab_bar, dpi, sinxos_pct(100));
        }
    }
    tabview->direction = dir;
}

void sinxos_tablist_set_tab_bar_size(sinxos_obj_t * obj, int32_t size)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_tablist * tabview = (sinxos_tablist *)obj;

    sinxos_obj_t * tab_bar = sinxos_tablist_get_tab_bar(obj);
    if(tabview->direction & SINXOS_DIR_VER) {
        sinxos_obj_set_height(tab_bar, size);
    }
    else {
        sinxos_obj_set_width(tab_bar, size);
    }

}

sinxos_obj_t * sinxos_tablist_get_content(sinxos_obj_t * tv)
{
    return sinxos_obj_get_child(tv, 1);
}

sinxos_obj_t * sinxos_tablist_get_tab_bar(sinxos_obj_t * tv)
{
    return sinxos_obj_get_child(tv, 0);
}


static void sinxos_tabview_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_tablist * tabview = (sinxos_tablist *)obj;
    tabview->direction = SINXOS_DIR_NONE;  /*Invalid value to apply the default TOP direction correctly*/

    sinxos_obj_set_size(obj, SINXOS_PCT(100), SINXOS_PCT(100));

    sinxos_obj_t * cont;

    sinxos_obj_create(obj);
    cont = sinxos_obj_create(obj);
    sinxos_obj_set_flex_flow(cont, SINXOS_FLEX_FLOW_ROW);

    sinxos_obj_add_event_cb(cont, cont_scroll_end_event_cb, GUI_EVENT_ALL, NULL);
    sinxos_obj_set_scrollbar_mode(cont, SINXOS_SCROLLBAR_MODE_OFF);
    sinxos_tablist_set_tab_bar_position(obj, SINXOS_DIR_TOP);

    sinxos_obj_add_flag(cont, SINXOS_OBJ_FLAG_SCROLL_ONE);
    sinxos_obj_remove_flag(cont, SINXOS_OBJ_FLAG_SCROLL_ON_FOCUS);
}

static void sinxos_tabview_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    bool res = sinxos_obj_event_base(&sinxos_tablist_class, e);
    if(res != true) return;

    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * target = sinxos_event_get_current_target(e);

    if(code == GUI_EVENT_SIZE_CHANGED) {
        sinxos_tablist_set_active(target, sinxos_tablist_get_tab_active(target), SINXOS_ANIM_OFF);
    }
}

static void button_clicked_event_cb(sinxos_event_t * e)
{
    sinxos_obj_t * button = sinxos_event_get_current_target(e);

    sinxos_obj_t * tv = sinxos_obj_get_parent(sinxos_obj_get_parent(button));
    int32_t idx = sinxos_obj_get_index_by_type(button, &sinxos_button_class);
    sinxos_tablist_set_active(tv, idx, SINXOS_ANIM_OFF);
}

static void cont_scroll_end_event_cb(sinxos_event_t * e)
{
    sinxos_obj_t * cont = sinxos_event_get_current_target(e);
    sinxos_gui_event_code_t code = sinxos_event_get_code(e);

    sinxos_obj_t * tv = sinxos_obj_get_parent(cont);
    sinxos_tablist * tv_obj = (sinxos_tablist *)tv;
    if(code == GUI_EVENT_LAYOUT_CHANGED) {
        sinxos_tablist_set_active(tv, sinxos_tablist_get_tab_active(tv), SINXOS_ANIM_OFF);
    }
    else if(code == GUI_EVENT_SCROLL_END) {
        sinxos_indev_t * indev = sinxos_indev_active();
        if(indev && indev->state == SINXOS_INDEV_STATE_PRESSED) {
            return;
        }

        sinxos_point_t p;
        sinxos_obj_get_scroll_end(cont, &p);

        int32_t t;
        if((tv_obj->direction & SINXOS_DIR_VER) != 0) {
            int32_t w = sinxos_obj_get_content_width(cont);
            if(sinxos_obj_get_style_base_dir(tv, SINXOS_PART_MAIN) == SINXOS_BASE_DIR_RTL)  t = -(p.x - w / 2) / w;
            else t = (p.x + w / 2) / w;
        }
        else {
            int32_t h = sinxos_obj_get_content_height(cont);
            t = (p.y + h / 2) / h;
        }

        if(t < 0) t = 0;
        bool new_tab = false;
        if(t != (int32_t)sinxos_tablist_get_tab_active(tv)) new_tab = true;

        /*If not scrolled by an indev set the tab immediately*/
        if(sinxos_indev_active()) {
            sinxos_tablist_set_active(tv, t, SINXOS_ANIM_ON);
        }
        else {
            sinxos_tablist_set_active(tv, t, SINXOS_ANIM_OFF);
        }

        if(new_tab) sinxos_obj_send_event(tv, GUI_EVENT_VALUE_CHANGED, NULL);
    }
}


/**
 * PUBLIC FUNCTIONS
 */

sinxos_tab* sinxos_tab_create(sinxos_obj_t* obj, const char * name)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_tab* tab = (sinxos_tab*)malloc(sizeof(sinxos_tab));

    sinxos_obj_t * cont = sinxos_tablist_get_content(obj);

    sinxos_obj_t * page = sinxos_obj_create(cont);
    sinxos_obj_set_size(page, sinxos_pct(100), sinxos_pct(100));
    uint32_t tab_idx = sinxos_obj_get_child_count(cont);

    sinxos_obj_t * tab_bar = sinxos_tablist_get_tab_bar(obj);

    sinxos_obj_t * button = sinxos_button_create(tab_bar, "primary", GUI_BRAND_COLOR);
    sinxos_obj_set_flex_grow(button, 1);
    sinxos_obj_set_size(button, sinxos_pct(100), sinxos_pct(100));
    sinxos_obj_add_event_cb(button, button_clicked_event_cb, GUI_EVENT_CLICKED, NULL);
    sinxos_group_t * g = sinxos_group_get_default();
    if(g) sinxos_group_add_obj(g, button);

    sinxos_obj_t * label = sinxos_text_create(button, name);
    sinxos_obj_center(label);

    if(tab_idx == 1) {
        sinxos_tablist_set_active(obj, 0, SINXOS_ANIM_OFF);
    }

    tab->obj = page;
    return tab;
}

void sinxos_tablist_add_tab(sinxos_tablist* list, char* name)
{
    sinxos_tab* tab = sinxos_tab_create(list, name);
    tab->index = ++list->size;
    tab->obj = tab;
    sinxos_tablist_add(list, tab);
}

sinxos_tablist* sinxos_tablist_create(sinxos_obj_t* parent)
{
    SINXOS_LOG_INFO("begin");

    sinxos_obj_t * tablist = sinxos_obj_class_create_obj(&sinxos_tablist_class, parent);
    sinxos_obj_class_init_obj(tablist);

    sinxos_tablist* list = sinxos_tablist_init();
    list->direction = SINXOS_DIR_NONE;
    list->obj = tablist;

    sinxos_tablist_add_tab(tablist, "tab1");
    sinxos_tablist_add_tab(tablist, "tab2");

    sinxos_obj_remove_state(tablist, SINXOS_STATE_FOCUSED);

    return list;
}

void sinxos_tablist_add_obj(sinxos_tablist* list, int index, sinxos_obj_t* obj)
{
    if(index > list->size -1 || index < 0)
    {
        SINXOS_LOG_WARN("target tab %d is not exist", index);
        return;
    }

    obj->parent = list->data[index]->obj;
    sinxos_obj_scroll_to_view_recursive(obj, SINXOS_ANIM_ON);
}

void sinxos_tablist_rename_tab(sinxos_tablist* list, int index, char* name)
{
    if(index > list->size -1 || index < 0)
    {
        SINXOS_LOG_WARN("target tab %d is not exist", index);
        return;
    }

    SINXOS_ASSERT_OBJ(list->data[index]->obj, MY_CLASS);

    sinxos_obj_t * tab_bar = sinxos_tablist_get_tab_bar(list->data[index]->obj);
    sinxos_obj_t * button = sinxos_obj_get_child_by_type(tab_bar, index, &sinxos_button_class);
    sinxos_obj_t * label = sinxos_obj_get_child_by_type(button, 0, &sinxos_text_class);
    sinxos_text_set_text(label, name);
}

uint32_t sinxos_tablist_get_tab_active(sinxos_tablist* tablist)
{
    return tablist->active_index;
}

uint32_t sinxos_tablist_get_tab_count(sinxos_tablist* tablist)
{
    return tablist->size;
}

#endif /*CONFIG_USE_TABLIST*/