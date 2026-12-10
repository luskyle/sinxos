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

#include "sinxos/gui/controls/sinxos-msgbox.h"
#include "sinxos/gui/controls/sinxos-text.h"
#include "sinxos/gui/controls/sinxos-button.h"
#include "sinxos/gui/controls/sinxos-image.h"
#include "sinxos/gui/controls/sinxos-flex.h"
#include "sinxos/string.h"

#ifdef CONFIG_USE_MSGBOX


#define SINXOS_MSGBOX_FLAG_AUTO_PARENT  SINXOS_OBJ_FLAG_WIDGET_1        /*Mark that the parent was automatically created*/
#define MY_CLASS    &sinxos_msgbox_class

static void msgbox_close_click_event_cb(sinxos_event_t * e);

#define g_width 100
#define g_height 100
#define private_dpi 300


const sinxos_obj_class_t sinxos_msgbox_class = {
    .base_class = &sinxos_obj_class,
    .width_def = private_dpi,
    .height_def = 2 * private_dpi / 3,
    .instance_size = sizeof(sinxos_msgbox_t),
    .name = "msgbox",
};

const sinxos_obj_class_t sinxos_msgbox_header_class = {
    .base_class = &sinxos_obj_class,
    .width_def = private_dpi,
    .height_def = private_dpi / 3,
    .instance_size = sizeof(sinxos_obj_t),
    .name = "msgbox-header",
};

const sinxos_obj_class_t sinxos_msgbox_content_class = {
    .base_class = &sinxos_obj_class,
    .width_def = private_dpi,
    .height_def = 2*g_height/2.5,
    .instance_size = sizeof(sinxos_obj_t),
    .name = "msgbox-content",
};

const sinxos_obj_class_t sinxos_msgbox_footer_class = {
    .base_class = &sinxos_obj_class,
    .width_def = private_dpi,
    .height_def = private_dpi / 3,
    .instance_size = sizeof(sinxos_obj_t),
    .name = "msgbox-footer",
};

const sinxos_obj_class_t sinxos_msgbox_footer_button_class = {
    .base_class = &sinxos_obj_class,
    .width_def = private_dpi / 5,
    .height_def = g_height / 2.5,
    .instance_size = sizeof(sinxos_obj_t),
    .group_def = SINXOS_OBJ_CLASS_GROUP_DEF_TRUE,
    .name = "msgbox-footer-button",
};

const sinxos_obj_class_t sinxos_msgbox_header_button_class = {
    .base_class = &sinxos_obj_class,
    .width_def = private_dpi / 3,
    .height_def = SINXOS_PCT(g_height),
    .instance_size = sizeof(sinxos_obj_t),
    .group_def = SINXOS_OBJ_CLASS_GROUP_DEF_TRUE,
    .name = "msgbox-header-button",
};

const sinxos_obj_class_t sinxos_msgbox_backdrop_class = {
    .base_class = &sinxos_obj_class,
    .width_def = private_dpi,
    .height_def = private_dpi,
    .instance_size = sizeof(sinxos_obj_t),
    .name = "msgbox-backdrop",
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

sinxos_obj_t * sinxos_msgbox_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    bool auto_parent = false;
    if(parent == NULL) {
        auto_parent = true;
        parent = sinxos_obj_class_create_obj(&sinxos_msgbox_backdrop_class, sinxos_layer_top());
        assert(parent);
        sinxos_obj_class_init_obj(parent);
        sinxos_obj_remove_flag(parent, SINXOS_OBJ_FLAG_IGNORE_LAYOUT);
        sinxos_obj_set_size(parent, SINXOS_PCT(g_width), SINXOS_PCT(g_height));
    }

    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_msgbox_class, parent);
    assert(obj);
    if(obj == NULL) return NULL;
    sinxos_obj_class_init_obj(obj);
    sinxos_msgbox_t * mbox = (sinxos_msgbox_t *)obj;
    sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_COLUMN);

    if(auto_parent) sinxos_obj_add_flag(obj, SINXOS_MSGBOX_FLAG_AUTO_PARENT);

    mbox->content = sinxos_obj_class_create_obj(&sinxos_msgbox_content_class, obj);
    assert(obj);
    if(mbox->content == NULL) return NULL;
    sinxos_obj_class_init_obj(mbox->content);
    sinxos_obj_set_flex_flow(mbox->content, SINXOS_FLEX_FLOW_COLUMN);

    sinxos_obj_center(obj);
    return obj;
}

sinxos_obj_t * sinxos_msgbox_add_title(sinxos_obj_t * obj, const char * title)
{
    sinxos_msgbox_t * mbox = (sinxos_msgbox_t *)obj;
    if(mbox->header == NULL) {
        mbox->header = sinxos_obj_class_create_obj(&sinxos_msgbox_header_class, obj);
        assert(obj);
        if(mbox->header == NULL) return NULL;
        sinxos_obj_class_init_obj(mbox->header);

        sinxos_obj_set_size(mbox->header, sinxos_pct(g_width), sinxos_display_get_dpi(sinxos_obj_get_display(obj)) / 3);
        sinxos_obj_set_flex_flow(mbox->header, SINXOS_FLEX_FLOW_ROW);
        sinxos_obj_set_flex_align(mbox->header, SINXOS_FLEX_ALIGN_START, SINXOS_FLEX_ALIGN_CENTER, SINXOS_FLEX_ALIGN_CENTER);
        sinxos_obj_move_to_index(mbox->header, 0);
    }

    if(mbox->title == NULL) {
        mbox->title = sinxos_text_create(mbox->header, NULL);
        sinxos_obj_set_flex_grow(mbox->title, 1);
    }

    sinxos_text_set_text(mbox->title, title);
    sinxos_obj_set_style_bg_color(mbox->header, sinxos_color_white(), 0);

    return mbox->title;
}

sinxos_obj_t * sinxos_msgbox_add_header_button(sinxos_obj_t * obj, const char* text)
{
    sinxos_msgbox_t * mbox = (sinxos_msgbox_t *)obj;
    if(mbox->header == NULL) {
        sinxos_msgbox_add_title(obj, ""); /*Just to push the buttons to the right*/
    }

    sinxos_obj_t * btn = sinxos_obj_class_create_obj(&sinxos_msgbox_header_button_class, mbox->header);
    assert(obj);
    if(btn == NULL) return NULL;
    sinxos_obj_class_init_obj(btn);

    if(text) {
        sinxos_obj_t *label = sinxos_text_create(btn, text);
        // sinxos_obj_center(label);
        sinxos_obj_align(label, SINXOS_ALIGN_BOTTOM_RIGHT, 0, 0);

        sinxos_obj_set_style_text_color(label, sinxos_color_black(), 0);
        sinxos_obj_set_style_shadow_offset_y(label, 0, 0);
        sinxos_obj_set_style_border_width(label, 0, 0);
    }

    sinxos_obj_set_style_bg_color(btn, sinxos_color_white(), 0);
    sinxos_obj_set_style_shadow_offset_y(btn, 0, 0);
    sinxos_obj_set_style_border_width(btn, 0, 0);

    return btn;
}

sinxos_obj_t * sinxos_msgbox_add_text(sinxos_obj_t * obj, const char * text)
{
    sinxos_msgbox_t * mbox = (sinxos_msgbox_t *)obj;

    sinxos_obj_t * label = sinxos_text_create(mbox->content, text);
    sinxos_obj_set_width(label, sinxos_pct(g_width));

    return label;
}

sinxos_obj_t * sinxos_msgbox_add_footer_button(sinxos_obj_t * obj, const char * text)
{
    sinxos_msgbox_t * mbox = (sinxos_msgbox_t *)obj;
    if(mbox->footer == NULL) {
        mbox->footer = sinxos_obj_class_create_obj(&sinxos_msgbox_footer_class, obj);
        assert(obj);
        if(mbox->footer == NULL) return NULL;
        sinxos_obj_class_init_obj(mbox->footer);

        sinxos_obj_set_style_base_dir(mbox->footer, SINXOS_BASE_DIR_RTL, 0);
        sinxos_obj_set_flex_flow(mbox->footer, SINXOS_FLEX_FLOW_ROW_WRAP);
        // sinxos_obj_set_flex_align(mbox->footer, SINXOS_FLEX_ALIGN_SPACE_EVENLY, SINXOS_FLEX_ALIGN_CENTER, SINXOS_FLEX_ALIGN_CENTER);
    }

    sinxos_obj_t * btn = sinxos_obj_class_create_obj(&sinxos_msgbox_footer_button_class, mbox->footer);
    assert(obj);
    if(btn == NULL) return NULL;
    sinxos_obj_class_init_obj(btn);
    sinxos_obj_align(btn, SINXOS_ALIGN_CENTER, -50, 10);

    if(text) {
        sinxos_obj_t * label = sinxos_text_create(btn, text);
        sinxos_obj_align(label, SINXOS_ALIGN_CENTER, 0, 0);
    }

    return btn;
}

sinxos_obj_t * sinxos_msgbox_add_close_button(sinxos_obj_t * obj)
{
    sinxos_obj_t * btn = sinxos_msgbox_add_header_button(obj, "X");
    sinxos_obj_add_event_cb(btn, msgbox_close_click_event_cb, GUI_EVENT_CLICKED, NULL);
    return btn;
}

sinxos_obj_t * sinxos_msgbox_get_header(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_msgbox_t * mbox = (sinxos_msgbox_t *)obj;
    return mbox->header;
}

sinxos_obj_t * sinxos_msgbox_get_footer(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_msgbox_t * mbox = (sinxos_msgbox_t *)obj;
    return mbox->header;
}

sinxos_obj_t * sinxos_msgbox_get_content(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_msgbox_t * mbox = (sinxos_msgbox_t *)obj;
    return mbox->content;
}

sinxos_obj_t * sinxos_msgbox_get_title(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_msgbox_t * mbox = (sinxos_msgbox_t *)obj;
    return mbox->title;
}

void sinxos_msgbox_close(sinxos_obj_t * obj)
{
    if(sinxos_obj_has_flag(obj, SINXOS_MSGBOX_FLAG_AUTO_PARENT)) sinxos_obj_delete(sinxos_obj_get_parent(obj));
    else sinxos_obj_delete(obj);
}

void sinxos_msgbox_close_async(sinxos_obj_t * obj)
{
    if(sinxos_obj_has_flag(obj, SINXOS_MSGBOX_FLAG_AUTO_PARENT)) sinxos_obj_delete_async(sinxos_obj_get_parent(obj));
    else sinxos_obj_delete_async(obj);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void msgbox_close_click_event_cb(sinxos_event_t * e)
{
    sinxos_obj_t * btn = sinxos_event_get_current_target(e);
    sinxos_obj_t * mbox = sinxos_obj_get_parent(sinxos_obj_get_parent(btn));
    sinxos_msgbox_close(mbox);
}

#endif /*CONFIG_USE_MSGBOX*/
