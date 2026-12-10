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


#include "kernel/core/sinxos-dummy-tick.h"
#include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/gui/core/sinxos-gui-refresh.h"
#include "sinxos/gui/core/sinxos-group.h"
#include "sinxos/gui/core/sinxos-display.h"
#include "sinxos/gui/core/sinxos-display-private.h"
#include "sinxos/gui/styles/sinxos-theme.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"
#include "sinxos/assert.h"
#include "sinxos/log/sinxos-log.h"
#include "sinxos/math/math.h"
#include "sinxos/string.h"


#define MY_CLASS &sinxos_obj_class
#define SINXOS_OBJ_DEF_WIDTH    (SINXOS_DPX(100))
#define SINXOS_OBJ_DEF_HEIGHT   (SINXOS_DPX(50))
#define STYLE_TRANSITION_MAX 32


static void sinxos_obj_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_obj_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_obj_draw(sinxos_event_t * e);
static void sinxos_obj_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);
static void draw_scrollbar(sinxos_obj_t * obj, sinxos_layer_t * layer);
static bool scrollbar_init_draw_dsc(sinxos_obj_t * obj, sinxos_draw_rect_dsc_t * dsc);
static bool obj_valid_child(const sinxos_obj_t * parent, const sinxos_obj_t * obj_to_find);
static void update_obj_state(sinxos_obj_t * obj, sinxos_state_t new_state);
#ifdef CONFIG_USE_OBJ_PROPERTY
    static bool sinxos_obj_set_any(sinxos_obj_t *, sinxos_prop_id_t, const sinxos_property_t *);
    static bool sinxos_obj_get_any(const sinxos_obj_t *, sinxos_prop_id_t, sinxos_property_t *);
#endif

/**********************
 *  STATIC VARIABLES
 **********************/
#ifdef CONFIG_USE_OBJ_PROPERTY
static const sinxos_property_ops_t properties[] = {
    {
        .id = SINXOS_PROPERTY_OBJ_PARENT,
        .setter = sinxos_obj_set_parent,
        .getter = sinxos_obj_get_parent,
    },
    {
        .id = SINXOS_PROPERTY_ID_ANY,
        .setter = sinxos_obj_set_any,
        .getter = sinxos_obj_get_any,
    }
};
#endif

const sinxos_obj_class_t sinxos_obj_class = {
    .constructor_cb = sinxos_obj_constructor,
    .destructor_cb = sinxos_obj_destructor,
    .event_cb = sinxos_obj_event,
    .width_def = CONFIG_DPI,
    .height_def = CONFIG_DPI,
    .editable = SINXOS_OBJ_CLASS_EDITABLE_FALSE,
    .group_def = SINXOS_OBJ_CLASS_GROUP_DEF_FALSE,
    .instance_size = (sizeof(sinxos_obj_t)),
    .base_class = NULL,
    .name = "obj",
#ifdef CONFIG_USE_OBJ_PROPERTY
    .prop_index_start = SINXOS_PROPERTY_OBJ_START,
    .prop_index_end = SINXOS_PROPERTY_OBJ_END,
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

sinxos_obj_t * sinxos_obj_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

/*-----------------
 * Attribute set
 *----------------*/

void sinxos_obj_add_flag(sinxos_obj_t * obj, sinxos_obj_flag_t f)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    bool was_on_layout = sinxos_obj_is_layout_positioned(obj);

    /* We must invalidate the area occupied by the object before we hide it as calls to invalidate hidden objects are ignored */
    if(f & SINXOS_OBJ_FLAG_HIDDEN) sinxos_obj_invalidate(obj);

    obj->flags |= f;

    if(f & SINXOS_OBJ_FLAG_HIDDEN) {
        if(sinxos_obj_has_state(obj, SINXOS_STATE_FOCUSED)) {
            sinxos_group_t * group = sinxos_obj_get_group(obj);
            if(group != NULL) {
                sinxos_group_focus_next(group);
                sinxos_obj_t * next_obj = sinxos_group_get_focused(group);
                if(next_obj != NULL) {
                    sinxos_obj_invalidate(next_obj);
                }
            }
        }
    }

    if((was_on_layout != sinxos_obj_is_layout_positioned(obj)) || (f & (SINXOS_OBJ_FLAG_LAYOUT_1 |  SINXOS_OBJ_FLAG_LAYOUT_2))) {
        sinxos_obj_mark_layout_as_dirty(sinxos_obj_get_parent(obj));
        sinxos_obj_mark_layout_as_dirty(obj);
    }

    if(f & SINXOS_OBJ_FLAG_SCROLLABLE) {
        sinxos_area_t hor_area, ver_area;
        sinxos_obj_get_scrollbar_area(obj, &hor_area, &ver_area);
        sinxos_obj_invalidate_area(obj, &hor_area);
        sinxos_obj_invalidate_area(obj, &ver_area);
    }
}

void sinxos_obj_remove_flag(sinxos_obj_t * obj, sinxos_obj_flag_t f)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    bool was_on_layout = sinxos_obj_is_layout_positioned(obj);
    if(f & SINXOS_OBJ_FLAG_SCROLLABLE) {
        sinxos_area_t hor_area, ver_area;
        sinxos_obj_get_scrollbar_area(obj, &hor_area, &ver_area);
        sinxos_obj_invalidate_area(obj, &hor_area);
        sinxos_obj_invalidate_area(obj, &ver_area);
    }

    obj->flags &= (~f);

    if(f & SINXOS_OBJ_FLAG_HIDDEN) {
        sinxos_obj_invalidate(obj);
        if(sinxos_obj_is_layout_positioned(obj)) {
            sinxos_obj_mark_layout_as_dirty(sinxos_obj_get_parent(obj));
            sinxos_obj_mark_layout_as_dirty(obj);
        }
    }

    if((was_on_layout != sinxos_obj_is_layout_positioned(obj)) || (f & (SINXOS_OBJ_FLAG_LAYOUT_1 |  SINXOS_OBJ_FLAG_LAYOUT_2))) {
        sinxos_obj_mark_layout_as_dirty(sinxos_obj_get_parent(obj));
    }

}

void sinxos_obj_update_flag(sinxos_obj_t * obj, sinxos_obj_flag_t f, bool v)
{
    if(v) sinxos_obj_add_flag(obj, f);
    else sinxos_obj_remove_flag(obj, f);
}

void sinxos_obj_add_state(sinxos_obj_t * obj, sinxos_state_t state)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_state_t new_state = obj->state | state;
    if(obj->state != new_state) {

        if(new_state & SINXOS_STATE_DISABLED) {
            sinxos_indev_reset(NULL, obj);
        }

        update_obj_state(obj, new_state);
    }
}

void sinxos_obj_remove_state(sinxos_obj_t * obj, sinxos_state_t state)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_state_t new_state = obj->state & (~state);
    if(obj->state != new_state) {
        update_obj_state(obj, new_state);
    }
}

void sinxos_obj_set_state(sinxos_obj_t * obj, sinxos_state_t state, bool v)
{
    if(v) sinxos_obj_add_state(obj, state);
    else sinxos_obj_remove_state(obj, state);
}

/*=======================
 * Getter functions
 *======================*/

bool sinxos_obj_has_flag(const sinxos_obj_t * obj, sinxos_obj_flag_t f)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    return (obj->flags & f)  == f;
}

bool sinxos_obj_has_flag_any(const sinxos_obj_t * obj, sinxos_obj_flag_t f)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    return !!(obj->flags & f);
}

sinxos_state_t sinxos_obj_get_state(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    return obj->state;
}

bool sinxos_obj_has_state(const sinxos_obj_t * obj, sinxos_state_t state)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    return !!(obj->state & state);
}

sinxos_group_t * sinxos_obj_get_group(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    if(obj->spec_attr) return obj->spec_attr->group_p;
    else return NULL;
}

/*-------------------
 * OTHER FUNCTIONS
 *------------------*/

void sinxos_obj_allocate_spec_attr(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    if(obj->spec_attr == NULL) {
        obj->spec_attr = calloc(1, sizeof(_sinxos_obj_spec_attr_t));
        assert(obj->spec_attr);
        if(obj->spec_attr == NULL) return;

        obj->spec_attr->scroll_dir = SINXOS_DIR_ALL;
        obj->spec_attr->scrollbar_mode = SINXOS_SCROLLBAR_MODE_AUTO;
    }
}

bool sinxos_obj_check_type(const sinxos_obj_t * obj, const sinxos_obj_class_t * class_p)
{
    if(obj == NULL) return false;
    return obj->class_p == class_p;
}

bool sinxos_obj_has_class(const sinxos_obj_t * obj, const sinxos_obj_class_t * class_p)
{
    const sinxos_obj_class_t * obj_class = obj->class_p;
    while(obj_class) {
        if(obj_class == class_p) return true;
        obj_class = obj_class->base_class;
    }

    return false;
}

const sinxos_obj_class_t * sinxos_obj_get_class(const sinxos_obj_t * obj)
{
    return obj->class_p;
}

bool sinxos_obj_is_valid(const sinxos_obj_t * obj)
{
    sinxos_display_t * disp = sinxos_display_get_next(NULL);
    while(disp) {
        uint32_t i;
        for(i = 0; i < disp->screen_cnt; i++) {
            if(disp->screens[i] == obj) return true;
            bool found = obj_valid_child(disp->screens[i], obj);
            if(found) return true;
        }

        disp = sinxos_display_get_next(disp);
    }

    return false;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_obj_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_obj_t * parent = obj->parent;
    if(parent) {
        int32_t sl = sinxos_obj_get_scroll_left(parent);
        int32_t st = sinxos_obj_get_scroll_top(parent);

        obj->coords.y1 = parent->coords.y1 + sinxos_obj_get_style_pad_top(parent, SINXOS_PART_MAIN) - st;
        obj->coords.y2 = obj->coords.y1 - 1;
        obj->coords.x1  = parent->coords.x1 + sinxos_obj_get_style_pad_left(parent, SINXOS_PART_MAIN) - sl;
        obj->coords.x2  = obj->coords.x1 - 1;
    }

    /*Set attributes*/
    obj->flags = SINXOS_OBJ_FLAG_CLICKABLE;
    obj->flags |= SINXOS_OBJ_FLAG_SNAPPABLE;
    if(parent) obj->flags |= SINXOS_OBJ_FLAG_PRESS_LOCK;
    if(parent) obj->flags |= SINXOS_OBJ_FLAG_SCROLL_CHAIN;
    obj->flags |= SINXOS_OBJ_FLAG_CLICK_FOCUSABLE;
    obj->flags |= SINXOS_OBJ_FLAG_SCROLLABLE;
    obj->flags |= SINXOS_OBJ_FLAG_SCROLL_ELASTIC;
    obj->flags |= SINXOS_OBJ_FLAG_SCROLL_MOMENTUM;
    obj->flags |= SINXOS_OBJ_FLAG_SCROLL_WITH_ARROW;
    if(parent) obj->flags |= SINXOS_OBJ_FLAG_GESTURE_BUBBLE;

#ifdef CONFIG_USE_OBJ_ID
    sinxos_obj_assign_id(class_p, obj);
#endif

    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void sinxos_obj_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    _sinxos_event_mark_deleted(obj);

    /*Remove all style*/
    sinxos_obj_enable_style_refresh(false); /*No need to refresh the style because the object will be deleted*/
    sinxos_obj_remove_style_all(obj);
    sinxos_obj_enable_style_refresh(true);

    /*Remove the animations from this object*/
    sinxos_anim_delete(obj, NULL);

    /*Delete from the group*/
    sinxos_group_t * group = sinxos_obj_get_group(obj);
    if(group) sinxos_group_remove_obj(obj);

    if(obj->spec_attr) {
        if(obj->spec_attr->children) {
            free(obj->spec_attr->children);
            obj->spec_attr->children = NULL;
        }

        sinxos_event_remove_all(&obj->spec_attr->event_list);

        free(obj->spec_attr);
        obj->spec_attr = NULL;
    }

#ifdef CONFIG_USE_OBJ_ID
    sinxos_obj_free_id(obj);
#endif
}

static void sinxos_obj_draw(sinxos_event_t * e)
{
    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    if(code == GUI_EVENT_COVER_CHECK) {
        sinxos_cover_check_info_t * info = sinxos_event_get_param(e);
        if(info->res == SINXOS_COVER_RES_MASKED) return;
        if(sinxos_obj_get_style_clip_corner(obj, SINXOS_PART_MAIN)) {
            info->res = SINXOS_COVER_RES_MASKED;
            return;
        }

        /*Most trivial test. Is the mask fully IN the object? If no it surely doesn't cover it*/
        int32_t r = sinxos_obj_get_style_radius(obj, SINXOS_PART_MAIN);
        int32_t w = sinxos_obj_get_style_transform_width(obj, SINXOS_PART_MAIN);
        int32_t h = sinxos_obj_get_style_transform_height(obj, SINXOS_PART_MAIN);
        sinxos_area_t coords;
        sinxos_area_copy(&coords, &obj->coords);
        sinxos_area_increase(&coords, w, h);

        if(_sinxos_area_is_in(info->area, &coords, r) == false) {
            info->res = SINXOS_COVER_RES_NOT_COVER;
            return;
        }

        if(sinxos_obj_get_style_bg_opa(obj, SINXOS_PART_MAIN) < SINXOS_OPA_MAX) {
            info->res = SINXOS_COVER_RES_NOT_COVER;
            return;
        }

        if(sinxos_obj_get_style_opa(obj, SINXOS_PART_MAIN) < SINXOS_OPA_MAX) {
            info->res = SINXOS_COVER_RES_NOT_COVER;
            return;
        }

        if(sinxos_obj_get_style_bg_grad_dir(obj, 0) != SINXOS_GRAD_DIR_NONE) {
            if(sinxos_obj_get_style_bg_grad_opa(obj, 0) < SINXOS_OPA_MAX) {
                info->res = SINXOS_COVER_RES_NOT_COVER;
                return;
            }
            const sinxos_grad_dsc_t * grad_dsc = sinxos_obj_get_style_bg_grad(obj, 0);
            if(grad_dsc) {
                uint32_t i;
                for(i = 0; i < grad_dsc->stops_count; i++) {
                    if(grad_dsc->stops[i].opa < SINXOS_OPA_MAX) {
                        info->res = SINXOS_COVER_RES_NOT_COVER;
                        return;
                    }
                }
            }
        }
        info->res = SINXOS_COVER_RES_COVER;

    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        sinxos_layer_t * layer = sinxos_event_get_layer(e);
        sinxos_draw_rect_dsc_t draw_dsc;
        sinxos_draw_rect_dsc_init(&draw_dsc);

        sinxos_obj_init_draw_rect_dsc(obj, SINXOS_PART_MAIN, &draw_dsc);
        /*If the border is drawn later disable loading its properties*/
        if(sinxos_obj_get_style_border_post(obj, SINXOS_PART_MAIN)) {
            draw_dsc.border_post = 1;
        }

        int32_t w = sinxos_obj_get_style_transform_width(obj, SINXOS_PART_MAIN);
        int32_t h = sinxos_obj_get_style_transform_height(obj, SINXOS_PART_MAIN);
        sinxos_area_t coords;
        sinxos_area_copy(&coords, &obj->coords);
        sinxos_area_increase(&coords, w, h);

        sinxos_draw_rect(layer, &draw_dsc, &coords);
    }
    else if(code == GUI_EVENT_DRAW_POST) {
        sinxos_layer_t * layer = sinxos_event_get_layer(e);
        draw_scrollbar(obj, layer);

        /*If the border is drawn later disable loading other properties*/
        if(sinxos_obj_get_style_border_post(obj, SINXOS_PART_MAIN)) {
            sinxos_draw_rect_dsc_t draw_dsc;
            sinxos_draw_rect_dsc_init(&draw_dsc);
            draw_dsc.bg_opa = SINXOS_OPA_TRANSP;
            draw_dsc.bg_image_opa = SINXOS_OPA_TRANSP;
            draw_dsc.outline_opa = SINXOS_OPA_TRANSP;
            draw_dsc.shadow_opa = SINXOS_OPA_TRANSP;
            sinxos_obj_init_draw_rect_dsc(obj, SINXOS_PART_MAIN, &draw_dsc);

            int32_t w = sinxos_obj_get_style_transform_width(obj, SINXOS_PART_MAIN);
            int32_t h = sinxos_obj_get_style_transform_height(obj, SINXOS_PART_MAIN);
            sinxos_area_t coords;
            sinxos_area_copy(&coords, &obj->coords);
            sinxos_area_increase(&coords, w, h);

            sinxos_draw_rect(layer, &draw_dsc, &coords);
        }
    }
}

static void draw_scrollbar(sinxos_obj_t * obj, sinxos_layer_t * layer)
{

    sinxos_area_t hor_area;
    sinxos_area_t ver_area;
    sinxos_obj_get_scrollbar_area(obj, &hor_area, &ver_area);

    if(sinxos_area_get_size(&hor_area) <= 0 && sinxos_area_get_size(&ver_area) <= 0) return;

    sinxos_draw_rect_dsc_t draw_dsc;
    bool sb_res = scrollbar_init_draw_dsc(obj, &draw_dsc);
    if(sb_res != true) return;

    if(sinxos_area_get_size(&hor_area) > 0) {
        draw_dsc.base.id1 = 0;
        sinxos_draw_rect(layer, &draw_dsc, &hor_area);
    }
    if(sinxos_area_get_size(&ver_area) > 0) {
        draw_dsc.base.id1 = 1;
        sinxos_draw_rect(layer, &draw_dsc, &ver_area);
    }
}

/**
 * Initialize the draw descriptor for the scrollbar
 * @param obj pointer to an object
 * @param dsc the draw descriptor to initialize
 * @return true: the scrollbar is visible; false: the scrollbar is not visible
 */
static bool scrollbar_init_draw_dsc(sinxos_obj_t * obj, sinxos_draw_rect_dsc_t * dsc)
{
    sinxos_draw_rect_dsc_init(dsc);
    dsc->bg_opa = sinxos_obj_get_style_bg_opa(obj, SINXOS_PART_SCROLLBAR);
    if(dsc->bg_opa > SINXOS_OPA_MIN) {
        dsc->bg_color = sinxos_obj_get_style_bg_color(obj, SINXOS_PART_SCROLLBAR);
    }

    dsc->border_opa = sinxos_obj_get_style_border_opa(obj, SINXOS_PART_SCROLLBAR);
    if(dsc->border_opa > SINXOS_OPA_MIN) {
        dsc->border_width = sinxos_obj_get_style_border_width(obj, SINXOS_PART_SCROLLBAR);
        if(dsc->border_width > 0) {
            dsc->border_color = sinxos_obj_get_style_border_color(obj, SINXOS_PART_SCROLLBAR);
        }
        else {
            dsc->border_opa = SINXOS_OPA_TRANSP;
        }
    }

    dsc->shadow_opa = sinxos_obj_get_style_shadow_opa(obj, SINXOS_PART_SCROLLBAR);
    if(dsc->shadow_opa > SINXOS_OPA_MIN) {
        dsc->shadow_width = sinxos_obj_get_style_shadow_width(obj, SINXOS_PART_SCROLLBAR);
        if(dsc->shadow_width > 0) {
            dsc->shadow_spread = sinxos_obj_get_style_shadow_spread(obj, SINXOS_PART_SCROLLBAR);
            dsc->shadow_color = sinxos_obj_get_style_shadow_color(obj, SINXOS_PART_SCROLLBAR);
        }
        else {
            dsc->shadow_opa = SINXOS_OPA_TRANSP;
        }
    }

    sinxos_opa_t opa = sinxos_obj_get_style_opa_recursive(obj, SINXOS_PART_SCROLLBAR);
    if(opa < SINXOS_OPA_MAX) {
        sinxos_opa_t v = SINXOS_OPA_MIX2(dsc->bg_opa, opa);
        dsc->bg_opa = v;
        dsc->border_opa = v;
        dsc->shadow_opa = v;
    }

    if(dsc->bg_opa != SINXOS_OPA_TRANSP || dsc->border_opa != SINXOS_OPA_TRANSP || dsc->shadow_opa != SINXOS_OPA_TRANSP) {
        dsc->radius = sinxos_obj_get_style_radius(obj, SINXOS_PART_SCROLLBAR);
        return true;
    }
    else {
        return false;
    }
}

static void sinxos_obj_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    if(code == GUI_EVENT_PRESSED) {
        sinxos_obj_add_state(obj, SINXOS_STATE_PRESSED);
    }
    else if(code == GUI_EVENT_RELEASED) {
        sinxos_obj_remove_state(obj, SINXOS_STATE_PRESSED);
        void * param = sinxos_event_get_param(e);
        /*Go the checked state if enabled*/
        if(sinxos_indev_get_scroll_obj(param) == NULL && sinxos_obj_has_flag(obj, SINXOS_OBJ_FLAG_CHECKABLE)) {
            if(!(sinxos_obj_get_state(obj) & SINXOS_STATE_CHECKED)) sinxos_obj_add_state(obj, SINXOS_STATE_CHECKED);
            else sinxos_obj_remove_state(obj, SINXOS_STATE_CHECKED);

            bool res = sinxos_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
            if(res != true) return;
        }
    }
    else if(code == GUI_EVENT_PRESS_LOST) {
        sinxos_obj_remove_state(obj, SINXOS_STATE_PRESSED);
    }
    else if(code == GUI_EVENT_STYLE_CHANGED) {
        uint32_t child_cnt = sinxos_obj_get_child_count(obj);
        for(uint32_t i = 0; i < child_cnt; i++) {
            sinxos_obj_t * child = obj->spec_attr->children[i];
            sinxos_obj_mark_layout_as_dirty(child);
        }
    }
    else if(code == GUI_EVENT_KEY) {
        if(sinxos_obj_has_flag(obj, SINXOS_OBJ_FLAG_CHECKABLE)) {
            uint32_t c = sinxos_event_get_key(e);
            if(c == SINXOS_KEY_RIGHT || c == SINXOS_KEY_UP) {
                sinxos_obj_add_state(obj, SINXOS_STATE_CHECKED);
            }
            else if(c == SINXOS_KEY_LEFT || c == SINXOS_KEY_DOWN) {
                sinxos_obj_remove_state(obj, SINXOS_STATE_CHECKED);
            }

            /*With Enter GUI_EVENT_RELEASED will send VALUE_CHANGE event*/
            if(c != SINXOS_KEY_ENTER) {
                bool res = sinxos_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
                if(res != true) return;
            }
        }
        else if(sinxos_obj_has_flag(obj, SINXOS_OBJ_FLAG_SCROLLABLE | SINXOS_OBJ_FLAG_SCROLL_WITH_ARROW) && !sinxos_obj_is_editable(obj)) {
            /*scroll by keypad or encoder*/
            sinxos_anim_enable_t anim_enable = SINXOS_ANIM_OFF;
            int32_t sl = sinxos_obj_get_scroll_left(obj);
            int32_t sr = sinxos_obj_get_scroll_right(obj);
            uint32_t c = sinxos_event_get_key(e);
            if(c == SINXOS_KEY_DOWN) {
                /*use scroll_to_x/y functions to enforce scroll limits*/
                sinxos_obj_scroll_to_y(obj, sinxos_obj_get_scroll_y(obj) + sinxos_obj_get_height(obj) / 4, anim_enable);
            }
            else if(c == SINXOS_KEY_UP) {
                sinxos_obj_scroll_to_y(obj, sinxos_obj_get_scroll_y(obj) - sinxos_obj_get_height(obj) / 4, anim_enable);
            }
            else if(c == SINXOS_KEY_RIGHT) {
                /*If the object can't be scrolled horizontally then scroll it vertically*/
                if(!((sinxos_obj_get_scroll_dir(obj) & SINXOS_DIR_HOR) && (sl > 0 || sr > 0)))
                    sinxos_obj_scroll_to_y(obj, sinxos_obj_get_scroll_y(obj) + sinxos_obj_get_height(obj) / 4, anim_enable);
                else
                    sinxos_obj_scroll_to_x(obj, sinxos_obj_get_scroll_x(obj) + sinxos_obj_get_width(obj) / 4, anim_enable);
            }
            else if(c == SINXOS_KEY_LEFT) {
                /*If the object can't be scrolled horizontally then scroll it vertically*/
                if(!((sinxos_obj_get_scroll_dir(obj) & SINXOS_DIR_HOR) && (sl > 0 || sr > 0)))
                    sinxos_obj_scroll_to_y(obj, sinxos_obj_get_scroll_y(obj) - sinxos_obj_get_height(obj) / 4, anim_enable);
                else
                    sinxos_obj_scroll_to_x(obj, sinxos_obj_get_scroll_x(obj) - sinxos_obj_get_width(obj) / 4, anim_enable);
            }
        }
    }
    else if(code == GUI_EVENT_FOCUSED) {
        if(sinxos_obj_has_flag(obj, SINXOS_OBJ_FLAG_SCROLL_ON_FOCUS)) {
            sinxos_obj_scroll_to_view_recursive(obj, SINXOS_ANIM_ON);
        }

        bool editing = false;
        editing = sinxos_group_get_editing(sinxos_obj_get_group(obj));
        sinxos_state_t state = SINXOS_STATE_FOCUSED;

        /* Use the indev for then indev handler.
         * But if the obj was focused manually it returns NULL so try to
         * use the indev from the event*/
        sinxos_indev_t * indev = sinxos_indev_active();
        if(indev == NULL) indev = sinxos_event_get_indev(e);

        sinxos_indev_type_t indev_type = sinxos_indev_get_type(indev);
        if(indev_type == SINXOS_INDEV_TYPE_KEYPAD || indev_type == SINXOS_INDEV_TYPE_ENCODER) state |= SINXOS_STATE_FOCUS_KEY;
        if(editing) {
            state |= SINXOS_STATE_EDITED;
            sinxos_obj_add_state(obj, state);
        }
        else {
            sinxos_obj_add_state(obj, state);
            sinxos_obj_remove_state(obj, SINXOS_STATE_EDITED);
        }
    }
    else if(code == GUI_EVENT_SCROLL_BEGIN) {
        sinxos_obj_add_state(obj, SINXOS_STATE_SCROLLED);
    }
    else if(code == GUI_EVENT_SCROLL_END) {
        sinxos_obj_remove_state(obj, SINXOS_STATE_SCROLLED);
        if(sinxos_obj_get_scrollbar_mode(obj) == SINXOS_SCROLLBAR_MODE_ACTIVE) {
            sinxos_area_t hor_area, ver_area;
            sinxos_obj_get_scrollbar_area(obj, &hor_area, &ver_area);
            sinxos_obj_invalidate_area(obj, &hor_area);
            sinxos_obj_invalidate_area(obj, &ver_area);
        }
    }
    else if(code == GUI_EVENT_DEFOCUSED) {
        sinxos_obj_remove_state(obj, SINXOS_STATE_FOCUSED | SINXOS_STATE_EDITED | SINXOS_STATE_FOCUS_KEY);
    }
    else if(code == GUI_EVENT_SIZE_CHANGED) {
        int32_t align = sinxos_obj_get_style_align(obj, SINXOS_PART_MAIN);
        uint16_t layout = sinxos_obj_get_style_layout(obj, SINXOS_PART_MAIN);
        if(layout || align) {
            sinxos_obj_mark_layout_as_dirty(obj);
        }

        uint32_t i;
        uint32_t child_cnt = sinxos_obj_get_child_count(obj);
        for(i = 0; i < child_cnt; i++) {
            sinxos_obj_t * child = obj->spec_attr->children[i];
            sinxos_obj_mark_layout_as_dirty(child);
        }
    }
    else if(code == GUI_EVENT_CHILD_CHANGED) {
        int32_t w = sinxos_obj_get_style_width(obj, SINXOS_PART_MAIN);
        int32_t h = sinxos_obj_get_style_height(obj, SINXOS_PART_MAIN);
        int32_t align = sinxos_obj_get_style_align(obj, SINXOS_PART_MAIN);
        uint16_t layout = sinxos_obj_get_style_layout(obj, SINXOS_PART_MAIN);
        if(layout || align || w == SINXOS_SIZE_CONTENT || h == SINXOS_SIZE_CONTENT) {
            sinxos_obj_mark_layout_as_dirty(obj);
        }
    }
    else if(code == GUI_EVENT_CHILD_DELETED) {
        obj->readjust_scroll_after_layout = 1;
        sinxos_obj_mark_layout_as_dirty(obj);
    }
    else if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {
        int32_t d = sinxos_obj_calculate_ext_draw_size(obj, SINXOS_PART_MAIN);
        sinxos_event_set_ext_draw_size(e, d);
    }
    else if(code == GUI_EVENT_DRAW_MAIN || code == GUI_EVENT_DRAW_POST || code == GUI_EVENT_COVER_CHECK) {
        sinxos_obj_draw(e);
    }
    else if(code == GUI_EVENT_INDEV_RESET) {
        sinxos_obj_remove_state(obj, SINXOS_STATE_PRESSED);
        sinxos_obj_remove_state(obj, SINXOS_STATE_SCROLLED);
    }
}

/**
 * Set the state (fully overwrite) of an object.
 * If specified in the styles, transition animations will be started from the previous state to the current.
 * @param obj       pointer to an object
 * @param state     the new state
 */
static void update_obj_state(sinxos_obj_t * obj, sinxos_state_t new_state)
{
    if(obj->state == new_state) return;

    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_state_t prev_state = obj->state;

    _sinxos_style_state_cmp_t cmp_res = _sinxos_obj_style_state_compare(obj, prev_state, new_state);
    /*If there is no difference in styles there is nothing else to do*/
    if(cmp_res == _SINXOS_STYLE_STATE_CMP_SAME) {
        obj->state = new_state;
        return;
    }

    /*Invalidate the object in their current state*/
    sinxos_obj_invalidate(obj);

    obj->state = new_state;

    sinxos_obj_style_transition_dsc_t * ts = calloc(1, sizeof(sinxos_obj_style_transition_dsc_t) * STYLE_TRANSITION_MAX);
    uint32_t tsi = 0;
    uint32_t i;
    for(i = 0; i < obj->style_cnt && tsi < STYLE_TRANSITION_MAX; i++) {
        sinxos_obj_style_t * obj_style = &obj->styles[i];
        sinxos_state_t state_act = sinxos_obj_style_get_selector_state(obj->styles[i].selector);
        sinxos_part_t part_act = sinxos_obj_style_get_selector_part(obj->styles[i].selector);
        if(state_act & (~new_state)) continue; /*Skip unrelated styles*/
        if(obj_style->is_trans) continue;

        sinxos_style_value_t v;
        if(sinxos_style_get_prop_inlined(obj_style->style, SINXOS_STYLE_TRANSITION, &v) != SINXOS_STYLE_RES_FOUND) continue;
        const sinxos_style_transition_dsc_t * tr = v.ptr;

        /*Add the props to the set if not added yet or added but with smaller weight*/
        uint32_t j;
        for(j = 0; tr->props[j] != 0 && tsi < STYLE_TRANSITION_MAX; j++) {
            uint32_t t;
            for(t = 0; t < tsi; t++) {
                sinxos_style_selector_t selector = ts[t].selector;
                sinxos_state_t state_ts = sinxos_obj_style_get_selector_state(selector);
                sinxos_part_t part_ts = sinxos_obj_style_get_selector_part(selector);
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
        sinxos_part_t part_act = sinxos_obj_style_get_selector_part(ts[i].selector);
        _sinxos_obj_style_create_transition(obj, part_act, prev_state, new_state, &ts[i]);
    }

    free(ts);

    if(cmp_res == _SINXOS_STYLE_STATE_CMP_DIFF_REDRAW) {
        /*Invalidation is not enough, e.g. layer type needs to be updated too*/
        sinxos_obj_refresh_style(obj, SINXOS_PART_ANY, SINXOS_STYLE_PROP_ANY);
    }
    else if(cmp_res == _SINXOS_STYLE_STATE_CMP_DIFF_LAYOUT) {
        sinxos_obj_refresh_style(obj, SINXOS_PART_ANY, SINXOS_STYLE_PROP_ANY);
    }
    else if(cmp_res == _SINXOS_STYLE_STATE_CMP_DIFF_DRAW_PAD) {
        sinxos_obj_invalidate(obj);
        sinxos_obj_refresh_ext_draw_size(obj);
    }
}

static bool obj_valid_child(const sinxos_obj_t * parent, const sinxos_obj_t * obj_to_find)
{
    /*Check all children of `parent`*/
    uint32_t child_cnt = 0;
    if(parent->spec_attr) child_cnt = parent->spec_attr->child_cnt;
    uint32_t i;
    for(i = 0; i < child_cnt; i++) {
        sinxos_obj_t * child = parent->spec_attr->children[i];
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
static bool sinxos_obj_set_any(sinxos_obj_t * obj, sinxos_prop_id_t id, const sinxos_property_t * prop)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    if(id >= SINXOS_PROPERTY_OBJ_FLAG_START && id <= SINXOS_PROPERTY_OBJ_FLAG_END) {
        sinxos_obj_flag_t flag = 1L << (id - SINXOS_PROPERTY_OBJ_FLAG_START);
        if(prop->num) sinxos_obj_add_flag(obj, flag);
        else sinxos_obj_remove_flag(obj, flag);
        return true;
    }
    else if(id >= SINXOS_PROPERTY_OBJ_STATE_START && id <= SINXOS_PROPERTY_OBJ_STATE_END) {
        sinxos_state_t state = 1L << (id - SINXOS_PROPERTY_OBJ_STATE_START);
        if(id == SINXOS_PROPERTY_OBJ_STATE_ANY) {
            state = SINXOS_STATE_ANY;
        }

        if(prop->num) sinxos_obj_add_state(obj, state);
        else sinxos_obj_remove_state(obj, state);
        return true;
    }
    else {
        return false;
    }
}

static bool sinxos_obj_get_any(const sinxos_obj_t * obj, sinxos_prop_id_t id, sinxos_property_t * prop)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    if(id >= SINXOS_PROPERTY_OBJ_FLAG_START && id <= SINXOS_PROPERTY_OBJ_FLAG_END) {
        sinxos_obj_flag_t flag = 1L << (id - SINXOS_PROPERTY_OBJ_FLAG_START);
        prop->id = id;
        prop->num = obj->flags & flag;
        return true;
    }
    else if(id >= SINXOS_PROPERTY_OBJ_STATE_START && id <= SINXOS_PROPERTY_OBJ_STATE_END) {
        prop->id = id;
        if(id == SINXOS_PROPERTY_OBJ_STATE_ANY) {
            prop->num = obj->state;
        }
        else {
            sinxos_obj_flag_t flag = 1L << (id - SINXOS_PROPERTY_OBJ_STATE_START);
            prop->num = obj->state & flag;
        }
        return true;
    }
    else {
        return false;
    }
}
#endif
