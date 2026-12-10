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

#include "sinxos/gui/controls/sinxos-menu.h"
#include "sinxos/gui/controls/sinxos-layout.h"
#include "sinxos/gui/controls/sinxos-text.h"
#include "sinxos/gui/controls/sinxos-button.h"
#include "sinxos/gui/controls/sinxos-image.h"
#include "sinxos/string.h"
#include "sinxos/assert.h"

#ifdef CONFIG_USE_MENU

#define MY_CLASS &sinxos_menu_class


static void sinxos_menu_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_menu_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_menu_page_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_menu_page_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_menu_cont_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_menu_section_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);

const sinxos_obj_class_t sinxos_menu_class = {
    .constructor_cb = sinxos_menu_constructor,
    .destructor_cb = sinxos_menu_destructor,
    .base_class = &sinxos_obj_class,
    .width_def = (CONFIG_DPI * 3) / 2,
    .height_def = CONFIG_DPI * 2,
    .instance_size = sizeof(sinxos_menu_t),
    .name = "menu",
};

const sinxos_obj_class_t sinxos_menu_page_class = {
    .constructor_cb = sinxos_menu_page_constructor,
    .destructor_cb = sinxos_menu_page_destructor,
    .base_class = &sinxos_obj_class,
    .width_def = SINXOS_PCT(100),
    .height_def = SINXOS_SIZE_CONTENT,
    .instance_size = sizeof(sinxos_menu_page_t),
    .name = "menu-page",
};

const sinxos_obj_class_t sinxos_menu_cont_class = {
    .constructor_cb = sinxos_menu_cont_constructor,
    .base_class = &sinxos_obj_class,
    .width_def = SINXOS_PCT(100),
    .height_def = SINXOS_SIZE_CONTENT,
    .name = "menu-cont",
};

const sinxos_obj_class_t sinxos_menu_section_class = {
    .constructor_cb = sinxos_menu_section_constructor,
    .base_class = &sinxos_obj_class,
    .width_def = SINXOS_PCT(100),
    .height_def = SINXOS_SIZE_CONTENT,
    .name = "menu-section",
};

const sinxos_obj_class_t sinxos_menu_separator_class = {
    .base_class = &sinxos_obj_class,
    .width_def = SINXOS_SIZE_CONTENT,
    .height_def = SINXOS_SIZE_CONTENT,
    .name = "menu-separator",
};

const sinxos_obj_class_t sinxos_menu_sidebar_cont_class = {
    .base_class = &sinxos_obj_class,
};

const sinxos_obj_class_t sinxos_menu_main_cont_class = {
    .base_class = &sinxos_obj_class,
};

const sinxos_obj_class_t sinxos_menu_main_header_cont_class = {
    .base_class = &sinxos_obj_class,
};

const sinxos_obj_class_t sinxos_menu_sidebar_header_cont_class = {
    .base_class = &sinxos_obj_class,
};

static void sinxos_menu_refr(sinxos_obj_t * obj);
static void sinxos_menu_refr_sidebar_header_mode(sinxos_obj_t * obj);
static void sinxos_menu_refr_main_header_mode(sinxos_obj_t * obj);
static void sinxos_menu_load_page_event_cb(sinxos_event_t * e);
static void sinxos_menu_obj_delete_event_cb(sinxos_event_t * e);
static void sinxos_menu_back_event_cb(sinxos_event_t * e);
static void sinxos_menu_value_changed_event_cb(sinxos_event_t * e);

bool sinxos_menu_item_back_button_is_root(sinxos_obj_t * menu, sinxos_obj_t * obj);
void sinxos_menu_clear_history(sinxos_obj_t * obj);

sinxos_obj_t * sinxos_menu_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

sinxos_obj_t * sinxos_menu_page_create(sinxos_obj_t * parent, char const * const title)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_menu_page_class, parent);
    sinxos_obj_class_init_obj(obj);

    sinxos_menu_page_t * page = (sinxos_menu_page_t *)obj;
    /* Initialise the object */
    page->title        = NULL;
    page->static_title = false;
    sinxos_menu_set_page_title(obj, title);

    return obj;
}

sinxos_obj_t * sinxos_menu_cont_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_menu_cont_class, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

sinxos_obj_t * sinxos_menu_section_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_menu_section_class, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

sinxos_obj_t * sinxos_menu_separator_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_menu_separator_class, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

void sinxos_menu_refr(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_menu_t * menu = (sinxos_menu_t *)obj;
    sinxos_ll_t * history_ll = &(menu->history_ll);

    /* The current menu */
    sinxos_menu_history_t * act_hist = sinxos_ll_get_head(history_ll);

    sinxos_obj_t * page = NULL;

    if(act_hist != NULL) {
        page = act_hist->page;
        /* Delete the current item from the history */
        sinxos_ll_remove(history_ll, act_hist);
        free(act_hist);
        menu->cur_depth--;
    }

    /* Set it */
    sinxos_menu_set_page(obj, page);
}

/*=====================
 * Setter functions
 *====================*/

void sinxos_menu_set_page(sinxos_obj_t * obj, sinxos_obj_t * page)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_menu_t * menu = (sinxos_menu_t *)obj;

    /* Hide previous page */
    if(menu->main_page != NULL) {
        sinxos_obj_set_parent(menu->main_page, menu->storage);
    }

    if(page != NULL) {
        /* Add a new node */
        sinxos_ll_t * history_ll = &(menu->history_ll);
        sinxos_menu_history_t * new_node = sinxos_ll_ins_head(history_ll);
        assert(new_node);
        new_node->page = page;
        menu->cur_depth++;

        /* Place page in main */
        sinxos_obj_set_parent(page, menu->main);
    }
    else {
        /* Empty page, clear history */
        sinxos_menu_clear_history(obj);
    }

    menu->main_page = page;

    /* If there is a selected tab, update checked state */
    if(menu->selected_tab != NULL) {
        if(menu->sidebar_page != NULL) {
            sinxos_obj_add_state(menu->selected_tab, SINXOS_STATE_CHECKED);
        }
        else {
            sinxos_obj_remove_state(menu->selected_tab, SINXOS_STATE_CHECKED);
        }
    }

    /* Back btn management */
    if(menu->sidebar_page != NULL) {
        /* With sidebar enabled */
        if(menu->sidebar_generated) {
            if(menu->mode_root_back_btn == SINXOS_MENU_ROOT_BACK_BUTTON_ENABLED) {
                /* Root back btn is always shown if enabled*/
                sinxos_obj_remove_flag(menu->sidebar_header_back_btn, SINXOS_OBJ_FLAG_HIDDEN);
                sinxos_obj_add_flag(menu->sidebar_header_back_btn, SINXOS_OBJ_FLAG_CLICKABLE);
            }
            else {
                sinxos_obj_add_flag(menu->sidebar_header_back_btn, SINXOS_OBJ_FLAG_HIDDEN);
                sinxos_obj_remove_flag(menu->sidebar_header_back_btn, SINXOS_OBJ_FLAG_CLICKABLE);
            }
        }

        if(menu->cur_depth >= 2) {
            sinxos_obj_remove_flag(menu->main_header_back_btn, SINXOS_OBJ_FLAG_HIDDEN);
            sinxos_obj_add_flag(menu->main_header_back_btn, SINXOS_OBJ_FLAG_CLICKABLE);
        }
        else {
            sinxos_obj_add_flag(menu->main_header_back_btn, SINXOS_OBJ_FLAG_HIDDEN);
            sinxos_obj_remove_flag(menu->main_header_back_btn, SINXOS_OBJ_FLAG_CLICKABLE);
        }
    }
    else {
        /* With sidebar disabled */
        if(menu->cur_depth >= 2 || menu->mode_root_back_btn == SINXOS_MENU_ROOT_BACK_BUTTON_ENABLED) {
            sinxos_obj_remove_flag(menu->main_header_back_btn, SINXOS_OBJ_FLAG_HIDDEN);
            sinxos_obj_add_flag(menu->main_header_back_btn, SINXOS_OBJ_FLAG_CLICKABLE);
        }
        else {
            sinxos_obj_add_flag(menu->main_header_back_btn, SINXOS_OBJ_FLAG_HIDDEN);
            sinxos_obj_remove_flag(menu->main_header_back_btn, SINXOS_OBJ_FLAG_CLICKABLE);
        }
    }

    sinxos_obj_send_event((sinxos_obj_t *)menu, GUI_EVENT_VALUE_CHANGED, NULL);

    sinxos_menu_refr_main_header_mode(obj);
}

void sinxos_menu_set_sidebar_page(sinxos_obj_t * obj, sinxos_obj_t * page)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_menu_t * menu = (sinxos_menu_t *)obj;

    /* Sidebar management*/
    if(page != NULL) {
        /* Sidebar should be enabled */
        if(!menu->sidebar_generated) {
            /* Create sidebar */
            sinxos_obj_t * sidebar_cont = sinxos_obj_class_create_obj(&sinxos_menu_sidebar_cont_class, obj);
            sinxos_obj_class_init_obj(sidebar_cont);
            sinxos_obj_move_to_index(sidebar_cont, 1);
            sinxos_obj_set_size(sidebar_cont, SINXOS_PCT(30), SINXOS_PCT(100));
            sinxos_obj_set_flex_flow(sidebar_cont, SINXOS_FLEX_FLOW_COLUMN);
            sinxos_obj_add_flag(sidebar_cont, SINXOS_OBJ_FLAG_EVENT_BUBBLE);
            sinxos_obj_remove_flag(sidebar_cont, SINXOS_OBJ_FLAG_CLICKABLE);
            menu->sidebar = sidebar_cont;

            sinxos_obj_t * sidebar_header = sinxos_obj_class_create_obj(&sinxos_menu_sidebar_header_cont_class, sidebar_cont);
            sinxos_obj_class_init_obj(sidebar_header);
            sinxos_obj_set_size(sidebar_header, SINXOS_PCT(100), SINXOS_SIZE_CONTENT);
            sinxos_obj_set_flex_flow(sidebar_header, SINXOS_FLEX_FLOW_ROW);
            sinxos_obj_set_flex_align(sidebar_header, SINXOS_FLEX_ALIGN_START, SINXOS_FLEX_ALIGN_CENTER, SINXOS_FLEX_ALIGN_CENTER);
            sinxos_obj_remove_flag(sidebar_header, SINXOS_OBJ_FLAG_CLICKABLE);
            sinxos_obj_add_flag(sidebar_header, SINXOS_OBJ_FLAG_EVENT_BUBBLE);
            menu->sidebar_header = sidebar_header;

            sinxos_obj_t * sidebar_header_back_btn = sinxos_button_create(menu->sidebar_header, "primary", GUI_BRAND_COLOR);
            sinxos_obj_add_event_cb(sidebar_header_back_btn, sinxos_menu_back_event_cb, GUI_EVENT_CLICKED, menu);
            sinxos_obj_add_flag(sidebar_header_back_btn, SINXOS_OBJ_FLAG_EVENT_BUBBLE);
            sinxos_obj_set_flex_flow(sidebar_header_back_btn, SINXOS_FLEX_FLOW_ROW);
            menu->sidebar_header_back_btn = sidebar_header_back_btn;

            sinxos_obj_t * sidebar_header_back_icon = sinxos_image_create(menu->sidebar_header_back_btn, SINXOS_SYMBOL_LEFT);

            sinxos_obj_t * sidebar_header_title = sinxos_text_create(menu->sidebar_header, NULL);
            sinxos_obj_add_flag(sidebar_header_title, SINXOS_OBJ_FLAG_HIDDEN);
            menu->sidebar_header_title = sidebar_header_title;

            menu->sidebar_generated = true;
        }

        sinxos_obj_set_parent(page, menu->sidebar);

        sinxos_menu_refr_sidebar_header_mode(obj);
    }
    else {
        /* Sidebar should be disabled */
        if(menu->sidebar_generated) {
            sinxos_obj_set_parent(menu->sidebar_page, menu->storage);
            sinxos_obj_delete(menu->sidebar);

            menu->sidebar_generated = false;
        }
    }

    menu->sidebar_page = page;
    sinxos_menu_refr(obj);
}

void sinxos_menu_set_mode_header(sinxos_obj_t * obj, sinxos_menu_mode_header_t mode)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_menu_t * menu = (sinxos_menu_t *)obj;

    if(menu->mode_header != mode) {
        menu->mode_header = mode;
        sinxos_menu_refr_main_header_mode(obj);
        if(menu->sidebar_generated) sinxos_menu_refr_sidebar_header_mode(obj);
    }
}

void sinxos_menu_set_mode_root_back_button(sinxos_obj_t * obj, sinxos_menu_mode_root_back_button_t mode)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_menu_t * menu = (sinxos_menu_t *)obj;

    if(menu->mode_root_back_btn != mode) {
        menu->mode_root_back_btn = mode;
        sinxos_menu_refr(obj);
    }
}

void sinxos_menu_set_load_page_event(sinxos_obj_t * menu, sinxos_obj_t * obj, sinxos_obj_t * page)
{
    SINXOS_ASSERT_OBJ(menu, MY_CLASS);

    sinxos_obj_add_flag(obj, SINXOS_OBJ_FLAG_CLICKABLE);
    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_SCROLLABLE);
    sinxos_obj_add_flag(obj, SINXOS_OBJ_FLAG_SCROLL_ON_FOCUS);

    /* Remove old event */
    uint32_t i;
    uint32_t event_cnt = sinxos_obj_get_event_count(obj);
    for(i = 0; i < event_cnt; i++) {
        sinxos_event_t * event_dsc = sinxos_obj_get_event_dsc(obj, i);
        if(sinxos_event_dsc_get_cb(event_dsc) == sinxos_menu_load_page_event_cb) {
            sinxos_obj_send_event(obj, GUI_EVENT_DELETE, NULL);
            sinxos_obj_remove_event(obj, i);
            break;
        }
    }

    sinxos_menu_load_page_event_data_t * event_data = malloc(sizeof(sinxos_menu_load_page_event_data_t));
    event_data->menu = menu;
    event_data->page = page;

    sinxos_obj_add_event_cb(obj, sinxos_menu_load_page_event_cb, GUI_EVENT_CLICKED, event_data);
    sinxos_obj_add_event_cb(obj, sinxos_menu_obj_delete_event_cb, GUI_EVENT_DELETE, event_data);
}

void sinxos_menu_set_page_title(sinxos_obj_t * page_obj, char const * const title)
{
    SINXOS_LOG_INFO("begin");
    sinxos_menu_page_t * page = (sinxos_menu_page_t *)page_obj;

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

void sinxos_menu_set_page_title_static(sinxos_obj_t * page_obj, char const * const title)
{
    SINXOS_LOG_INFO("begin");
    sinxos_menu_page_t * page = (sinxos_menu_page_t *)page_obj;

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
sinxos_obj_t * sinxos_menu_get_cur_main_page(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_menu_t * menu = (sinxos_menu_t *)obj;
    return menu->main_page;
}

sinxos_obj_t * sinxos_menu_get_cur_sidebar_page(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_menu_t * menu = (sinxos_menu_t *)obj;
    return menu->sidebar_page;
}

sinxos_obj_t * sinxos_menu_get_main_header(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_menu_t * menu = (sinxos_menu_t *)obj;
    return menu->main_header;
}

sinxos_obj_t * sinxos_menu_get_main_header_back_button(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_menu_t * menu = (sinxos_menu_t *)obj;
    return menu->main_header_back_btn;
}

sinxos_obj_t * sinxos_menu_get_sidebar_header(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_menu_t * menu = (sinxos_menu_t *)obj;
    return menu->sidebar_header;
}

sinxos_obj_t * sinxos_menu_get_sidebar_header_back_button(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_menu_t * menu = (sinxos_menu_t *)obj;
    return menu->sidebar_header_back_btn;
}

bool sinxos_menu_back_button_is_root(sinxos_obj_t * menu, sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(menu, MY_CLASS);

    if(obj == ((sinxos_menu_t *)menu)->sidebar_header_back_btn) {
        return true;
    }

    if(obj == ((sinxos_menu_t *)menu)->main_header_back_btn && ((sinxos_menu_t *)menu)->prev_depth <= 1) {
        return true;
    }

    return false;
}

void sinxos_menu_clear_history(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_menu_t * menu = (sinxos_menu_t *)obj;
    sinxos_ll_t * history_ll = &(menu->history_ll);

    sinxos_ll_clear(history_ll);

    menu->cur_depth = 0;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_menu_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_obj_set_layout(obj, SINXOS_LAYOUT_FLEX);
    sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_ROW);

    sinxos_menu_t * menu = (sinxos_menu_t *)obj;

    menu->mode_header = SINXOS_MENU_HEADER_TOP_FIXED;
    menu->mode_root_back_btn = SINXOS_MENU_ROOT_BACK_BUTTON_DISABLED;
    menu->cur_depth = 0;
    menu->prev_depth = 0;
    menu->sidebar_generated = false;

    sinxos_ll_init(&(menu->history_ll), sizeof(sinxos_menu_history_t));

    menu->storage = sinxos_obj_create(obj);
    sinxos_obj_add_flag(menu->storage, SINXOS_OBJ_FLAG_HIDDEN);

    menu->sidebar = NULL;
    menu->sidebar_header = NULL;
    menu->sidebar_header_back_btn = NULL;
    menu->sidebar_header_title = NULL;
    menu->sidebar_page = NULL;

    sinxos_obj_t * main_cont = sinxos_obj_class_create_obj(&sinxos_menu_main_cont_class, obj);
    sinxos_obj_class_init_obj(main_cont);
    sinxos_obj_set_height(main_cont, SINXOS_PCT(100));
    sinxos_obj_set_flex_grow(main_cont, 1);
    sinxos_obj_set_flex_flow(main_cont, SINXOS_FLEX_FLOW_COLUMN);
    sinxos_obj_add_flag(main_cont, SINXOS_OBJ_FLAG_EVENT_BUBBLE);
    sinxos_obj_remove_flag(main_cont, SINXOS_OBJ_FLAG_CLICKABLE);
    menu->main = main_cont;

    sinxos_obj_t * main_header = sinxos_obj_class_create_obj(&sinxos_menu_main_header_cont_class, main_cont);
    sinxos_obj_class_init_obj(main_header);
    sinxos_obj_set_size(main_header, SINXOS_PCT(100), SINXOS_SIZE_CONTENT);
    sinxos_obj_set_flex_flow(main_header, SINXOS_FLEX_FLOW_ROW);
    sinxos_obj_set_flex_align(main_header, SINXOS_FLEX_ALIGN_START, SINXOS_FLEX_ALIGN_CENTER, SINXOS_FLEX_ALIGN_CENTER);
    sinxos_obj_remove_flag(main_header, SINXOS_OBJ_FLAG_CLICKABLE);
    sinxos_obj_add_flag(main_header, SINXOS_OBJ_FLAG_EVENT_BUBBLE);
    menu->main_header = main_header;

    /* Create the default simple back btn and title */
    sinxos_obj_t * main_header_back_btn = sinxos_button_create(menu->main_header, "primary", GUI_BRAND_COLOR);
    sinxos_obj_add_event_cb(main_header_back_btn, sinxos_menu_back_event_cb, GUI_EVENT_CLICKED, menu);
    sinxos_obj_add_flag(main_header_back_btn, SINXOS_OBJ_FLAG_EVENT_BUBBLE);
    sinxos_obj_set_flex_flow(main_header_back_btn, SINXOS_FLEX_FLOW_ROW);
    menu->main_header_back_btn = main_header_back_btn;

    sinxos_obj_t * main_header_back_icon = sinxos_image_create(menu->main_header_back_btn, SINXOS_SYMBOL_LEFT);

    sinxos_obj_t * main_header_title = sinxos_text_create(menu->main_header, NULL);
    sinxos_obj_add_flag(main_header_title, SINXOS_OBJ_FLAG_HIDDEN);
    menu->main_header_title = main_header_title;

    menu->main_page = NULL;
    menu->selected_tab = NULL;

    sinxos_obj_add_event_cb(obj, sinxos_menu_value_changed_event_cb, GUI_EVENT_VALUE_CHANGED, menu);

    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void sinxos_menu_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_menu_t * menu = (sinxos_menu_t *)obj;
    sinxos_ll_t * history_ll = &(menu->history_ll);

    sinxos_ll_clear(history_ll);

    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void sinxos_menu_page_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_menu_t * menu = (sinxos_menu_t *)sinxos_obj_get_parent(obj);

    sinxos_obj_set_parent(obj, ((sinxos_menu_t *)menu)->storage);
    sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_COLUMN);
    sinxos_obj_set_flex_align(obj, SINXOS_FLEX_ALIGN_START, SINXOS_FLEX_ALIGN_CENTER, SINXOS_FLEX_ALIGN_CENTER);
    sinxos_obj_add_flag(obj, SINXOS_OBJ_FLAG_EVENT_BUBBLE);
}

static void sinxos_menu_page_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_menu_page_t * page = (sinxos_menu_page_t *)obj;

    if((!page->static_title) && page->title != NULL) {
        free(page->title);
    }
    page->title        = NULL;
    page->static_title = false;
}

static void sinxos_menu_cont_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_ROW);
    sinxos_obj_set_flex_align(obj, SINXOS_FLEX_ALIGN_START, SINXOS_FLEX_ALIGN_CENTER, SINXOS_FLEX_ALIGN_CENTER);
    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_CLICKABLE);
}

static void sinxos_menu_section_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_COLUMN);
    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_CLICKABLE);
}

static void sinxos_menu_refr_sidebar_header_mode(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_menu_t * menu = (sinxos_menu_t *)obj;

    if(menu->sidebar_header == NULL || menu->sidebar_page == NULL) return;

    switch(menu->mode_header) {
        case SINXOS_MENU_HEADER_TOP_FIXED:
            /* Content should fill the remaining space */
            sinxos_obj_move_to_index(menu->sidebar_header, 0);
            sinxos_obj_set_flex_grow(menu->sidebar_page, 1);
            break;
        case SINXOS_MENU_HEADER_TOP_UNFIXED:
            sinxos_obj_move_to_index(menu->sidebar_header, 0);
            sinxos_obj_set_flex_grow(menu->sidebar_page, 0);
            break;
        case SINXOS_MENU_HEADER_BOTTOM_FIXED:
            sinxos_obj_move_to_index(menu->sidebar_header, 1);
            sinxos_obj_set_flex_grow(menu->sidebar_page, 1);
            break;
    }

    sinxos_obj_refr_size(menu->sidebar_header);
    sinxos_obj_refr_size(menu->sidebar_page);

    if(sinxos_obj_get_content_height(menu->sidebar_header) == 0) {
        sinxos_obj_add_flag(menu->sidebar_header, SINXOS_OBJ_FLAG_HIDDEN);
    }
    else {
        sinxos_obj_remove_flag(menu->sidebar_header, SINXOS_OBJ_FLAG_HIDDEN);
    }
}

static void sinxos_menu_refr_main_header_mode(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_menu_t * menu = (sinxos_menu_t *)obj;

    if(menu->main_header == NULL || menu->main_page == NULL) return;

    switch(menu->mode_header) {
        case SINXOS_MENU_HEADER_TOP_FIXED:
            /* Content should fill the remaining space */
            sinxos_obj_move_to_index(menu->main_header, 0);
            sinxos_obj_set_flex_grow(menu->main_page, 1);
            break;
        case SINXOS_MENU_HEADER_TOP_UNFIXED:
            sinxos_obj_move_to_index(menu->main_header, 0);
            sinxos_obj_set_flex_grow(menu->main_page, 0);
            break;
        case SINXOS_MENU_HEADER_BOTTOM_FIXED:
            sinxos_obj_move_to_index(menu->main_header, 1);
            sinxos_obj_set_flex_grow(menu->main_page, 1);
            break;
    }

    sinxos_obj_refr_size(menu->main_header);
    sinxos_obj_refr_size(menu->main_page);
    sinxos_obj_update_layout(menu->main_header);

    if(sinxos_obj_get_content_height(menu->main_header) == 0) {
        sinxos_obj_add_flag(menu->main_header, SINXOS_OBJ_FLAG_HIDDEN);
    }
    else {
        sinxos_obj_remove_flag(menu->main_header, SINXOS_OBJ_FLAG_HIDDEN);
    }
}

static void sinxos_menu_load_page_event_cb(sinxos_event_t * e)
{
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_menu_load_page_event_data_t * event_data = sinxos_event_get_user_data(e);
    sinxos_menu_t * menu = (sinxos_menu_t *)(event_data->menu);
    sinxos_obj_t * page = event_data->page;

    if(menu->sidebar_page != NULL) {
        /* Check if clicked obj is in the sidebar */
        bool sidebar = false;
        sinxos_obj_t * parent = obj;

        while(parent) {
            if(parent == (sinxos_obj_t *)menu) break;
            if(parent == menu->sidebar) {
                sidebar = true;
                break;
            }
            parent = sinxos_obj_get_parent(parent);
        }

        if(sidebar) {
            /* Clear checked state of previous obj */
            if(menu->selected_tab != obj && menu->selected_tab != NULL) {
                sinxos_obj_remove_state(menu->selected_tab, SINXOS_STATE_CHECKED);
            }

            sinxos_menu_clear_history((sinxos_obj_t *)menu);

            menu->selected_tab = obj;
        }
    }

    sinxos_menu_set_page((sinxos_obj_t *)menu, page);

    if(sinxos_group_get_default() != NULL && menu->sidebar_page == NULL) {
        /* Sidebar is not supported for now*/
        sinxos_group_focus_next(sinxos_group_get_default());
    }
}

static void sinxos_menu_obj_delete_event_cb(sinxos_event_t * e)
{
    sinxos_menu_load_page_event_data_t * event_data = sinxos_event_get_user_data(e);
    free(event_data);
}

static void sinxos_menu_back_event_cb(sinxos_event_t * e)
{
    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    /* GUI_EVENT_CLICKED */
    if(code == GUI_EVENT_CLICKED) {
        sinxos_obj_t * obj = sinxos_event_get_current_target(e);
        sinxos_menu_t * menu = (sinxos_menu_t *)sinxos_event_get_user_data(e);

        if(!(obj == menu->main_header_back_btn || obj == menu->sidebar_header_back_btn)) return;

        menu->prev_depth = menu->cur_depth; /* Save the previous value for user event handler */

        if(sinxos_menu_back_button_is_root((sinxos_obj_t *)menu, obj)) return;

        sinxos_ll_t * history_ll = &(menu->history_ll);

        /* The current menu */
        sinxos_menu_history_t * act_hist = sinxos_ll_get_head(history_ll);

        /* The previous menu */
        sinxos_menu_history_t * prev_hist = sinxos_ll_get_next(history_ll, act_hist);

        if(prev_hist != NULL) {
            /* Previous menu exists */
            /* Delete the current item from the history */
            sinxos_ll_remove(history_ll, act_hist);
            free(act_hist);
            menu->cur_depth--;
            /* Create the previous menu.
            *  Remove it from the history because `sinxos_menu_set_page` will add it again */
            sinxos_ll_remove(history_ll, prev_hist);
            menu->cur_depth--;
            sinxos_menu_set_page(&(menu->obj), prev_hist->page);

            free(prev_hist);
        }
    }
}

static void sinxos_menu_value_changed_event_cb(sinxos_event_t * e)
{
    sinxos_obj_t * obj = sinxos_event_get_user_data(e);
    sinxos_menu_t * menu = (sinxos_menu_t *)obj;

    sinxos_menu_page_t * main_page = (sinxos_menu_page_t *)sinxos_menu_get_cur_main_page(obj);
    if(main_page != NULL && menu->main_header_title != NULL) {
        if(main_page->title != NULL) {
            sinxos_text_set_text(menu->main_header_title, main_page->title);
            sinxos_obj_remove_flag(menu->main_header_title, SINXOS_OBJ_FLAG_HIDDEN);
        }
        else {
            sinxos_obj_add_flag(menu->main_header_title, SINXOS_OBJ_FLAG_HIDDEN);
        }
    }

    sinxos_menu_page_t * sidebar_page = (sinxos_menu_page_t *)sinxos_menu_get_cur_sidebar_page(obj);
    if(sidebar_page != NULL && menu->sidebar_header_title != NULL) {
        if(sidebar_page->title != NULL) {
            sinxos_text_set_text(menu->sidebar_header_title, sidebar_page->title);
            sinxos_obj_remove_flag(menu->sidebar_header_title, SINXOS_OBJ_FLAG_HIDDEN);
        }
        else {
            sinxos_obj_add_flag(menu->sidebar_header_title, SINXOS_OBJ_FLAG_HIDDEN);
        }
    }
}
#endif /*CONFIG_USE_MENU*/
