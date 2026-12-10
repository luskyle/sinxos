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


#include "sinxos/gui/controls/ltd-tablist.h"
#include "sinxos/gui/controls/ltd-button.h"
#include "sinxos/gui/controls/ltd-text.h"
#include "sinxos/gui/controls/ltd-tablist-private.h"
#include "sinxos/stdio.h"


#ifdef CONFIG_USE_TABLIST

ltd_tablist* ltd_tablist_init()
{
    ltd_tablist* list = (ltd_tablist*)malloc(sizeof(ltd_tablist));
    list->heap_size = 1;
    list->size = 0;
    list->data = (ltd_tab**)malloc(sizeof(ltd_tab*) * list->heap_size);

    return list;
}

void ltd_tablist_add(ltd_tablist* list, ltd_tab* node)
{
    while (list->size >= list->heap_size) {
        list->heap_size *= 2;
        list->data = (ltd_tab**) realloc(list->data, sizeof(ltd_tab*) * list->heap_size);
    }

    list->data[list->size++] = node;
}

void ltd_tablist_free(ltd_tablist* list)
{
    for (int i = 0; i < list->size; i++)
    {
        free(list->data[i]);
    }
    free(list);
}


#define MY_CLASS    &ltd_tablist_class

static void ltd_tabview_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_tabview_event(const ltd_obj_class_t * class_p, ltd_event_t * e);
static void button_clicked_event_cb(ltd_event_t * e);
static void cont_scroll_end_event_cb(ltd_event_t * e);

/**********************
 *  STATIC VARIABLES
 **********************/
const ltd_obj_class_t ltd_tablist_class = {
    .constructor_cb = ltd_tabview_constructor,
    .event_cb = ltd_tabview_event,
    .width_def = LTD_PCT(100),
    .height_def = LTD_PCT(100),
    .base_class = &ltd_obj_class,
    .instance_size = sizeof(ltd_tab),
    .name = "tabview",
};

void ltd_tablist_set_active(ltd_obj_t * obj, uint32_t idx, ltd_anim_enable_t anim_en)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_tablist * tabview = (ltd_tablist *)obj;

    ltd_obj_t * cont = ltd_tablist_get_content(obj);
    ltd_obj_t * tab_bar = ltd_tablist_get_tab_bar(obj);

    uint32_t tab_cnt = ltd_tablist_get_tab_count(obj);
    if(idx >= tab_cnt) {
        idx = tab_cnt - 1;
    }

    /*To be sure ltd_obj_get_content_width will return valid value*/
    ltd_obj_update_layout(obj);

    if(cont == NULL) return;

    if((tabview->direction & LTD_DIR_VER) != 0) {
        int32_t gap = ltd_obj_get_style_pad_column(cont, LTD_PART_MAIN);
        int32_t w = ltd_obj_get_content_width(cont);
        if(ltd_obj_get_style_base_dir(obj, LTD_PART_MAIN) != LTD_BASE_DIR_RTL) {
            ltd_obj_scroll_to_x(cont, idx * (gap + w), anim_en);
        }
        else {
            int32_t id_rtl = -(int32_t)idx;
            ltd_obj_scroll_to_x(cont, (gap + w) * id_rtl, anim_en);
        }
    }
    else {
        int32_t gap = ltd_obj_get_style_pad_row(cont, LTD_PART_MAIN);
        int32_t h = ltd_obj_get_content_height(cont);
        ltd_obj_scroll_to_y(cont, idx * (gap + h), anim_en);
    }

    uint32_t i = 0;
    ltd_obj_t * button = ltd_obj_get_child_by_type(tab_bar, i, &ltd_button_class);
    while(button) {
        ltd_obj_set_state(button, LTD_STATE_CHECKED, i == idx);
        i++;
        button = ltd_obj_get_child_by_type(tab_bar, (int32_t)i, &ltd_button_class);
    }

    tabview->active_index = idx;
}

void ltd_tablist_set_direction(ltd_obj_t * obj, ltd_dir_t dir)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_tablist * tabview = (ltd_tablist *)obj;

    switch(dir) {
        case LTD_DIR_TOP:
            ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_COLUMN);
            break;
        case LTD_DIR_BOTTOM:
            ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_COLUMN_REVERSE);
            break;
        case LTD_DIR_LEFT:
            ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_ROW);
            break;
        case LTD_DIR_RIGHT:
            ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_ROW_REVERSE);
            break;
    }

    ltd_obj_t * tab_bar = ltd_tablist_get_tab_bar(obj);
    ltd_obj_t * cont = ltd_tablist_get_content(obj);

    switch(dir) {
        case LTD_DIR_TOP:
        case LTD_DIR_BOTTOM:
            ltd_obj_set_width(cont, LTD_PCT(100));
            ltd_obj_set_flex_grow(cont, 1);
            ltd_obj_set_flex_flow(tab_bar, LTD_FLEX_FLOW_ROW);
            ltd_obj_set_flex_flow(cont, LTD_FLEX_FLOW_ROW);
            ltd_obj_set_scroll_snap_x(cont, LTD_SCROLL_SNAP_CENTER);
            ltd_obj_set_scroll_snap_y(cont, LTD_SCROLL_SNAP_NONE);
            break;
        case LTD_DIR_LEFT:
        case LTD_DIR_RIGHT:
            ltd_obj_set_height(cont, LTD_PCT(100));
            ltd_obj_set_flex_grow(cont, 1);
            ltd_obj_set_flex_flow(tab_bar, LTD_FLEX_FLOW_COLUMN);
            ltd_obj_set_flex_flow(cont, LTD_FLEX_FLOW_COLUMN);
            ltd_obj_set_scroll_snap_x(cont, LTD_SCROLL_SNAP_NONE);
            ltd_obj_set_scroll_snap_y(cont, LTD_SCROLL_SNAP_CENTER);
            break;
    }

    bool was_ver = tabview->direction & LTD_DIR_VER;
    bool now_ver = dir & LTD_DIR_VER;

    if(was_ver != now_ver) {
        int32_t dpi = ltd_display_get_dpi(ltd_obj_get_display(obj));
        if(now_ver) {
            ltd_obj_set_size(tab_bar, ltd_pct(100), dpi / 2);
        }
        else {
            ltd_obj_set_size(tab_bar, dpi, ltd_pct(100));
        }
    }
    tabview->direction = dir;
}

void ltd_tablist_set_tab_bar_size(ltd_obj_t * obj, int32_t size)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_tablist * tabview = (ltd_tablist *)obj;

    ltd_obj_t * tab_bar = ltd_tablist_get_tab_bar(obj);
    if(tabview->direction & LTD_DIR_VER) {
        ltd_obj_set_height(tab_bar, size);
    }
    else {
        ltd_obj_set_width(tab_bar, size);
    }

}

ltd_obj_t * ltd_tablist_get_content(ltd_obj_t * tv)
{
    return ltd_obj_get_child(tv, 1);
}

ltd_obj_t * ltd_tablist_get_tab_bar(ltd_obj_t * tv)
{
    return ltd_obj_get_child(tv, 0);
}


static void ltd_tabview_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_tablist * tabview = (ltd_tablist *)obj;
    tabview->direction = LTD_DIR_NONE;  /*Invalid value to apply the default TOP direction correctly*/

    ltd_obj_set_size(obj, LTD_PCT(100), LTD_PCT(100));

    ltd_obj_t * cont;

    ltd_obj_create(obj);
    cont = ltd_obj_create(obj);
    ltd_obj_set_flex_flow(cont, LTD_FLEX_FLOW_ROW);

    ltd_obj_add_event_cb(cont, cont_scroll_end_event_cb, GUI_EVENT_ALL, NULL);
    ltd_obj_set_scrollbar_mode(cont, LTD_SCROLLBAR_MODE_OFF);
    ltd_tablist_set_tab_bar_position(obj, LTD_DIR_TOP);

    ltd_obj_add_flag(cont, LTD_OBJ_FLAG_SCROLL_ONE);
    ltd_obj_remove_flag(cont, LTD_OBJ_FLAG_SCROLL_ON_FOCUS);
}

static void ltd_tabview_event(const ltd_obj_class_t * class_p, ltd_event_t * e)
{
    bool res = ltd_obj_event_base(&ltd_tablist_class, e);
    if(res != true) return;

    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * target = ltd_event_get_current_target(e);

    if(code == GUI_EVENT_SIZE_CHANGED) {
        ltd_tablist_set_active(target, ltd_tablist_get_tab_active(target), LTD_ANIM_OFF);
    }
}

static void button_clicked_event_cb(ltd_event_t * e)
{
    ltd_obj_t * button = ltd_event_get_current_target(e);

    ltd_obj_t * tv = ltd_obj_get_parent(ltd_obj_get_parent(button));
    int32_t idx = ltd_obj_get_index_by_type(button, &ltd_button_class);
    ltd_tablist_set_active(tv, idx, LTD_ANIM_OFF);
}

static void cont_scroll_end_event_cb(ltd_event_t * e)
{
    ltd_obj_t * cont = ltd_event_get_current_target(e);
    ltd_gui_event_code_t code = ltd_event_get_code(e);

    ltd_obj_t * tv = ltd_obj_get_parent(cont);
    ltd_tablist * tv_obj = (ltd_tablist *)tv;
    if(code == GUI_EVENT_LAYOUT_CHANGED) {
        ltd_tablist_set_active(tv, ltd_tablist_get_tab_active(tv), LTD_ANIM_OFF);
    }
    else if(code == GUI_EVENT_SCROLL_END) {
        ltd_indev_t * indev = ltd_indev_active();
        if(indev && indev->state == LTD_INDEV_STATE_PRESSED) {
            return;
        }

        ltd_point_t p;
        ltd_obj_get_scroll_end(cont, &p);

        int32_t t;
        if((tv_obj->direction & LTD_DIR_VER) != 0) {
            int32_t w = ltd_obj_get_content_width(cont);
            if(ltd_obj_get_style_base_dir(tv, LTD_PART_MAIN) == LTD_BASE_DIR_RTL)  t = -(p.x - w / 2) / w;
            else t = (p.x + w / 2) / w;
        }
        else {
            int32_t h = ltd_obj_get_content_height(cont);
            t = (p.y + h / 2) / h;
        }

        if(t < 0) t = 0;
        bool new_tab = false;
        if(t != (int32_t)ltd_tablist_get_tab_active(tv)) new_tab = true;

        /*If not scrolled by an indev set the tab immediately*/
        if(ltd_indev_active()) {
            ltd_tablist_set_active(tv, t, LTD_ANIM_ON);
        }
        else {
            ltd_tablist_set_active(tv, t, LTD_ANIM_OFF);
        }

        if(new_tab) ltd_obj_send_event(tv, GUI_EVENT_VALUE_CHANGED, NULL);
    }
}


/**
 * PUBLIC FUNCTIONS
 */

ltd_tab* ltd_tab_create(ltd_obj_t* obj, const char * name)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_tab* tab = (ltd_tab*)malloc(sizeof(ltd_tab));

    ltd_obj_t * cont = ltd_tablist_get_content(obj);

    ltd_obj_t * page = ltd_obj_create(cont);
    ltd_obj_set_size(page, ltd_pct(100), ltd_pct(100));
    uint32_t tab_idx = ltd_obj_get_child_count(cont);

    ltd_obj_t * tab_bar = ltd_tablist_get_tab_bar(obj);

    ltd_obj_t * button = ltd_button_create(tab_bar, "primary", GUI_BRAND_COLOR);
    ltd_obj_set_flex_grow(button, 1);
    ltd_obj_set_size(button, ltd_pct(100), ltd_pct(100));
    ltd_obj_add_event_cb(button, button_clicked_event_cb, GUI_EVENT_CLICKED, NULL);
    ltd_group_t * g = ltd_group_get_default();
    if(g) ltd_group_add_obj(g, button);

    ltd_obj_t * label = ltd_text_create(button, name);
    ltd_obj_center(label);

    if(tab_idx == 1) {
        ltd_tablist_set_active(obj, 0, LTD_ANIM_OFF);
    }

    tab->obj = page;
    return tab;
}

void ltd_tablist_add_tab(ltd_tablist* list, char* name)
{
    ltd_tab* tab = ltd_tab_create(list, name);
    tab->index = ++list->size;
    tab->obj = tab;
    ltd_tablist_add(list, tab);
}

ltd_tablist* ltd_tablist_create(ltd_obj_t* parent)
{
    LTD_LOG_INFO("begin");

    ltd_obj_t * tablist = ltd_obj_class_create_obj(&ltd_tablist_class, parent);
    ltd_obj_class_init_obj(tablist);

    ltd_tablist* list = ltd_tablist_init();
    list->direction = LTD_DIR_NONE;
    list->obj = tablist;

    ltd_tablist_add_tab(tablist, "tab1");
    ltd_tablist_add_tab(tablist, "tab2");

    ltd_obj_remove_state(tablist, LTD_STATE_FOCUSED);

    return list;
}

void ltd_tablist_add_obj(ltd_tablist* list, int index, ltd_obj_t* obj)
{
    if(index > list->size -1 || index < 0)
    {
        LTD_LOG_WARN("target tab %d is not exist", index);
        return;
    }

    obj->parent = list->data[index]->obj;
    ltd_obj_scroll_to_view_recursive(obj, LTD_ANIM_ON);
}

void ltd_tablist_rename_tab(ltd_tablist* list, int index, char* name)
{
    if(index > list->size -1 || index < 0)
    {
        LTD_LOG_WARN("target tab %d is not exist", index);
        return;
    }

    LTD_ASSERT_OBJ(list->data[index]->obj, MY_CLASS);

    ltd_obj_t * tab_bar = ltd_tablist_get_tab_bar(list->data[index]->obj);
    ltd_obj_t * button = ltd_obj_get_child_by_type(tab_bar, index, &ltd_button_class);
    ltd_obj_t * label = ltd_obj_get_child_by_type(button, 0, &ltd_text_class);
    ltd_text_set_text(label, name);
}

uint32_t ltd_tablist_get_tab_active(ltd_tablist* tablist)
{
    return tablist->active_index;
}

uint32_t ltd_tablist_get_tab_count(ltd_tablist* tablist)
{
    return tablist->size;
}

#endif /*CONFIG_USE_TABLIST*/