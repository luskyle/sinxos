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

#include "sinxos/gui/controls/ltd-msgbox.h"
#include "sinxos/gui/controls/ltd-text.h"
#include "sinxos/gui/controls/ltd-button.h"
#include "sinxos/gui/controls/ltd-image.h"
#include "sinxos/gui/controls/ltd-flex.h"
#include "sinxos/string.h"

#ifdef CONFIG_USE_MSGBOX


#define LTD_MSGBOX_FLAG_AUTO_PARENT  LTD_OBJ_FLAG_WIDGET_1        /*Mark that the parent was automatically created*/
#define MY_CLASS    &ltd_msgbox_class

static void msgbox_close_click_event_cb(ltd_event_t * e);

#define g_width 100
#define g_height 100
#define private_dpi 300


const ltd_obj_class_t ltd_msgbox_class = {
    .base_class = &ltd_obj_class,
    .width_def = private_dpi,
    .height_def = 2 * private_dpi / 3,
    .instance_size = sizeof(ltd_msgbox_t),
    .name = "msgbox",
};

const ltd_obj_class_t ltd_msgbox_header_class = {
    .base_class = &ltd_obj_class,
    .width_def = private_dpi,
    .height_def = private_dpi / 3,
    .instance_size = sizeof(ltd_obj_t),
    .name = "msgbox-header",
};

const ltd_obj_class_t ltd_msgbox_content_class = {
    .base_class = &ltd_obj_class,
    .width_def = private_dpi,
    .height_def = 2*g_height/2.5,
    .instance_size = sizeof(ltd_obj_t),
    .name = "msgbox-content",
};

const ltd_obj_class_t ltd_msgbox_footer_class = {
    .base_class = &ltd_obj_class,
    .width_def = private_dpi,
    .height_def = private_dpi / 3,
    .instance_size = sizeof(ltd_obj_t),
    .name = "msgbox-footer",
};

const ltd_obj_class_t ltd_msgbox_footer_button_class = {
    .base_class = &ltd_obj_class,
    .width_def = private_dpi / 5,
    .height_def = g_height / 2.5,
    .instance_size = sizeof(ltd_obj_t),
    .group_def = LTD_OBJ_CLASS_GROUP_DEF_TRUE,
    .name = "msgbox-footer-button",
};

const ltd_obj_class_t ltd_msgbox_header_button_class = {
    .base_class = &ltd_obj_class,
    .width_def = private_dpi / 3,
    .height_def = LTD_PCT(g_height),
    .instance_size = sizeof(ltd_obj_t),
    .group_def = LTD_OBJ_CLASS_GROUP_DEF_TRUE,
    .name = "msgbox-header-button",
};

const ltd_obj_class_t ltd_msgbox_backdrop_class = {
    .base_class = &ltd_obj_class,
    .width_def = private_dpi,
    .height_def = private_dpi,
    .instance_size = sizeof(ltd_obj_t),
    .name = "msgbox-backdrop",
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

ltd_obj_t * ltd_msgbox_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    bool auto_parent = false;
    if(parent == NULL) {
        auto_parent = true;
        parent = ltd_obj_class_create_obj(&ltd_msgbox_backdrop_class, ltd_layer_top());
        assert(parent);
        ltd_obj_class_init_obj(parent);
        ltd_obj_remove_flag(parent, LTD_OBJ_FLAG_IGNORE_LAYOUT);
        ltd_obj_set_size(parent, LTD_PCT(g_width), LTD_PCT(g_height));
    }

    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_msgbox_class, parent);
    assert(obj);
    if(obj == NULL) return NULL;
    ltd_obj_class_init_obj(obj);
    ltd_msgbox_t * mbox = (ltd_msgbox_t *)obj;
    ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_COLUMN);

    if(auto_parent) ltd_obj_add_flag(obj, LTD_MSGBOX_FLAG_AUTO_PARENT);

    mbox->content = ltd_obj_class_create_obj(&ltd_msgbox_content_class, obj);
    assert(obj);
    if(mbox->content == NULL) return NULL;
    ltd_obj_class_init_obj(mbox->content);
    ltd_obj_set_flex_flow(mbox->content, LTD_FLEX_FLOW_COLUMN);

    ltd_obj_center(obj);
    return obj;
}

ltd_obj_t * ltd_msgbox_add_title(ltd_obj_t * obj, const char * title)
{
    ltd_msgbox_t * mbox = (ltd_msgbox_t *)obj;
    if(mbox->header == NULL) {
        mbox->header = ltd_obj_class_create_obj(&ltd_msgbox_header_class, obj);
        assert(obj);
        if(mbox->header == NULL) return NULL;
        ltd_obj_class_init_obj(mbox->header);

        ltd_obj_set_size(mbox->header, ltd_pct(g_width), ltd_display_get_dpi(ltd_obj_get_display(obj)) / 3);
        ltd_obj_set_flex_flow(mbox->header, LTD_FLEX_FLOW_ROW);
        ltd_obj_set_flex_align(mbox->header, LTD_FLEX_ALIGN_START, LTD_FLEX_ALIGN_CENTER, LTD_FLEX_ALIGN_CENTER);
        ltd_obj_move_to_index(mbox->header, 0);
    }

    if(mbox->title == NULL) {
        mbox->title = ltd_text_create(mbox->header, NULL);
        ltd_obj_set_flex_grow(mbox->title, 1);
    }

    ltd_text_set_text(mbox->title, title);
    ltd_obj_set_style_bg_color(mbox->header, ltd_color_white(), 0);

    return mbox->title;
}

ltd_obj_t * ltd_msgbox_add_header_button(ltd_obj_t * obj, const char* text)
{
    ltd_msgbox_t * mbox = (ltd_msgbox_t *)obj;
    if(mbox->header == NULL) {
        ltd_msgbox_add_title(obj, ""); /*Just to push the buttons to the right*/
    }

    ltd_obj_t * btn = ltd_obj_class_create_obj(&ltd_msgbox_header_button_class, mbox->header);
    assert(obj);
    if(btn == NULL) return NULL;
    ltd_obj_class_init_obj(btn);

    if(text) {
        ltd_obj_t *label = ltd_text_create(btn, text);
        // ltd_obj_center(label);
        ltd_obj_align(label, LTD_ALIGN_BOTTOM_RIGHT, 0, 0);

        ltd_obj_set_style_text_color(label, ltd_color_black(), 0);
        ltd_obj_set_style_shadow_offset_y(label, 0, 0);
        ltd_obj_set_style_border_width(label, 0, 0);
    }

    ltd_obj_set_style_bg_color(btn, ltd_color_white(), 0);
    ltd_obj_set_style_shadow_offset_y(btn, 0, 0);
    ltd_obj_set_style_border_width(btn, 0, 0);

    return btn;
}

ltd_obj_t * ltd_msgbox_add_text(ltd_obj_t * obj, const char * text)
{
    ltd_msgbox_t * mbox = (ltd_msgbox_t *)obj;

    ltd_obj_t * label = ltd_text_create(mbox->content, text);
    ltd_obj_set_width(label, ltd_pct(g_width));

    return label;
}

ltd_obj_t * ltd_msgbox_add_footer_button(ltd_obj_t * obj, const char * text)
{
    ltd_msgbox_t * mbox = (ltd_msgbox_t *)obj;
    if(mbox->footer == NULL) {
        mbox->footer = ltd_obj_class_create_obj(&ltd_msgbox_footer_class, obj);
        assert(obj);
        if(mbox->footer == NULL) return NULL;
        ltd_obj_class_init_obj(mbox->footer);

        ltd_obj_set_style_base_dir(mbox->footer, LTD_BASE_DIR_RTL, 0);
        ltd_obj_set_flex_flow(mbox->footer, LTD_FLEX_FLOW_ROW_WRAP);
        // ltd_obj_set_flex_align(mbox->footer, LTD_FLEX_ALIGN_SPACE_EVENLY, LTD_FLEX_ALIGN_CENTER, LTD_FLEX_ALIGN_CENTER);
    }

    ltd_obj_t * btn = ltd_obj_class_create_obj(&ltd_msgbox_footer_button_class, mbox->footer);
    assert(obj);
    if(btn == NULL) return NULL;
    ltd_obj_class_init_obj(btn);
    ltd_obj_align(btn, LTD_ALIGN_CENTER, -50, 10);

    if(text) {
        ltd_obj_t * label = ltd_text_create(btn, text);
        ltd_obj_align(label, LTD_ALIGN_CENTER, 0, 0);
    }

    return btn;
}

ltd_obj_t * ltd_msgbox_add_close_button(ltd_obj_t * obj)
{
    ltd_obj_t * btn = ltd_msgbox_add_header_button(obj, "X");
    ltd_obj_add_event_cb(btn, msgbox_close_click_event_cb, GUI_EVENT_CLICKED, NULL);
    return btn;
}

ltd_obj_t * ltd_msgbox_get_header(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_msgbox_t * mbox = (ltd_msgbox_t *)obj;
    return mbox->header;
}

ltd_obj_t * ltd_msgbox_get_footer(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_msgbox_t * mbox = (ltd_msgbox_t *)obj;
    return mbox->header;
}

ltd_obj_t * ltd_msgbox_get_content(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_msgbox_t * mbox = (ltd_msgbox_t *)obj;
    return mbox->content;
}

ltd_obj_t * ltd_msgbox_get_title(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_msgbox_t * mbox = (ltd_msgbox_t *)obj;
    return mbox->title;
}

void ltd_msgbox_close(ltd_obj_t * obj)
{
    if(ltd_obj_has_flag(obj, LTD_MSGBOX_FLAG_AUTO_PARENT)) ltd_obj_delete(ltd_obj_get_parent(obj));
    else ltd_obj_delete(obj);
}

void ltd_msgbox_close_async(ltd_obj_t * obj)
{
    if(ltd_obj_has_flag(obj, LTD_MSGBOX_FLAG_AUTO_PARENT)) ltd_obj_delete_async(ltd_obj_get_parent(obj));
    else ltd_obj_delete_async(obj);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void msgbox_close_click_event_cb(ltd_event_t * e)
{
    ltd_obj_t * btn = ltd_event_get_current_target(e);
    ltd_obj_t * mbox = ltd_obj_get_parent(ltd_obj_get_parent(btn));
    ltd_msgbox_close(mbox);
}

#endif /*CONFIG_USE_MSGBOX*/
