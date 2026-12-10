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


#include "kernel/core/ltd-dummy-tick.h"
#include "sinxos/gui/core/ltd-obj.h"
#include "sinxos/gui/core/ltd-gui-refresh.h"
#include "sinxos/gui/core/ltd-group.h"
#include "sinxos/gui/core/ltd-display.h"
#include "sinxos/gui/core/ltd-display-private.h"
#include "sinxos/gui/styles/ltd-theme.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"
#include "sinxos/assert.h"
#include "sinxos/log/ltd-log.h"
#include "sinxos/math/math.h"
#include "sinxos/string.h"


#define MY_CLASS &ltd_obj_class
#define LTD_OBJ_DEF_WIDTH    (LTD_DPX(100))
#define LTD_OBJ_DEF_HEIGHT   (LTD_DPX(50))
#define STYLE_TRANSITION_MAX 32


static void ltd_obj_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_obj_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_obj_draw(ltd_event_t * e);
static void ltd_obj_event(const ltd_obj_class_t * class_p, ltd_event_t * e);
static void draw_scrollbar(ltd_obj_t * obj, ltd_layer_t * layer);
static bool scrollbar_init_draw_dsc(ltd_obj_t * obj, ltd_draw_rect_dsc_t * dsc);
static bool obj_valid_child(const ltd_obj_t * parent, const ltd_obj_t * obj_to_find);
static void update_obj_state(ltd_obj_t * obj, ltd_state_t new_state);
#ifdef CONFIG_USE_OBJ_PROPERTY
    static bool ltd_obj_set_any(ltd_obj_t *, ltd_prop_id_t, const ltd_property_t *);
    static bool ltd_obj_get_any(const ltd_obj_t *, ltd_prop_id_t, ltd_property_t *);
#endif

/**********************
 *  STATIC VARIABLES
 **********************/
#ifdef CONFIG_USE_OBJ_PROPERTY
static const ltd_property_ops_t properties[] = {
    {
        .id = LTD_PROPERTY_OBJ_PARENT,
        .setter = ltd_obj_set_parent,
        .getter = ltd_obj_get_parent,
    },
    {
        .id = LTD_PROPERTY_ID_ANY,
        .setter = ltd_obj_set_any,
        .getter = ltd_obj_get_any,
    }
};
#endif

const ltd_obj_class_t ltd_obj_class = {
    .constructor_cb = ltd_obj_constructor,
    .destructor_cb = ltd_obj_destructor,
    .event_cb = ltd_obj_event,
    .width_def = CONFIG_DPI,
    .height_def = CONFIG_DPI,
    .editable = LTD_OBJ_CLASS_EDITABLE_FALSE,
    .group_def = LTD_OBJ_CLASS_GROUP_DEF_FALSE,
    .instance_size = (sizeof(ltd_obj_t)),
    .base_class = NULL,
    .name = "obj",
#ifdef CONFIG_USE_OBJ_PROPERTY
    .prop_index_start = LTD_PROPERTY_OBJ_START,
    .prop_index_end = LTD_PROPERTY_OBJ_END,
    .properties = properties,
    .properties_count = sizeof(properties) / sizeof(properties[0]),
#endif
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

ltd_obj_t * ltd_obj_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

/*-----------------
 * Attribute set
 *----------------*/

void ltd_obj_add_flag(ltd_obj_t * obj, ltd_obj_flag_t f)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    bool was_on_layout = ltd_obj_is_layout_positioned(obj);

    /* We must invalidate the area occupied by the object before we hide it as calls to invalidate hidden objects are ignored */
    if(f & LTD_OBJ_FLAG_HIDDEN) ltd_obj_invalidate(obj);

    obj->flags |= f;

    if(f & LTD_OBJ_FLAG_HIDDEN) {
        if(ltd_obj_has_state(obj, LTD_STATE_FOCUSED)) {
            ltd_group_t * group = ltd_obj_get_group(obj);
            if(group != NULL) {
                ltd_group_focus_next(group);
                ltd_obj_t * next_obj = ltd_group_get_focused(group);
                if(next_obj != NULL) {
                    ltd_obj_invalidate(next_obj);
                }
            }
        }
    }

    if((was_on_layout != ltd_obj_is_layout_positioned(obj)) || (f & (LTD_OBJ_FLAG_LAYOUT_1 |  LTD_OBJ_FLAG_LAYOUT_2))) {
        ltd_obj_mark_layout_as_dirty(ltd_obj_get_parent(obj));
        ltd_obj_mark_layout_as_dirty(obj);
    }

    if(f & LTD_OBJ_FLAG_SCROLLABLE) {
        ltd_area_t hor_area, ver_area;
        ltd_obj_get_scrollbar_area(obj, &hor_area, &ver_area);
        ltd_obj_invalidate_area(obj, &hor_area);
        ltd_obj_invalidate_area(obj, &ver_area);
    }
}

void ltd_obj_remove_flag(ltd_obj_t * obj, ltd_obj_flag_t f)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    bool was_on_layout = ltd_obj_is_layout_positioned(obj);
    if(f & LTD_OBJ_FLAG_SCROLLABLE) {
        ltd_area_t hor_area, ver_area;
        ltd_obj_get_scrollbar_area(obj, &hor_area, &ver_area);
        ltd_obj_invalidate_area(obj, &hor_area);
        ltd_obj_invalidate_area(obj, &ver_area);
    }

    obj->flags &= (~f);

    if(f & LTD_OBJ_FLAG_HIDDEN) {
        ltd_obj_invalidate(obj);
        if(ltd_obj_is_layout_positioned(obj)) {
            ltd_obj_mark_layout_as_dirty(ltd_obj_get_parent(obj));
            ltd_obj_mark_layout_as_dirty(obj);
        }
    }

    if((was_on_layout != ltd_obj_is_layout_positioned(obj)) || (f & (LTD_OBJ_FLAG_LAYOUT_1 |  LTD_OBJ_FLAG_LAYOUT_2))) {
        ltd_obj_mark_layout_as_dirty(ltd_obj_get_parent(obj));
    }

}

void ltd_obj_update_flag(ltd_obj_t * obj, ltd_obj_flag_t f, bool v)
{
    if(v) ltd_obj_add_flag(obj, f);
    else ltd_obj_remove_flag(obj, f);
}

void ltd_obj_add_state(ltd_obj_t * obj, ltd_state_t state)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_state_t new_state = obj->state | state;
    if(obj->state != new_state) {

        if(new_state & LTD_STATE_DISABLED) {
            ltd_indev_reset(NULL, obj);
        }

        update_obj_state(obj, new_state);
    }
}

void ltd_obj_remove_state(ltd_obj_t * obj, ltd_state_t state)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_state_t new_state = obj->state & (~state);
    if(obj->state != new_state) {
        update_obj_state(obj, new_state);
    }
}

void ltd_obj_set_state(ltd_obj_t * obj, ltd_state_t state, bool v)
{
    if(v) ltd_obj_add_state(obj, state);
    else ltd_obj_remove_state(obj, state);
}

/*=======================
 * Getter functions
 *======================*/

bool ltd_obj_has_flag(const ltd_obj_t * obj, ltd_obj_flag_t f)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    return (obj->flags & f)  == f;
}

bool ltd_obj_has_flag_any(const ltd_obj_t * obj, ltd_obj_flag_t f)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    return !!(obj->flags & f);
}

ltd_state_t ltd_obj_get_state(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    return obj->state;
}

bool ltd_obj_has_state(const ltd_obj_t * obj, ltd_state_t state)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    return !!(obj->state & state);
}

ltd_group_t * ltd_obj_get_group(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    if(obj->spec_attr) return obj->spec_attr->group_p;
    else return NULL;
}

/*-------------------
 * OTHER FUNCTIONS
 *------------------*/

void ltd_obj_allocate_spec_attr(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    if(obj->spec_attr == NULL) {
        obj->spec_attr = calloc(1, sizeof(_ltd_obj_spec_attr_t));
        assert(obj->spec_attr);
        if(obj->spec_attr == NULL) return;

        obj->spec_attr->scroll_dir = LTD_DIR_ALL;
        obj->spec_attr->scrollbar_mode = LTD_SCROLLBAR_MODE_AUTO;
    }
}

bool ltd_obj_check_type(const ltd_obj_t * obj, const ltd_obj_class_t * class_p)
{
    if(obj == NULL) return false;
    return obj->class_p == class_p;
}

bool ltd_obj_has_class(const ltd_obj_t * obj, const ltd_obj_class_t * class_p)
{
    const ltd_obj_class_t * obj_class = obj->class_p;
    while(obj_class) {
        if(obj_class == class_p) return true;
        obj_class = obj_class->base_class;
    }

    return false;
}

const ltd_obj_class_t * ltd_obj_get_class(const ltd_obj_t * obj)
{
    return obj->class_p;
}

bool ltd_obj_is_valid(const ltd_obj_t * obj)
{
    ltd_display_t * disp = ltd_display_get_next(NULL);
    while(disp) {
        uint32_t i;
        for(i = 0; i < disp->screen_cnt; i++) {
            if(disp->screens[i] == obj) return true;
            bool found = obj_valid_child(disp->screens[i], obj);
            if(found) return true;
        }

        disp = ltd_display_get_next(disp);
    }

    return false;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_obj_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_obj_t * parent = obj->parent;
    if(parent) {
        int32_t sl = ltd_obj_get_scroll_left(parent);
        int32_t st = ltd_obj_get_scroll_top(parent);

        obj->coords.y1 = parent->coords.y1 + ltd_obj_get_style_pad_top(parent, LTD_PART_MAIN) - st;
        obj->coords.y2 = obj->coords.y1 - 1;
        obj->coords.x1  = parent->coords.x1 + ltd_obj_get_style_pad_left(parent, LTD_PART_MAIN) - sl;
        obj->coords.x2  = obj->coords.x1 - 1;
    }

    /*Set attributes*/
    obj->flags = LTD_OBJ_FLAG_CLICKABLE;
    obj->flags |= LTD_OBJ_FLAG_SNAPPABLE;
    if(parent) obj->flags |= LTD_OBJ_FLAG_PRESS_LOCK;
    if(parent) obj->flags |= LTD_OBJ_FLAG_SCROLL_CHAIN;
    obj->flags |= LTD_OBJ_FLAG_CLICK_FOCUSABLE;
    obj->flags |= LTD_OBJ_FLAG_SCROLLABLE;
    obj->flags |= LTD_OBJ_FLAG_SCROLL_ELASTIC;
    obj->flags |= LTD_OBJ_FLAG_SCROLL_MOMENTUM;
    obj->flags |= LTD_OBJ_FLAG_SCROLL_WITH_ARROW;
    if(parent) obj->flags |= LTD_OBJ_FLAG_GESTURE_BUBBLE;

#ifdef CONFIG_USE_OBJ_ID
    ltd_obj_assign_id(class_p, obj);
#endif

    LTD_TRACE_OBJ_CREATE("finished");
}

static void ltd_obj_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    _ltd_event_mark_deleted(obj);

    /*Remove all style*/
    ltd_obj_enable_style_refresh(false); /*No need to refresh the style because the object will be deleted*/
    ltd_obj_remove_style_all(obj);
    ltd_obj_enable_style_refresh(true);

    /*Remove the animations from this object*/
    ltd_anim_delete(obj, NULL);

    /*Delete from the group*/
    ltd_group_t * group = ltd_obj_get_group(obj);
    if(group) ltd_group_remove_obj(obj);

    if(obj->spec_attr) {
        if(obj->spec_attr->children) {
            free(obj->spec_attr->children);
            obj->spec_attr->children = NULL;
        }

        ltd_event_remove_all(&obj->spec_attr->event_list);

        free(obj->spec_attr);
        obj->spec_attr = NULL;
    }

#ifdef CONFIG_USE_OBJ_ID
    ltd_obj_free_id(obj);
#endif
}

static void ltd_obj_draw(ltd_event_t * e)
{
    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    if(code == GUI_EVENT_COVER_CHECK) {
        ltd_cover_check_info_t * info = ltd_event_get_param(e);
        if(info->res == LTD_COVER_RES_MASKED) return;
        if(ltd_obj_get_style_clip_corner(obj, LTD_PART_MAIN)) {
            info->res = LTD_COVER_RES_MASKED;
            return;
        }

        /*Most trivial test. Is the mask fully IN the object? If no it surely doesn't cover it*/
        int32_t r = ltd_obj_get_style_radius(obj, LTD_PART_MAIN);
        int32_t w = ltd_obj_get_style_transform_width(obj, LTD_PART_MAIN);
        int32_t h = ltd_obj_get_style_transform_height(obj, LTD_PART_MAIN);
        ltd_area_t coords;
        ltd_area_copy(&coords, &obj->coords);
        ltd_area_increase(&coords, w, h);

        if(_ltd_area_is_in(info->area, &coords, r) == false) {
            info->res = LTD_COVER_RES_NOT_COVER;
            return;
        }

        if(ltd_obj_get_style_bg_opa(obj, LTD_PART_MAIN) < LTD_OPA_MAX) {
            info->res = LTD_COVER_RES_NOT_COVER;
            return;
        }

        if(ltd_obj_get_style_opa(obj, LTD_PART_MAIN) < LTD_OPA_MAX) {
            info->res = LTD_COVER_RES_NOT_COVER;
            return;
        }

        if(ltd_obj_get_style_bg_grad_dir(obj, 0) != LTD_GRAD_DIR_NONE) {
            if(ltd_obj_get_style_bg_grad_opa(obj, 0) < LTD_OPA_MAX) {
                info->res = LTD_COVER_RES_NOT_COVER;
                return;
            }
            const ltd_grad_dsc_t * grad_dsc = ltd_obj_get_style_bg_grad(obj, 0);
            if(grad_dsc) {
                uint32_t i;
                for(i = 0; i < grad_dsc->stops_count; i++) {
                    if(grad_dsc->stops[i].opa < LTD_OPA_MAX) {
                        info->res = LTD_COVER_RES_NOT_COVER;
                        return;
                    }
                }
            }
        }
        info->res = LTD_COVER_RES_COVER;

    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        ltd_layer_t * layer = ltd_event_get_layer(e);
        ltd_draw_rect_dsc_t draw_dsc;
        ltd_draw_rect_dsc_init(&draw_dsc);

        ltd_obj_init_draw_rect_dsc(obj, LTD_PART_MAIN, &draw_dsc);
        /*If the border is drawn later disable loading its properties*/
        if(ltd_obj_get_style_border_post(obj, LTD_PART_MAIN)) {
            draw_dsc.border_post = 1;
        }

        int32_t w = ltd_obj_get_style_transform_width(obj, LTD_PART_MAIN);
        int32_t h = ltd_obj_get_style_transform_height(obj, LTD_PART_MAIN);
        ltd_area_t coords;
        ltd_area_copy(&coords, &obj->coords);
        ltd_area_increase(&coords, w, h);

        ltd_draw_rect(layer, &draw_dsc, &coords);
    }
    else if(code == GUI_EVENT_DRAW_POST) {
        ltd_layer_t * layer = ltd_event_get_layer(e);
        draw_scrollbar(obj, layer);

        /*If the border is drawn later disable loading other properties*/
        if(ltd_obj_get_style_border_post(obj, LTD_PART_MAIN)) {
            ltd_draw_rect_dsc_t draw_dsc;
            ltd_draw_rect_dsc_init(&draw_dsc);
            draw_dsc.bg_opa = LTD_OPA_TRANSP;
            draw_dsc.bg_image_opa = LTD_OPA_TRANSP;
            draw_dsc.outline_opa = LTD_OPA_TRANSP;
            draw_dsc.shadow_opa = LTD_OPA_TRANSP;
            ltd_obj_init_draw_rect_dsc(obj, LTD_PART_MAIN, &draw_dsc);

            int32_t w = ltd_obj_get_style_transform_width(obj, LTD_PART_MAIN);
            int32_t h = ltd_obj_get_style_transform_height(obj, LTD_PART_MAIN);
            ltd_area_t coords;
            ltd_area_copy(&coords, &obj->coords);
            ltd_area_increase(&coords, w, h);

            ltd_draw_rect(layer, &draw_dsc, &coords);
        }
    }
}

static void draw_scrollbar(ltd_obj_t * obj, ltd_layer_t * layer)
{

    ltd_area_t hor_area;
    ltd_area_t ver_area;
    ltd_obj_get_scrollbar_area(obj, &hor_area, &ver_area);

    if(ltd_area_get_size(&hor_area) <= 0 && ltd_area_get_size(&ver_area) <= 0) return;

    ltd_draw_rect_dsc_t draw_dsc;
    bool sb_res = scrollbar_init_draw_dsc(obj, &draw_dsc);
    if(sb_res != true) return;

    if(ltd_area_get_size(&hor_area) > 0) {
        draw_dsc.base.id1 = 0;
        ltd_draw_rect(layer, &draw_dsc, &hor_area);
    }
    if(ltd_area_get_size(&ver_area) > 0) {
        draw_dsc.base.id1 = 1;
        ltd_draw_rect(layer, &draw_dsc, &ver_area);
    }
}

/**
 * Initialize the draw descriptor for the scrollbar
 * @param obj pointer to an object
 * @param dsc the draw descriptor to initialize
 * @return true: the scrollbar is visible; false: the scrollbar is not visible
 */
static bool scrollbar_init_draw_dsc(ltd_obj_t * obj, ltd_draw_rect_dsc_t * dsc)
{
    ltd_draw_rect_dsc_init(dsc);
    dsc->bg_opa = ltd_obj_get_style_bg_opa(obj, LTD_PART_SCROLLBAR);
    if(dsc->bg_opa > LTD_OPA_MIN) {
        dsc->bg_color = ltd_obj_get_style_bg_color(obj, LTD_PART_SCROLLBAR);
    }

    dsc->border_opa = ltd_obj_get_style_border_opa(obj, LTD_PART_SCROLLBAR);
    if(dsc->border_opa > LTD_OPA_MIN) {
        dsc->border_width = ltd_obj_get_style_border_width(obj, LTD_PART_SCROLLBAR);
        if(dsc->border_width > 0) {
            dsc->border_color = ltd_obj_get_style_border_color(obj, LTD_PART_SCROLLBAR);
        }
        else {
            dsc->border_opa = LTD_OPA_TRANSP;
        }
    }

    dsc->shadow_opa = ltd_obj_get_style_shadow_opa(obj, LTD_PART_SCROLLBAR);
    if(dsc->shadow_opa > LTD_OPA_MIN) {
        dsc->shadow_width = ltd_obj_get_style_shadow_width(obj, LTD_PART_SCROLLBAR);
        if(dsc->shadow_width > 0) {
            dsc->shadow_spread = ltd_obj_get_style_shadow_spread(obj, LTD_PART_SCROLLBAR);
            dsc->shadow_color = ltd_obj_get_style_shadow_color(obj, LTD_PART_SCROLLBAR);
        }
        else {
            dsc->shadow_opa = LTD_OPA_TRANSP;
        }
    }

    ltd_opa_t opa = ltd_obj_get_style_opa_recursive(obj, LTD_PART_SCROLLBAR);
    if(opa < LTD_OPA_MAX) {
        ltd_opa_t v = LTD_OPA_MIX2(dsc->bg_opa, opa);
        dsc->bg_opa = v;
        dsc->border_opa = v;
        dsc->shadow_opa = v;
    }

    if(dsc->bg_opa != LTD_OPA_TRANSP || dsc->border_opa != LTD_OPA_TRANSP || dsc->shadow_opa != LTD_OPA_TRANSP) {
        dsc->radius = ltd_obj_get_style_radius(obj, LTD_PART_SCROLLBAR);
        return true;
    }
    else {
        return false;
    }
}

static void ltd_obj_event(const ltd_obj_class_t * class_p, ltd_event_t * e)
{
    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    if(code == GUI_EVENT_PRESSED) {
        ltd_obj_add_state(obj, LTD_STATE_PRESSED);
    }
    else if(code == GUI_EVENT_RELEASED) {
        ltd_obj_remove_state(obj, LTD_STATE_PRESSED);
        void * param = ltd_event_get_param(e);
        /*Go the checked state if enabled*/
        if(ltd_indev_get_scroll_obj(param) == NULL && ltd_obj_has_flag(obj, LTD_OBJ_FLAG_CHECKABLE)) {
            if(!(ltd_obj_get_state(obj) & LTD_STATE_CHECKED)) ltd_obj_add_state(obj, LTD_STATE_CHECKED);
            else ltd_obj_remove_state(obj, LTD_STATE_CHECKED);

            bool res = ltd_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
            if(res != true) return;
        }
    }
    else if(code == GUI_EVENT_PRESS_LOST) {
        ltd_obj_remove_state(obj, LTD_STATE_PRESSED);
    }
    else if(code == GUI_EVENT_STYLE_CHANGED) {
        uint32_t child_cnt = ltd_obj_get_child_count(obj);
        for(uint32_t i = 0; i < child_cnt; i++) {
            ltd_obj_t * child = obj->spec_attr->children[i];
            ltd_obj_mark_layout_as_dirty(child);
        }
    }
    else if(code == GUI_EVENT_KEY) {
        if(ltd_obj_has_flag(obj, LTD_OBJ_FLAG_CHECKABLE)) {
            uint32_t c = ltd_event_get_key(e);
            if(c == LTD_KEY_RIGHT || c == LTD_KEY_UP) {
                ltd_obj_add_state(obj, LTD_STATE_CHECKED);
            }
            else if(c == LTD_KEY_LEFT || c == LTD_KEY_DOWN) {
                ltd_obj_remove_state(obj, LTD_STATE_CHECKED);
            }

            /*With Enter GUI_EVENT_RELEASED will send VALUE_CHANGE event*/
            if(c != LTD_KEY_ENTER) {
                bool res = ltd_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
                if(res != true) return;
            }
        }
        else if(ltd_obj_has_flag(obj, LTD_OBJ_FLAG_SCROLLABLE | LTD_OBJ_FLAG_SCROLL_WITH_ARROW) && !ltd_obj_is_editable(obj)) {
            /*scroll by keypad or encoder*/
            ltd_anim_enable_t anim_enable = LTD_ANIM_OFF;
            int32_t sl = ltd_obj_get_scroll_left(obj);
            int32_t sr = ltd_obj_get_scroll_right(obj);
            uint32_t c = ltd_event_get_key(e);
            if(c == LTD_KEY_DOWN) {
                /*use scroll_to_x/y functions to enforce scroll limits*/
                ltd_obj_scroll_to_y(obj, ltd_obj_get_scroll_y(obj) + ltd_obj_get_height(obj) / 4, anim_enable);
            }
            else if(c == LTD_KEY_UP) {
                ltd_obj_scroll_to_y(obj, ltd_obj_get_scroll_y(obj) - ltd_obj_get_height(obj) / 4, anim_enable);
            }
            else if(c == LTD_KEY_RIGHT) {
                /*If the object can't be scrolled horizontally then scroll it vertically*/
                if(!((ltd_obj_get_scroll_dir(obj) & LTD_DIR_HOR) && (sl > 0 || sr > 0)))
                    ltd_obj_scroll_to_y(obj, ltd_obj_get_scroll_y(obj) + ltd_obj_get_height(obj) / 4, anim_enable);
                else
                    ltd_obj_scroll_to_x(obj, ltd_obj_get_scroll_x(obj) + ltd_obj_get_width(obj) / 4, anim_enable);
            }
            else if(c == LTD_KEY_LEFT) {
                /*If the object can't be scrolled horizontally then scroll it vertically*/
                if(!((ltd_obj_get_scroll_dir(obj) & LTD_DIR_HOR) && (sl > 0 || sr > 0)))
                    ltd_obj_scroll_to_y(obj, ltd_obj_get_scroll_y(obj) - ltd_obj_get_height(obj) / 4, anim_enable);
                else
                    ltd_obj_scroll_to_x(obj, ltd_obj_get_scroll_x(obj) - ltd_obj_get_width(obj) / 4, anim_enable);
            }
        }
    }
    else if(code == GUI_EVENT_FOCUSED) {
        if(ltd_obj_has_flag(obj, LTD_OBJ_FLAG_SCROLL_ON_FOCUS)) {
            ltd_obj_scroll_to_view_recursive(obj, LTD_ANIM_ON);
        }

        bool editing = false;
        editing = ltd_group_get_editing(ltd_obj_get_group(obj));
        ltd_state_t state = LTD_STATE_FOCUSED;

        /* Use the indev for then indev handler.
         * But if the obj was focused manually it returns NULL so try to
         * use the indev from the event*/
        ltd_indev_t * indev = ltd_indev_active();
        if(indev == NULL) indev = ltd_event_get_indev(e);

        ltd_indev_type_t indev_type = ltd_indev_get_type(indev);
        if(indev_type == LTD_INDEV_TYPE_KEYPAD || indev_type == LTD_INDEV_TYPE_ENCODER) state |= LTD_STATE_FOCUS_KEY;
        if(editing) {
            state |= LTD_STATE_EDITED;
            ltd_obj_add_state(obj, state);
        }
        else {
            ltd_obj_add_state(obj, state);
            ltd_obj_remove_state(obj, LTD_STATE_EDITED);
        }
    }
    else if(code == GUI_EVENT_SCROLL_BEGIN) {
        ltd_obj_add_state(obj, LTD_STATE_SCROLLED);
    }
    else if(code == GUI_EVENT_SCROLL_END) {
        ltd_obj_remove_state(obj, LTD_STATE_SCROLLED);
        if(ltd_obj_get_scrollbar_mode(obj) == LTD_SCROLLBAR_MODE_ACTIVE) {
            ltd_area_t hor_area, ver_area;
            ltd_obj_get_scrollbar_area(obj, &hor_area, &ver_area);
            ltd_obj_invalidate_area(obj, &hor_area);
            ltd_obj_invalidate_area(obj, &ver_area);
        }
    }
    else if(code == GUI_EVENT_DEFOCUSED) {
        ltd_obj_remove_state(obj, LTD_STATE_FOCUSED | LTD_STATE_EDITED | LTD_STATE_FOCUS_KEY);
    }
    else if(code == GUI_EVENT_SIZE_CHANGED) {
        int32_t align = ltd_obj_get_style_align(obj, LTD_PART_MAIN);
        uint16_t layout = ltd_obj_get_style_layout(obj, LTD_PART_MAIN);
        if(layout || align) {
            ltd_obj_mark_layout_as_dirty(obj);
        }

        uint32_t i;
        uint32_t child_cnt = ltd_obj_get_child_count(obj);
        for(i = 0; i < child_cnt; i++) {
            ltd_obj_t * child = obj->spec_attr->children[i];
            ltd_obj_mark_layout_as_dirty(child);
        }
    }
    else if(code == GUI_EVENT_CHILD_CHANGED) {
        int32_t w = ltd_obj_get_style_width(obj, LTD_PART_MAIN);
        int32_t h = ltd_obj_get_style_height(obj, LTD_PART_MAIN);
        int32_t align = ltd_obj_get_style_align(obj, LTD_PART_MAIN);
        uint16_t layout = ltd_obj_get_style_layout(obj, LTD_PART_MAIN);
        if(layout || align || w == LTD_SIZE_CONTENT || h == LTD_SIZE_CONTENT) {
            ltd_obj_mark_layout_as_dirty(obj);
        }
    }
    else if(code == GUI_EVENT_CHILD_DELETED) {
        obj->readjust_scroll_after_layout = 1;
        ltd_obj_mark_layout_as_dirty(obj);
    }
    else if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {
        int32_t d = ltd_obj_calculate_ext_draw_size(obj, LTD_PART_MAIN);
        ltd_event_set_ext_draw_size(e, d);
    }
    else if(code == GUI_EVENT_DRAW_MAIN || code == GUI_EVENT_DRAW_POST || code == GUI_EVENT_COVER_CHECK) {
        ltd_obj_draw(e);
    }
    else if(code == GUI_EVENT_INDEV_RESET) {
        ltd_obj_remove_state(obj, LTD_STATE_PRESSED);
        ltd_obj_remove_state(obj, LTD_STATE_SCROLLED);
    }
}

/**
 * Set the state (fully overwrite) of an object.
 * If specified in the styles, transition animations will be started from the previous state to the current.
 * @param obj       pointer to an object
 * @param state     the new state
 */
static void update_obj_state(ltd_obj_t * obj, ltd_state_t new_state)
{
    if(obj->state == new_state) return;

    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_state_t prev_state = obj->state;

    _ltd_style_state_cmp_t cmp_res = _ltd_obj_style_state_compare(obj, prev_state, new_state);
    /*If there is no difference in styles there is nothing else to do*/
    if(cmp_res == _LTD_STYLE_STATE_CMP_SAME) {
        obj->state = new_state;
        return;
    }

    /*Invalidate the object in their current state*/
    ltd_obj_invalidate(obj);

    obj->state = new_state;

    ltd_obj_style_transition_dsc_t * ts = calloc(1, sizeof(ltd_obj_style_transition_dsc_t) * STYLE_TRANSITION_MAX);
    uint32_t tsi = 0;
    uint32_t i;
    for(i = 0; i < obj->style_cnt && tsi < STYLE_TRANSITION_MAX; i++) {
        ltd_obj_style_t * obj_style = &obj->styles[i];
        ltd_state_t state_act = ltd_obj_style_get_selector_state(obj->styles[i].selector);
        ltd_part_t part_act = ltd_obj_style_get_selector_part(obj->styles[i].selector);
        if(state_act & (~new_state)) continue; /*Skip unrelated styles*/
        if(obj_style->is_trans) continue;

        ltd_style_value_t v;
        if(ltd_style_get_prop_inlined(obj_style->style, LTD_STYLE_TRANSITION, &v) != LTD_STYLE_RES_FOUND) continue;
        const ltd_style_transition_dsc_t * tr = v.ptr;

        /*Add the props to the set if not added yet or added but with smaller weight*/
        uint32_t j;
        for(j = 0; tr->props[j] != 0 && tsi < STYLE_TRANSITION_MAX; j++) {
            uint32_t t;
            for(t = 0; t < tsi; t++) {
                ltd_style_selector_t selector = ts[t].selector;
                ltd_state_t state_ts = ltd_obj_style_get_selector_state(selector);
                ltd_part_t part_ts = ltd_obj_style_get_selector_part(selector);
                if(ts[t].prop == tr->props[j] && part_ts == part_act && state_ts >= state_act) break;
            }

            /*If not found  add it*/
            if(t == tsi) {
                ts[tsi].time = tr->time;
                ts[tsi].delay = tr->delay;
                ts[tsi].path_cb = tr->path_xcb;
                ts[tsi].prop = tr->props[j];
                ts[tsi].user_data = tr->user_data;
                ts[tsi].selector = obj_style->selector;
                tsi++;
            }
        }
    }

    for(i = 0; i < tsi; i++) {
        ltd_part_t part_act = ltd_obj_style_get_selector_part(ts[i].selector);
        _ltd_obj_style_create_transition(obj, part_act, prev_state, new_state, &ts[i]);
    }

    free(ts);

    if(cmp_res == _LTD_STYLE_STATE_CMP_DIFF_REDRAW) {
        /*Invalidation is not enough, e.g. layer type needs to be updated too*/
        ltd_obj_refresh_style(obj, LTD_PART_ANY, LTD_STYLE_PROP_ANY);
    }
    else if(cmp_res == _LTD_STYLE_STATE_CMP_DIFF_LAYOUT) {
        ltd_obj_refresh_style(obj, LTD_PART_ANY, LTD_STYLE_PROP_ANY);
    }
    else if(cmp_res == _LTD_STYLE_STATE_CMP_DIFF_DRAW_PAD) {
        ltd_obj_invalidate(obj);
        ltd_obj_refresh_ext_draw_size(obj);
    }
}

static bool obj_valid_child(const ltd_obj_t * parent, const ltd_obj_t * obj_to_find)
{
    /*Check all children of `parent`*/
    uint32_t child_cnt = 0;
    if(parent->spec_attr) child_cnt = parent->spec_attr->child_cnt;
    uint32_t i;
    for(i = 0; i < child_cnt; i++) {
        ltd_obj_t * child = parent->spec_attr->children[i];
        if(child == obj_to_find) {
            return true;
        }

        /*Check the children*/
        bool found = obj_valid_child(child, obj_to_find);
        if(found) {
            return true;
        }
    }
    return false;
}

#ifdef CONFIG_USE_OBJ_PROPERTY
static bool ltd_obj_set_any(ltd_obj_t * obj, ltd_prop_id_t id, const ltd_property_t * prop)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    if(id >= LTD_PROPERTY_OBJ_FLAG_START && id <= LTD_PROPERTY_OBJ_FLAG_END) {
        ltd_obj_flag_t flag = 1L << (id - LTD_PROPERTY_OBJ_FLAG_START);
        if(prop->num) ltd_obj_add_flag(obj, flag);
        else ltd_obj_remove_flag(obj, flag);
        return true;
    }
    else if(id >= LTD_PROPERTY_OBJ_STATE_START && id <= LTD_PROPERTY_OBJ_STATE_END) {
        ltd_state_t state = 1L << (id - LTD_PROPERTY_OBJ_STATE_START);
        if(id == LTD_PROPERTY_OBJ_STATE_ANY) {
            state = LTD_STATE_ANY;
        }

        if(prop->num) ltd_obj_add_state(obj, state);
        else ltd_obj_remove_state(obj, state);
        return true;
    }
    else {
        return false;
    }
}

static bool ltd_obj_get_any(const ltd_obj_t * obj, ltd_prop_id_t id, ltd_property_t * prop)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    if(id >= LTD_PROPERTY_OBJ_FLAG_START && id <= LTD_PROPERTY_OBJ_FLAG_END) {
        ltd_obj_flag_t flag = 1L << (id - LTD_PROPERTY_OBJ_FLAG_START);
        prop->id = id;
        prop->num = obj->flags & flag;
        return true;
    }
    else if(id >= LTD_PROPERTY_OBJ_STATE_START && id <= LTD_PROPERTY_OBJ_STATE_END) {
        prop->id = id;
        if(id == LTD_PROPERTY_OBJ_STATE_ANY) {
            prop->num = obj->state;
        }
        else {
            ltd_obj_flag_t flag = 1L << (id - LTD_PROPERTY_OBJ_STATE_START);
            prop->num = obj->state & flag;
        }
        return true;
    }
    else {
        return false;
    }
}
#endif
