/******************************************************************************
* MIT licence
*
* Copyright (c) 2021 LVGL Kft
* 
* Permission is hereby granted, free of charge, to any person obtaining a copy 
* of this software and associated documentation files (the “Software”), to deal 
* in the Software without restriction, including without limitation the rights 
* to use, copy, modify, merge, publish, distribute, sublicense, and/or sell 
* copies of the Software, and to permit persons to whom the Software is furnished
* to do so, subject to the following conditions:
* 
* The above copyright notice and this permission notice shall be included in all 
* copies or substantial portions of the Software.
* 
* THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, 
* INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR 
* PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE 
* FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR 
* OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER 
* DEALINGS IN THE SOFTWARE.
*
********************************************************************************/

#include "sinxos/gui/controls/ltd-menu.h"
#include "sinxos/gui/controls/ltd-layout.h"
#include "sinxos/gui/controls/ltd-text.h"
#include "sinxos/gui/controls/ltd-button.h"
#include "sinxos/gui/controls/ltd-image.h"
#include "sinxos/string.h"
#include "sinxos/assert.h"

#ifdef CONFIG_USE_MENU

#define MY_CLASS &ltd_menu_class


static void ltd_menu_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_menu_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_menu_page_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_menu_page_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_menu_cont_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_menu_section_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);

const ltd_obj_class_t ltd_menu_class = {
    .constructor_cb = ltd_menu_constructor,
    .destructor_cb = ltd_menu_destructor,
    .base_class = &ltd_obj_class,
    .width_def = (CONFIG_DPI * 3) / 2,
    .height_def = CONFIG_DPI * 2,
    .instance_size = sizeof(ltd_menu_t),
    .name = "menu",
};

const ltd_obj_class_t ltd_menu_page_class = {
    .constructor_cb = ltd_menu_page_constructor,
    .destructor_cb = ltd_menu_page_destructor,
    .base_class = &ltd_obj_class,
    .width_def = LTD_PCT(100),
    .height_def = LTD_SIZE_CONTENT,
    .instance_size = sizeof(ltd_menu_page_t),
    .name = "menu-page",
};

const ltd_obj_class_t ltd_menu_cont_class = {
    .constructor_cb = ltd_menu_cont_constructor,
    .base_class = &ltd_obj_class,
    .width_def = LTD_PCT(100),
    .height_def = LTD_SIZE_CONTENT,
    .name = "menu-cont",
};

const ltd_obj_class_t ltd_menu_section_class = {
    .constructor_cb = ltd_menu_section_constructor,
    .base_class = &ltd_obj_class,
    .width_def = LTD_PCT(100),
    .height_def = LTD_SIZE_CONTENT,
    .name = "menu-section",
};

const ltd_obj_class_t ltd_menu_separator_class = {
    .base_class = &ltd_obj_class,
    .width_def = LTD_SIZE_CONTENT,
    .height_def = LTD_SIZE_CONTENT,
    .name = "menu-separator",
};

const ltd_obj_class_t ltd_menu_sidebar_cont_class = {
    .base_class = &ltd_obj_class,
};

const ltd_obj_class_t ltd_menu_main_cont_class = {
    .base_class = &ltd_obj_class,
};

const ltd_obj_class_t ltd_menu_main_header_cont_class = {
    .base_class = &ltd_obj_class,
};

const ltd_obj_class_t ltd_menu_sidebar_header_cont_class = {
    .base_class = &ltd_obj_class,
};

static void ltd_menu_refr(ltd_obj_t * obj);
static void ltd_menu_refr_sidebar_header_mode(ltd_obj_t * obj);
static void ltd_menu_refr_main_header_mode(ltd_obj_t * obj);
static void ltd_menu_load_page_event_cb(ltd_event_t * e);
static void ltd_menu_obj_delete_event_cb(ltd_event_t * e);
static void ltd_menu_back_event_cb(ltd_event_t * e);
static void ltd_menu_value_changed_event_cb(ltd_event_t * e);

bool ltd_menu_item_back_button_is_root(ltd_obj_t * menu, ltd_obj_t * obj);
void ltd_menu_clear_history(ltd_obj_t * obj);

ltd_obj_t * ltd_menu_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

ltd_obj_t * ltd_menu_page_create(ltd_obj_t * parent, char const * const title)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_menu_page_class, parent);
    ltd_obj_class_init_obj(obj);

    ltd_menu_page_t * page = (ltd_menu_page_t *)obj;
    /* Initialise the object */
    page->title        = NULL;
    page->static_title = false;
    ltd_menu_set_page_title(obj, title);

    return obj;
}

ltd_obj_t * ltd_menu_cont_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_menu_cont_class, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

ltd_obj_t * ltd_menu_section_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_menu_section_class, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

ltd_obj_t * ltd_menu_separator_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_menu_separator_class, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

void ltd_menu_refr(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_menu_t * menu = (ltd_menu_t *)obj;
    ltd_ll_t * history_ll = &(menu->history_ll);

    /* The current menu */
    ltd_menu_history_t * act_hist = ltd_ll_get_head(history_ll);

    ltd_obj_t * page = NULL;

    if(act_hist != NULL) {
        page = act_hist->page;
        /* Delete the current item from the history */
        ltd_ll_remove(history_ll, act_hist);
        free(act_hist);
        menu->cur_depth--;
    }

    /* Set it */
    ltd_menu_set_page(obj, page);
}

/*=====================
 * Setter functions
 *====================*/

void ltd_menu_set_page(ltd_obj_t * obj, ltd_obj_t * page)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_menu_t * menu = (ltd_menu_t *)obj;

    /* Hide previous page */
    if(menu->main_page != NULL) {
        ltd_obj_set_parent(menu->main_page, menu->storage);
    }

    if(page != NULL) {
        /* Add a new node */
        ltd_ll_t * history_ll = &(menu->history_ll);
        ltd_menu_history_t * new_node = ltd_ll_ins_head(history_ll);
        assert(new_node);
        new_node->page = page;
        menu->cur_depth++;

        /* Place page in main */
        ltd_obj_set_parent(page, menu->main);
    }
    else {
        /* Empty page, clear history */
        ltd_menu_clear_history(obj);
    }

    menu->main_page = page;

    /* If there is a selected tab, update checked state */
    if(menu->selected_tab != NULL) {
        if(menu->sidebar_page != NULL) {
            ltd_obj_add_state(menu->selected_tab, LTD_STATE_CHECKED);
        }
        else {
            ltd_obj_remove_state(menu->selected_tab, LTD_STATE_CHECKED);
        }
    }

    /* Back btn management */
    if(menu->sidebar_page != NULL) {
        /* With sidebar enabled */
        if(menu->sidebar_generated) {
            if(menu->mode_root_back_btn == LTD_MENU_ROOT_BACK_BUTTON_ENABLED) {
                /* Root back btn is always shown if enabled*/
                ltd_obj_remove_flag(menu->sidebar_header_back_btn, LTD_OBJ_FLAG_HIDDEN);
                ltd_obj_add_flag(menu->sidebar_header_back_btn, LTD_OBJ_FLAG_CLICKABLE);
            }
            else {
                ltd_obj_add_flag(menu->sidebar_header_back_btn, LTD_OBJ_FLAG_HIDDEN);
                ltd_obj_remove_flag(menu->sidebar_header_back_btn, LTD_OBJ_FLAG_CLICKABLE);
            }
        }

        if(menu->cur_depth >= 2) {
            ltd_obj_remove_flag(menu->main_header_back_btn, LTD_OBJ_FLAG_HIDDEN);
            ltd_obj_add_flag(menu->main_header_back_btn, LTD_OBJ_FLAG_CLICKABLE);
        }
        else {
            ltd_obj_add_flag(menu->main_header_back_btn, LTD_OBJ_FLAG_HIDDEN);
            ltd_obj_remove_flag(menu->main_header_back_btn, LTD_OBJ_FLAG_CLICKABLE);
        }
    }
    else {
        /* With sidebar disabled */
        if(menu->cur_depth >= 2 || menu->mode_root_back_btn == LTD_MENU_ROOT_BACK_BUTTON_ENABLED) {
            ltd_obj_remove_flag(menu->main_header_back_btn, LTD_OBJ_FLAG_HIDDEN);
            ltd_obj_add_flag(menu->main_header_back_btn, LTD_OBJ_FLAG_CLICKABLE);
        }
        else {
            ltd_obj_add_flag(menu->main_header_back_btn, LTD_OBJ_FLAG_HIDDEN);
            ltd_obj_remove_flag(menu->main_header_back_btn, LTD_OBJ_FLAG_CLICKABLE);
        }
    }

    ltd_obj_send_event((ltd_obj_t *)menu, GUI_EVENT_VALUE_CHANGED, NULL);

    ltd_menu_refr_main_header_mode(obj);
}

void ltd_menu_set_sidebar_page(ltd_obj_t * obj, ltd_obj_t * page)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_menu_t * menu = (ltd_menu_t *)obj;

    /* Sidebar management*/
    if(page != NULL) {
        /* Sidebar should be enabled */
        if(!menu->sidebar_generated) {
            /* Create sidebar */
            ltd_obj_t * sidebar_cont = ltd_obj_class_create_obj(&ltd_menu_sidebar_cont_class, obj);
            ltd_obj_class_init_obj(sidebar_cont);
            ltd_obj_move_to_index(sidebar_cont, 1);
            ltd_obj_set_size(sidebar_cont, LTD_PCT(30), LTD_PCT(100));
            ltd_obj_set_flex_flow(sidebar_cont, LTD_FLEX_FLOW_COLUMN);
            ltd_obj_add_flag(sidebar_cont, LTD_OBJ_FLAG_EVENT_BUBBLE);
            ltd_obj_remove_flag(sidebar_cont, LTD_OBJ_FLAG_CLICKABLE);
            menu->sidebar = sidebar_cont;

            ltd_obj_t * sidebar_header = ltd_obj_class_create_obj(&ltd_menu_sidebar_header_cont_class, sidebar_cont);
            ltd_obj_class_init_obj(sidebar_header);
            ltd_obj_set_size(sidebar_header, LTD_PCT(100), LTD_SIZE_CONTENT);
            ltd_obj_set_flex_flow(sidebar_header, LTD_FLEX_FLOW_ROW);
            ltd_obj_set_flex_align(sidebar_header, LTD_FLEX_ALIGN_START, LTD_FLEX_ALIGN_CENTER, LTD_FLEX_ALIGN_CENTER);
            ltd_obj_remove_flag(sidebar_header, LTD_OBJ_FLAG_CLICKABLE);
            ltd_obj_add_flag(sidebar_header, LTD_OBJ_FLAG_EVENT_BUBBLE);
            menu->sidebar_header = sidebar_header;

            ltd_obj_t * sidebar_header_back_btn = ltd_button_create(menu->sidebar_header, "primary", GUI_BRAND_COLOR);
            ltd_obj_add_event_cb(sidebar_header_back_btn, ltd_menu_back_event_cb, GUI_EVENT_CLICKED, menu);
            ltd_obj_add_flag(sidebar_header_back_btn, LTD_OBJ_FLAG_EVENT_BUBBLE);
            ltd_obj_set_flex_flow(sidebar_header_back_btn, LTD_FLEX_FLOW_ROW);
            menu->sidebar_header_back_btn = sidebar_header_back_btn;

            ltd_obj_t * sidebar_header_back_icon = ltd_image_create(menu->sidebar_header_back_btn, LTD_SYMBOL_LEFT);

            ltd_obj_t * sidebar_header_title = ltd_text_create(menu->sidebar_header, NULL);
            ltd_obj_add_flag(sidebar_header_title, LTD_OBJ_FLAG_HIDDEN);
            menu->sidebar_header_title = sidebar_header_title;

            menu->sidebar_generated = true;
        }

        ltd_obj_set_parent(page, menu->sidebar);

        ltd_menu_refr_sidebar_header_mode(obj);
    }
    else {
        /* Sidebar should be disabled */
        if(menu->sidebar_generated) {
            ltd_obj_set_parent(menu->sidebar_page, menu->storage);
            ltd_obj_delete(menu->sidebar);

            menu->sidebar_generated = false;
        }
    }

    menu->sidebar_page = page;
    ltd_menu_refr(obj);
}

void ltd_menu_set_mode_header(ltd_obj_t * obj, ltd_menu_mode_header_t mode)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_menu_t * menu = (ltd_menu_t *)obj;

    if(menu->mode_header != mode) {
        menu->mode_header = mode;
        ltd_menu_refr_main_header_mode(obj);
        if(menu->sidebar_generated) ltd_menu_refr_sidebar_header_mode(obj);
    }
}

void ltd_menu_set_mode_root_back_button(ltd_obj_t * obj, ltd_menu_mode_root_back_button_t mode)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_menu_t * menu = (ltd_menu_t *)obj;

    if(menu->mode_root_back_btn != mode) {
        menu->mode_root_back_btn = mode;
        ltd_menu_refr(obj);
    }
}

void ltd_menu_set_load_page_event(ltd_obj_t * menu, ltd_obj_t * obj, ltd_obj_t * page)
{
    LTD_ASSERT_OBJ(menu, MY_CLASS);

    ltd_obj_add_flag(obj, LTD_OBJ_FLAG_CLICKABLE);
    ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_SCROLLABLE);
    ltd_obj_add_flag(obj, LTD_OBJ_FLAG_SCROLL_ON_FOCUS);

    /* Remove old event */
    uint32_t i;
    uint32_t event_cnt = ltd_obj_get_event_count(obj);
    for(i = 0; i < event_cnt; i++) {
        ltd_event_t * event_dsc = ltd_obj_get_event_dsc(obj, i);
        if(ltd_event_dsc_get_cb(event_dsc) == ltd_menu_load_page_event_cb) {
            ltd_obj_send_event(obj, GUI_EVENT_DELETE, NULL);
            ltd_obj_remove_event(obj, i);
            break;
        }
    }

    ltd_menu_load_page_event_data_t * event_data = malloc(sizeof(ltd_menu_load_page_event_data_t));
    event_data->menu = menu;
    event_data->page = page;

    ltd_obj_add_event_cb(obj, ltd_menu_load_page_event_cb, GUI_EVENT_CLICKED, event_data);
    ltd_obj_add_event_cb(obj, ltd_menu_obj_delete_event_cb, GUI_EVENT_DELETE, event_data);
}

void ltd_menu_set_page_title(ltd_obj_t * page_obj, char const * const title)
{
    LTD_LOG_INFO("begin");
    ltd_menu_page_t * page = (ltd_menu_page_t *)page_obj;

    /* Cleanup any previous set titles */
    if((!page->static_title) && page->title) {
        free(page->title);
        page->title = NULL;
    }

    if(title) {
        page->static_title = false;
        page->title = strdup(title);
        assert(page->title);
        if(page->title == NULL) {
            return;
        }
    }
    else {
        page->title        = NULL;
        page->static_title = false;
    }
}

void ltd_menu_set_page_title_static(ltd_obj_t * page_obj, char const * const title)
{
    LTD_LOG_INFO("begin");
    ltd_menu_page_t * page = (ltd_menu_page_t *)page_obj;

    /* Cleanup any previous set titles */
    if((!page->static_title) && page->title) {
        free(page->title);
        page->title = NULL;
    }

    /* Set or clear the static title text */
    if(title) {
        page->title        = (char *) title;
        page->static_title = true;
    }
    else {
        page->title        = NULL;
        page->static_title = false;
    }
}

/*=====================
 * Getter functions
 *====================*/
ltd_obj_t * ltd_menu_get_cur_main_page(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_menu_t * menu = (ltd_menu_t *)obj;
    return menu->main_page;
}

ltd_obj_t * ltd_menu_get_cur_sidebar_page(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_menu_t * menu = (ltd_menu_t *)obj;
    return menu->sidebar_page;
}

ltd_obj_t * ltd_menu_get_main_header(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_menu_t * menu = (ltd_menu_t *)obj;
    return menu->main_header;
}

ltd_obj_t * ltd_menu_get_main_header_back_button(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_menu_t * menu = (ltd_menu_t *)obj;
    return menu->main_header_back_btn;
}

ltd_obj_t * ltd_menu_get_sidebar_header(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_menu_t * menu = (ltd_menu_t *)obj;
    return menu->sidebar_header;
}

ltd_obj_t * ltd_menu_get_sidebar_header_back_button(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_menu_t * menu = (ltd_menu_t *)obj;
    return menu->sidebar_header_back_btn;
}

bool ltd_menu_back_button_is_root(ltd_obj_t * menu, ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(menu, MY_CLASS);

    if(obj == ((ltd_menu_t *)menu)->sidebar_header_back_btn) {
        return true;
    }

    if(obj == ((ltd_menu_t *)menu)->main_header_back_btn && ((ltd_menu_t *)menu)->prev_depth <= 1) {
        return true;
    }

    return false;
}

void ltd_menu_clear_history(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_menu_t * menu = (ltd_menu_t *)obj;
    ltd_ll_t * history_ll = &(menu->history_ll);

    ltd_ll_clear(history_ll);

    menu->cur_depth = 0;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_menu_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_obj_set_layout(obj, LTD_LAYOUT_FLEX);
    ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_ROW);

    ltd_menu_t * menu = (ltd_menu_t *)obj;

    menu->mode_header = LTD_MENU_HEADER_TOP_FIXED;
    menu->mode_root_back_btn = LTD_MENU_ROOT_BACK_BUTTON_DISABLED;
    menu->cur_depth = 0;
    menu->prev_depth = 0;
    menu->sidebar_generated = false;

    ltd_ll_init(&(menu->history_ll), sizeof(ltd_menu_history_t));

    menu->storage = ltd_obj_create(obj);
    ltd_obj_add_flag(menu->storage, LTD_OBJ_FLAG_HIDDEN);

    menu->sidebar = NULL;
    menu->sidebar_header = NULL;
    menu->sidebar_header_back_btn = NULL;
    menu->sidebar_header_title = NULL;
    menu->sidebar_page = NULL;

    ltd_obj_t * main_cont = ltd_obj_class_create_obj(&ltd_menu_main_cont_class, obj);
    ltd_obj_class_init_obj(main_cont);
    ltd_obj_set_height(main_cont, LTD_PCT(100));
    ltd_obj_set_flex_grow(main_cont, 1);
    ltd_obj_set_flex_flow(main_cont, LTD_FLEX_FLOW_COLUMN);
    ltd_obj_add_flag(main_cont, LTD_OBJ_FLAG_EVENT_BUBBLE);
    ltd_obj_remove_flag(main_cont, LTD_OBJ_FLAG_CLICKABLE);
    menu->main = main_cont;

    ltd_obj_t * main_header = ltd_obj_class_create_obj(&ltd_menu_main_header_cont_class, main_cont);
    ltd_obj_class_init_obj(main_header);
    ltd_obj_set_size(main_header, LTD_PCT(100), LTD_SIZE_CONTENT);
    ltd_obj_set_flex_flow(main_header, LTD_FLEX_FLOW_ROW);
    ltd_obj_set_flex_align(main_header, LTD_FLEX_ALIGN_START, LTD_FLEX_ALIGN_CENTER, LTD_FLEX_ALIGN_CENTER);
    ltd_obj_remove_flag(main_header, LTD_OBJ_FLAG_CLICKABLE);
    ltd_obj_add_flag(main_header, LTD_OBJ_FLAG_EVENT_BUBBLE);
    menu->main_header = main_header;

    /* Create the default simple back btn and title */
    ltd_obj_t * main_header_back_btn = ltd_button_create(menu->main_header, "primary", GUI_BRAND_COLOR);
    ltd_obj_add_event_cb(main_header_back_btn, ltd_menu_back_event_cb, GUI_EVENT_CLICKED, menu);
    ltd_obj_add_flag(main_header_back_btn, LTD_OBJ_FLAG_EVENT_BUBBLE);
    ltd_obj_set_flex_flow(main_header_back_btn, LTD_FLEX_FLOW_ROW);
    menu->main_header_back_btn = main_header_back_btn;

    ltd_obj_t * main_header_back_icon = ltd_image_create(menu->main_header_back_btn, LTD_SYMBOL_LEFT);

    ltd_obj_t * main_header_title = ltd_text_create(menu->main_header, NULL);
    ltd_obj_add_flag(main_header_title, LTD_OBJ_FLAG_HIDDEN);
    menu->main_header_title = main_header_title;

    menu->main_page = NULL;
    menu->selected_tab = NULL;

    ltd_obj_add_event_cb(obj, ltd_menu_value_changed_event_cb, GUI_EVENT_VALUE_CHANGED, menu);

    LTD_TRACE_OBJ_CREATE("finished");
}

static void ltd_menu_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_menu_t * menu = (ltd_menu_t *)obj;
    ltd_ll_t * history_ll = &(menu->history_ll);

    ltd_ll_clear(history_ll);

    LTD_TRACE_OBJ_CREATE("finished");
}

static void ltd_menu_page_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_menu_t * menu = (ltd_menu_t *)ltd_obj_get_parent(obj);

    ltd_obj_set_parent(obj, ((ltd_menu_t *)menu)->storage);
    ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_COLUMN);
    ltd_obj_set_flex_align(obj, LTD_FLEX_ALIGN_START, LTD_FLEX_ALIGN_CENTER, LTD_FLEX_ALIGN_CENTER);
    ltd_obj_add_flag(obj, LTD_OBJ_FLAG_EVENT_BUBBLE);
}

static void ltd_menu_page_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_menu_page_t * page = (ltd_menu_page_t *)obj;

    if((!page->static_title) && page->title != NULL) {
        free(page->title);
    }
    page->title        = NULL;
    page->static_title = false;
}

static void ltd_menu_cont_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_ROW);
    ltd_obj_set_flex_align(obj, LTD_FLEX_ALIGN_START, LTD_FLEX_ALIGN_CENTER, LTD_FLEX_ALIGN_CENTER);
    ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_CLICKABLE);
}

static void ltd_menu_section_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_COLUMN);
    ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_CLICKABLE);
}

static void ltd_menu_refr_sidebar_header_mode(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_menu_t * menu = (ltd_menu_t *)obj;

    if(menu->sidebar_header == NULL || menu->sidebar_page == NULL) return;

    switch(menu->mode_header) {
        case LTD_MENU_HEADER_TOP_FIXED:
            /* Content should fill the remaining space */
            ltd_obj_move_to_index(menu->sidebar_header, 0);
            ltd_obj_set_flex_grow(menu->sidebar_page, 1);
            break;
        case LTD_MENU_HEADER_TOP_UNFIXED:
            ltd_obj_move_to_index(menu->sidebar_header, 0);
            ltd_obj_set_flex_grow(menu->sidebar_page, 0);
            break;
        case LTD_MENU_HEADER_BOTTOM_FIXED:
            ltd_obj_move_to_index(menu->sidebar_header, 1);
            ltd_obj_set_flex_grow(menu->sidebar_page, 1);
            break;
    }

    ltd_obj_refr_size(menu->sidebar_header);
    ltd_obj_refr_size(menu->sidebar_page);

    if(ltd_obj_get_content_height(menu->sidebar_header) == 0) {
        ltd_obj_add_flag(menu->sidebar_header, LTD_OBJ_FLAG_HIDDEN);
    }
    else {
        ltd_obj_remove_flag(menu->sidebar_header, LTD_OBJ_FLAG_HIDDEN);
    }
}

static void ltd_menu_refr_main_header_mode(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_menu_t * menu = (ltd_menu_t *)obj;

    if(menu->main_header == NULL || menu->main_page == NULL) return;

    switch(menu->mode_header) {
        case LTD_MENU_HEADER_TOP_FIXED:
            /* Content should fill the remaining space */
            ltd_obj_move_to_index(menu->main_header, 0);
            ltd_obj_set_flex_grow(menu->main_page, 1);
            break;
        case LTD_MENU_HEADER_TOP_UNFIXED:
            ltd_obj_move_to_index(menu->main_header, 0);
            ltd_obj_set_flex_grow(menu->main_page, 0);
            break;
        case LTD_MENU_HEADER_BOTTOM_FIXED:
            ltd_obj_move_to_index(menu->main_header, 1);
            ltd_obj_set_flex_grow(menu->main_page, 1);
            break;
    }

    ltd_obj_refr_size(menu->main_header);
    ltd_obj_refr_size(menu->main_page);
    ltd_obj_update_layout(menu->main_header);

    if(ltd_obj_get_content_height(menu->main_header) == 0) {
        ltd_obj_add_flag(menu->main_header, LTD_OBJ_FLAG_HIDDEN);
    }
    else {
        ltd_obj_remove_flag(menu->main_header, LTD_OBJ_FLAG_HIDDEN);
    }
}

static void ltd_menu_load_page_event_cb(ltd_event_t * e)
{
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_menu_load_page_event_data_t * event_data = ltd_event_get_user_data(e);
    ltd_menu_t * menu = (ltd_menu_t *)(event_data->menu);
    ltd_obj_t * page = event_data->page;

    if(menu->sidebar_page != NULL) {
        /* Check if clicked obj is in the sidebar */
        bool sidebar = false;
        ltd_obj_t * parent = obj;

        while(parent) {
            if(parent == (ltd_obj_t *)menu) break;
            if(parent == menu->sidebar) {
                sidebar = true;
                break;
            }
            parent = ltd_obj_get_parent(parent);
        }

        if(sidebar) {
            /* Clear checked state of previous obj */
            if(menu->selected_tab != obj && menu->selected_tab != NULL) {
                ltd_obj_remove_state(menu->selected_tab, LTD_STATE_CHECKED);
            }

            ltd_menu_clear_history((ltd_obj_t *)menu);

            menu->selected_tab = obj;
        }
    }

    ltd_menu_set_page((ltd_obj_t *)menu, page);

    if(ltd_group_get_default() != NULL && menu->sidebar_page == NULL) {
        /* Sidebar is not supported for now*/
        ltd_group_focus_next(ltd_group_get_default());
    }
}

static void ltd_menu_obj_delete_event_cb(ltd_event_t * e)
{
    ltd_menu_load_page_event_data_t * event_data = ltd_event_get_user_data(e);
    free(event_data);
}

static void ltd_menu_back_event_cb(ltd_event_t * e)
{
    ltd_gui_event_code_t code = ltd_event_get_code(e);
    /* GUI_EVENT_CLICKED */
    if(code == GUI_EVENT_CLICKED) {
        ltd_obj_t * obj = ltd_event_get_current_target(e);
        ltd_menu_t * menu = (ltd_menu_t *)ltd_event_get_user_data(e);

        if(!(obj == menu->main_header_back_btn || obj == menu->sidebar_header_back_btn)) return;

        menu->prev_depth = menu->cur_depth; /* Save the previous value for user event handler */

        if(ltd_menu_back_button_is_root((ltd_obj_t *)menu, obj)) return;

        ltd_ll_t * history_ll = &(menu->history_ll);

        /* The current menu */
        ltd_menu_history_t * act_hist = ltd_ll_get_head(history_ll);

        /* The previous menu */
        ltd_menu_history_t * prev_hist = ltd_ll_get_next(history_ll, act_hist);

        if(prev_hist != NULL) {
            /* Previous menu exists */
            /* Delete the current item from the history */
            ltd_ll_remove(history_ll, act_hist);
            free(act_hist);
            menu->cur_depth--;
            /* Create the previous menu.
            *  Remove it from the history because `ltd_menu_set_page` will add it again */
            ltd_ll_remove(history_ll, prev_hist);
            menu->cur_depth--;
            ltd_menu_set_page(&(menu->obj), prev_hist->page);

            free(prev_hist);
        }
    }
}

static void ltd_menu_value_changed_event_cb(ltd_event_t * e)
{
    ltd_obj_t * obj = ltd_event_get_user_data(e);
    ltd_menu_t * menu = (ltd_menu_t *)obj;

    ltd_menu_page_t * main_page = (ltd_menu_page_t *)ltd_menu_get_cur_main_page(obj);
    if(main_page != NULL && menu->main_header_title != NULL) {
        if(main_page->title != NULL) {
            ltd_text_set_text(menu->main_header_title, main_page->title);
            ltd_obj_remove_flag(menu->main_header_title, LTD_OBJ_FLAG_HIDDEN);
        }
        else {
            ltd_obj_add_flag(menu->main_header_title, LTD_OBJ_FLAG_HIDDEN);
        }
    }

    ltd_menu_page_t * sidebar_page = (ltd_menu_page_t *)ltd_menu_get_cur_sidebar_page(obj);
    if(sidebar_page != NULL && menu->sidebar_header_title != NULL) {
        if(sidebar_page->title != NULL) {
            ltd_text_set_text(menu->sidebar_header_title, sidebar_page->title);
            ltd_obj_remove_flag(menu->sidebar_header_title, LTD_OBJ_FLAG_HIDDEN);
        }
        else {
            ltd_obj_add_flag(menu->sidebar_header_title, LTD_OBJ_FLAG_HIDDEN);
        }
    }
}
#endif /*CONFIG_USE_MENU*/
