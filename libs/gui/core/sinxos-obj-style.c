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


#include "sinxos/string.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/sinxos-display.h"
#include "sinxos/gui/core/sinxos-display-private.h"
#include "sinxos/gui/core/misc/sinxos-color.h"
#include "sinxos/gui/sinxos-gui-global.h"
#include "sinxos/gui/core/misc/sinxos-style.h"

/*********************
 *      DEFINES
 *********************/
#define MY_CLASS &sinxos_obj_class
#define style_refr SINXOS_GLOBAL_DEFAULT()->style_refresh
#define style_trans_ll_p &(SINXOS_GLOBAL_DEFAULT()->style_trans_ll)
#define _style_custom_prop_flag_lookup_table SINXOS_GLOBAL_DEFAULT()->style_custom_prop_flag_lookup_table
#define STYLE_PROP_SHIFTED(prop) ((uint32_t)1 << ((prop) >> 3))

/**********************
 *      TYPEDEFS
 **********************/

typedef struct {
    sinxos_obj_t * obj;
    sinxos_style_prop_t prop;
    sinxos_style_selector_t selector;
    sinxos_style_value_t start_value;
    sinxos_style_value_t end_value;
} trans_t;

typedef enum {
    CACHE_ZERO = 0,
    CACHE_TRUE = 1,
    CACHE_UNSET = 2,
    CACHE_255 = 3,
    CACHE_NEED_CHECK = 4,
} cache_t;

/**********************
 *  GLOBAL PROTOTYPES
 **********************/

/**********************
 *  STATIC PROTOTYPES
 **********************/
static sinxos_style_t * get_local_style(sinxos_obj_t * obj, sinxos_style_selector_t selector);
static sinxos_obj_style_t * get_trans_style(sinxos_obj_t * obj, uint32_t part);
static sinxos_style_res_t get_prop_core(const sinxos_obj_t * obj, sinxos_style_selector_t selector, sinxos_style_prop_t prop,
                                    sinxos_style_value_t * v);
static void report_style_change_core(void * style, sinxos_obj_t * obj);
static void refresh_children_style(sinxos_obj_t * obj);
static bool trans_delete(sinxos_obj_t * obj, sinxos_part_t part, sinxos_style_prop_t prop, trans_t * tr_limit);
static void trans_anim_cb(void * _tr, int32_t v);
static void trans_anim_start_cb(sinxos_anim_t * a);
static void trans_anim_completed_cb(sinxos_anim_t * a);
static sinxos_layer_type_t calculate_layer_type(sinxos_obj_t * obj);
static void full_cache_refresh(sinxos_obj_t * obj, sinxos_part_t part);
static void fade_anim_cb(void * obj, int32_t v);
static void fade_in_anim_completed(sinxos_anim_t * a);
static bool style_has_flag(const sinxos_style_t * style, uint32_t flag);
static sinxos_style_res_t get_selector_style_prop(const sinxos_obj_t * obj, sinxos_style_selector_t selector, sinxos_style_prop_t prop,
                                              sinxos_style_value_t * value_act);

/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

void _sinxos_obj_style_init(void)
{
    sinxos_ll_init(style_trans_ll_p, sizeof(trans_t));
}

void _sinxos_obj_style_deinit(void)
{
    sinxos_ll_clear(style_trans_ll_p);
    if(_style_custom_prop_flag_lookup_table != NULL) {
        free(_style_custom_prop_flag_lookup_table);
        _style_custom_prop_flag_lookup_table = NULL;
    }
}

void sinxos_obj_add_style(sinxos_obj_t * obj, const sinxos_style_t * style, sinxos_style_selector_t selector)
{
    assert(obj->style_cnt < 63);

    trans_delete(obj, selector, SINXOS_STYLE_PROP_ANY, NULL);

    sinxos_part_t part = sinxos_obj_style_get_selector_part(selector);

    if(style && part == SINXOS_PART_MAIN && style_has_flag(style, SINXOS_STYLE_PROP_FLAG_TRANSFORM)) {
        sinxos_obj_invalidate(obj);
    }

    /*Try removing the style first to be sure it won't be added twice*/
    sinxos_obj_remove_style(obj, style, selector);

    uint32_t i;
    /*Go after the transition and local styles*/
    for(i = 0; i < obj->style_cnt; i++) {
        if(obj->styles[i].is_trans) continue;
        if(obj->styles[i].is_local) continue;
        break;
    }

    /*Now `i` is at the first normal style. Insert the new style before this*/

    /*Allocate space for the new style and shift the rest of the style to the end*/
    obj->style_cnt++;
    assert(obj->style_cnt != 0);
    obj->styles = realloc(obj->styles, obj->style_cnt * sizeof(sinxos_obj_style_t));
    assert(obj->styles);

    uint32_t j;
    for(j = obj->style_cnt - 1; j > i ; j--) {
        obj->styles[j] = obj->styles[j - 1];
    }

    memset(&obj->styles[i], 0, sizeof(sinxos_obj_style_t));
    obj->styles[i].style = style;
    obj->styles[i].selector = selector;

#ifdef CONFIG_USE_OBJ_STYLE_CACHE
    uint32_t * prop_is_set = part == SINXOS_PART_MAIN ? &obj->style_main_prop_is_set : &obj->style_other_prop_is_set;
    if(sinxos_style_is_const(style)) {
        sinxos_style_const_prop_t * props = style->values_and_props;
        for(i = 0; props[i].prop_ptr; i++) {
            (*prop_is_set) |= STYLE_PROP_SHIFTED(*props[i].prop_ptr);
        }
    }
    else {
        sinxos_style_prop_t * props = (sinxos_style_prop_t *)style->values_and_props + style->prop_cnt * sizeof(sinxos_style_value_t);
        for(i = 0; i < style->prop_cnt; i++) {
            (*prop_is_set) |= STYLE_PROP_SHIFTED(props[i]);
        }
    }
#endif

    sinxos_obj_refresh_style(obj, selector, SINXOS_STYLE_PROP_ANY);
}

bool sinxos_obj_replace_style(sinxos_obj_t * obj, const sinxos_style_t * old_style, const sinxos_style_t * new_style,
                          sinxos_style_selector_t selector)
{
    sinxos_state_t state = sinxos_obj_style_get_selector_state(selector);
    sinxos_part_t part = sinxos_obj_style_get_selector_part(selector);

    /*All objects must exist*/
    if(!obj || !old_style || !new_style || (old_style == new_style)) {
        return false;
    }

    /*Similar to sinxos_obj_add_style, delete transition*/
    trans_delete(obj, selector, SINXOS_STYLE_PROP_ANY, NULL);

    bool replaced = false;
    uint32_t i;
    for(i = 0; i < obj->style_cnt; i++) {
        sinxos_state_t state_act = sinxos_obj_style_get_selector_state(obj->styles[i].selector);
        sinxos_part_t part_act = sinxos_obj_style_get_selector_part(obj->styles[i].selector);

        /*Skip local styles and transitions*/
        if(obj->styles[i].is_local || obj->styles[i].is_trans) {
            continue;
        }

        /*Skip non-matching styles*/
        if((state != SINXOS_STATE_ANY && state_act != state) ||
           (part != SINXOS_PART_ANY && part_act != part) ||
           (old_style != obj->styles[i].style)) {
            continue;
        }

        memset(&obj->styles[i], 0, sizeof(sinxos_obj_style_t));
        obj->styles[i].style = new_style;
        obj->styles[i].selector = selector;

        replaced = true;
        /*Don't break and continue replacing other occurrences*/
    }
    if(replaced) {
        full_cache_refresh(obj, part);
        sinxos_obj_refresh_style(obj, part, SINXOS_STYLE_PROP_ANY);
    }
    return replaced;
}

void sinxos_obj_remove_style(sinxos_obj_t * obj, const sinxos_style_t * style, sinxos_style_selector_t selector)
{
    sinxos_state_t state = sinxos_obj_style_get_selector_state(selector);
    sinxos_part_t part = sinxos_obj_style_get_selector_part(selector);
    sinxos_style_prop_t prop = SINXOS_STYLE_PROP_ANY;
    if(style && style->prop_cnt == 0) prop = SINXOS_STYLE_PROP_INV;

    if(style && part == SINXOS_PART_MAIN && style_has_flag(style, SINXOS_STYLE_PROP_FLAG_TRANSFORM)) {
        sinxos_obj_invalidate(obj);
    }

    uint32_t i = 0;
    bool deleted = false;
    while(i <  obj->style_cnt) {
        sinxos_state_t state_act = sinxos_obj_style_get_selector_state(obj->styles[i].selector);
        sinxos_part_t part_act = sinxos_obj_style_get_selector_part(obj->styles[i].selector);
        if((state != SINXOS_STATE_ANY && state_act != state) ||
           (part != SINXOS_PART_ANY && part_act != part) ||
           (style != NULL && style != obj->styles[i].style)) {
            i++;
            continue;
        }

        if(obj->styles[i].is_trans) {
            trans_delete(obj, part, SINXOS_STYLE_PROP_ANY, NULL);
        }

        if(obj->styles[i].is_local || obj->styles[i].is_trans) {
            if(obj->styles[i].style) sinxos_style_reset((sinxos_style_t *)obj->styles[i].style);
            free((sinxos_style_t *)obj->styles[i].style);
            obj->styles[i].style = NULL;
        }

        /*Shift the styles after `i` by one*/
        uint32_t j;
        for(j = i; j < (uint32_t)obj->style_cnt - 1 ; j++) {
            obj->styles[j] = obj->styles[j + 1];
        }

        obj->style_cnt--;
        obj->styles = realloc(obj->styles, obj->style_cnt * sizeof(sinxos_obj_style_t));

        deleted = true;
        /*The style from the current `i` index is removed, so `i` points to the next style.
         *Therefore it doesn't needs to be incremented*/
    }

    if(deleted && prop != SINXOS_STYLE_PROP_INV) {
        full_cache_refresh(obj, part);
        sinxos_obj_refresh_style(obj, part, prop);
    }
}

void sinxos_obj_remove_style_all(sinxos_obj_t * obj)
{
    sinxos_obj_remove_style(obj, NULL, SINXOS_PART_ANY | SINXOS_STATE_ANY);
}

void sinxos_obj_report_style_change(sinxos_style_t * style)
{
    if(!style_refr) return;
    sinxos_display_t * d = sinxos_display_get_next(NULL);

    while(d) {
        uint32_t i;
        for(i = 0; i < d->screen_cnt; i++) {
            report_style_change_core(style, d->screens[i]);
        }
        d = sinxos_display_get_next(d);
    }
}

void sinxos_obj_refresh_style(sinxos_obj_t * obj, sinxos_style_selector_t selector, sinxos_style_prop_t prop)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    if(!style_refr) return;

    sinxos_obj_invalidate(obj);

    sinxos_part_t part = sinxos_obj_style_get_selector_part(selector);

    bool is_layout_refr = sinxos_style_prop_has_flag(prop, SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE);
    bool is_ext_draw = sinxos_style_prop_has_flag(prop, SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE);
    bool is_inheritable = sinxos_style_prop_has_flag(prop, SINXOS_STYLE_PROP_FLAG_INHERITABLE);
    bool is_layer_refr = sinxos_style_prop_has_flag(prop, SINXOS_STYLE_PROP_FLAG_LAYER_UPDATE);

    if(is_layout_refr) {
        if(part == SINXOS_PART_ANY ||
           part == SINXOS_PART_MAIN ||
           sinxos_obj_get_style_height(obj, 0) == SINXOS_SIZE_CONTENT ||
           sinxos_obj_get_style_width(obj, 0) == SINXOS_SIZE_CONTENT) {
            sinxos_obj_send_event(obj, GUI_EVENT_STYLE_CHANGED, NULL);
            sinxos_obj_mark_layout_as_dirty(obj);
        }
    }
    if((part == SINXOS_PART_ANY || part == SINXOS_PART_MAIN) && (prop == SINXOS_STYLE_PROP_ANY || is_layout_refr)) {
        sinxos_obj_t * parent = sinxos_obj_get_parent(obj);
        if(parent) sinxos_obj_mark_layout_as_dirty(parent);
    }

    /*Cache the layer type*/
    if((part == SINXOS_PART_ANY || part == SINXOS_PART_MAIN) && is_layer_refr) {
        sinxos_layer_type_t layer_type = calculate_layer_type(obj);
        if(obj->spec_attr) obj->spec_attr->layer_type = layer_type;
        else if(layer_type != SINXOS_LAYER_TYPE_NONE) {
            sinxos_obj_allocate_spec_attr(obj);
            obj->spec_attr->layer_type = layer_type;
        }
    }

    if(prop == SINXOS_STYLE_PROP_ANY || is_ext_draw) {
        sinxos_obj_refresh_ext_draw_size(obj);
    }
    sinxos_obj_invalidate(obj);

    if(prop == SINXOS_STYLE_PROP_ANY || (is_inheritable && (is_ext_draw || is_layout_refr))) {
        if(part != SINXOS_PART_SCROLLBAR) {
            refresh_children_style(obj);
        }
    }
}

void sinxos_obj_enable_style_refresh(bool en)
{
    style_refr = en;
}

static inline sinxos_style_value_t sinxos_style_prop_get_default_inlined(sinxos_style_prop_t prop)
{
    const sinxos_color_t black = SINXOS_COLOR_MAKE(0x00, 0x00, 0x00);
    const sinxos_color_t white = SINXOS_COLOR_MAKE(0xff, 0xff, 0xff);
    switch(prop) {
        case SINXOS_STYLE_TRANSFORM_SCALE_X:
        case SINXOS_STYLE_TRANSFORM_SCALE_Y:
            return (sinxos_style_value_t) {
                .num = SINXOS_SCALE_NONE
            };
        case SINXOS_STYLE_BG_COLOR:
            return (sinxos_style_value_t) {
                .color = black
            };
        case SINXOS_STYLE_BG_GRAD_COLOR:
        case SINXOS_STYLE_BORDER_COLOR:
        case SINXOS_STYLE_SHADOW_COLOR:
        case SINXOS_STYLE_OUTLINE_COLOR:
        case SINXOS_STYLE_ARC_COLOR:
        case SINXOS_STYLE_LINE_COLOR:
        case SINXOS_STYLE_TEXT_COLOR:
        case SINXOS_STYLE_IMAGE_RECOLOR:
            return (sinxos_style_value_t) {
                .color = white
            };
        case SINXOS_STYLE_OPA:
        case SINXOS_STYLE_OPA_LAYERED:
        case SINXOS_STYLE_BORDER_OPA:
        case SINXOS_STYLE_TEXT_OPA:
        case SINXOS_STYLE_IMAGE_OPA:
        case SINXOS_STYLE_BG_GRAD_OPA:
        case SINXOS_STYLE_BG_MAIN_OPA:
        case SINXOS_STYLE_BG_IMAGE_OPA:
        case SINXOS_STYLE_OUTLINE_OPA:
        case SINXOS_STYLE_SHADOW_OPA:
        case SINXOS_STYLE_LINE_OPA:
        case SINXOS_STYLE_ARC_OPA:
            return (sinxos_style_value_t) {
                .num = SINXOS_OPA_COVER
            };
        case SINXOS_STYLE_BG_GRAD_STOP:
            return (sinxos_style_value_t) {
                .num = 255
            };
        case SINXOS_STYLE_BORDER_SIDE:
            return (sinxos_style_value_t) {
                .num = SINXOS_BORDER_SIDE_FULL
            };
        case SINXOS_STYLE_TEXT_FONT:
            return (sinxos_style_value_t) {
                .ptr = CONFIG_FONT_DEFAULT
            };
        case SINXOS_STYLE_MAX_WIDTH:
        case SINXOS_STYLE_MAX_HEIGHT:
            return (sinxos_style_value_t) {
                .num = SINXOS_COORD_MAX
            };
        default:
            return (sinxos_style_value_t) {
                .ptr = 0
            };
    }
}

sinxos_style_value_t sinxos_obj_get_style_prop(const sinxos_obj_t * obj, sinxos_part_t part, sinxos_style_prop_t prop)
{
    assert(obj);

    sinxos_style_selector_t selector = part | obj->state;
    sinxos_style_value_t value_act = { .ptr = NULL };
    sinxos_style_res_t found;

    found = get_selector_style_prop(obj, selector, prop, &value_act);
    if(found == SINXOS_STYLE_RES_FOUND) return value_act;

    return sinxos_style_prop_get_default_inlined(prop);
}

bool sinxos_obj_has_style_prop(const sinxos_obj_t * obj, sinxos_style_selector_t selector, sinxos_style_prop_t prop)
{
    assert(obj);

    sinxos_style_value_t value_act = { .ptr = NULL };
    sinxos_style_res_t found;

    found = get_selector_style_prop(obj, selector, prop, &value_act);
    if(found == SINXOS_STYLE_RES_FOUND) return true;

    return false;
}

void sinxos_obj_set_local_style_prop(sinxos_obj_t * obj, sinxos_style_prop_t prop, sinxos_style_value_t value, sinxos_style_selector_t selector)
{
    sinxos_style_t * style = get_local_style(obj, selector);
    if(selector == SINXOS_PART_MAIN && sinxos_style_prop_has_flag(prop, SINXOS_STYLE_PROP_FLAG_TRANSFORM)) {
        sinxos_obj_invalidate(obj);
    }

    sinxos_style_set_prop(style, prop, value);

#ifdef CONFIG_USE_OBJ_STYLE_CACHE
    uint32_t prop_shifted = STYLE_PROP_SHIFTED(prop);
    if(sinxos_obj_style_get_selector_part(selector) == SINXOS_PART_MAIN) {
        obj->style_main_prop_is_set |= prop_shifted;
    }
    else {
        obj->style_other_prop_is_set |= prop_shifted;
    }
#endif

    sinxos_obj_refresh_style(obj, selector, prop);
}

sinxos_style_res_t sinxos_obj_get_local_style_prop(sinxos_obj_t * obj, sinxos_style_prop_t prop, sinxos_style_value_t * value, sinxos_style_selector_t selector)
{
    uint32_t i;
    for(i = 0; i < obj->style_cnt; i++) {
        if(obj->styles[i].is_local &&
           obj->styles[i].selector == selector) {
            return sinxos_style_get_prop(obj->styles[i].style, prop, value);
        }
    }

    return SINXOS_STYLE_RES_NOT_FOUND;
}

bool sinxos_obj_remove_local_style_prop(sinxos_obj_t * obj, sinxos_style_prop_t prop, sinxos_style_selector_t selector)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    uint32_t i;
    /*Find the style*/
    for(i = 0; i < obj->style_cnt; i++) {
        if(obj->styles[i].is_local &&
           obj->styles[i].selector == selector) {
            break;
        }
    }

    /*The style is not found*/
    if(i == obj->style_cnt) return false;

    bool res = sinxos_style_remove_prop((sinxos_style_t *)obj->styles[i].style, prop);
    if(res == true) {
        full_cache_refresh(obj, sinxos_obj_style_get_selector_part(selector));
        sinxos_obj_refresh_style(obj, selector, prop);
    }

    return res;
}

void _sinxos_obj_style_create_transition(sinxos_obj_t * obj, sinxos_part_t part, sinxos_state_t prev_state, sinxos_state_t new_state,
                                     const sinxos_obj_style_transition_dsc_t * tr_dsc)
{
    trans_t * tr;

    /*Get the previous and current values*/
    obj->skip_trans = 1;
    obj->state = prev_state;
    sinxos_style_value_t v1 = sinxos_obj_get_style_prop(obj, part, tr_dsc->prop);
    obj->state = new_state;
    sinxos_style_value_t v2 = sinxos_obj_get_style_prop(obj, part, tr_dsc->prop);
    obj->skip_trans = 0;

    if(v1.ptr == v2.ptr && v1.num == v2.num && sinxos_color_eq(v1.color, v2.color))  return;
    obj->state = prev_state;
    v1 = sinxos_obj_get_style_prop(obj, part, tr_dsc->prop);
    obj->state = new_state;

    sinxos_obj_style_t * style_trans = get_trans_style(obj, part);
    sinxos_style_set_prop((sinxos_style_t *)style_trans->style, tr_dsc->prop, v1);  /*Be sure `trans_style` has a valid value*/

    if(tr_dsc->prop == SINXOS_STYLE_RADIUS) {
        if(v1.num == SINXOS_RADIUS_CIRCLE || v2.num == SINXOS_RADIUS_CIRCLE) {
            int32_t whalf = sinxos_obj_get_width(obj) / 2;
            int32_t hhalf = sinxos_obj_get_height(obj) / 2;
            if(v1.num == SINXOS_RADIUS_CIRCLE) v1.num = MIN2(whalf + 1, hhalf + 1);
            if(v2.num == SINXOS_RADIUS_CIRCLE) v2.num = MIN2(whalf + 1, hhalf + 1);
        }
    }

    tr = sinxos_ll_ins_head(style_trans_ll_p);
    assert(tr);
    if(tr == NULL) return;
    tr->start_value = v1;
    tr->end_value = v2;
    tr->obj = obj;
    tr->prop = tr_dsc->prop;
    tr->selector = part;

    sinxos_anim_t a;
    sinxos_anim_init(&a);
    sinxos_anim_set_var(&a, tr);
    sinxos_anim_set_exec_cb(&a, trans_anim_cb);
    sinxos_anim_set_start_cb(&a, trans_anim_start_cb);
    sinxos_anim_set_completed_cb(&a, trans_anim_completed_cb);
    sinxos_anim_set_values(&a, 0x00, 0xFF);
    sinxos_anim_set_duration(&a, tr_dsc->time);
    sinxos_anim_set_delay(&a, tr_dsc->delay);
    sinxos_anim_set_path_cb(&a, tr_dsc->path_cb);
    sinxos_anim_set_early_apply(&a, false);
    sinxos_anim_set_user_data(&a, tr_dsc->user_data);
    sinxos_anim_start(&a);
}

sinxos_style_value_t _sinxos_obj_style_apply_color_filter(const sinxos_obj_t * obj, uint32_t part, sinxos_style_value_t v)
{
    if(obj == NULL) return v;
    const sinxos_color_filter_dsc_t * f = sinxos_obj_get_style_color_filter_dsc(obj, part);
    if(f && f->filter_cb) {
        sinxos_opa_t f_opa = sinxos_obj_get_style_color_filter_opa(obj, part);
        if(f_opa != 0) v.color = f->filter_cb(f, v.color, f_opa);
    }
    return v;
}

_sinxos_style_state_cmp_t _sinxos_obj_style_state_compare(sinxos_obj_t * obj, sinxos_state_t state1, sinxos_state_t state2)
{
    _sinxos_style_state_cmp_t res = _SINXOS_STYLE_STATE_CMP_SAME;

    /*Are there any new styles for the new state?*/
    uint32_t i;
    for(i = 0; i < obj->style_cnt; i++) {
        if(obj->styles[i].is_trans) continue;

        sinxos_state_t state_act = sinxos_obj_style_get_selector_state(obj->styles[i].selector);
        /*The style is valid for a state but not the other*/
        bool valid1 = state_act & (~state1) ? false : true;
        bool valid2 = state_act & (~state2) ? false : true;
        if(valid1 != valid2) {
            const sinxos_style_t * style = obj->styles[i].style;
            sinxos_style_value_t v;
            /*If there is layout difference on the main part, return immediately. There is no more serious difference*/
            bool layout_diff = false;
            if(sinxos_style_get_prop(style, SINXOS_STYLE_PAD_TOP, &v))layout_diff = true;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_PAD_BOTTOM, &v)) layout_diff = true;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_PAD_LEFT, &v)) layout_diff = true;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_PAD_RIGHT, &v)) layout_diff = true;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_PAD_COLUMN, &v)) layout_diff = true;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_PAD_ROW, &v)) layout_diff = true;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_LAYOUT, &v)) layout_diff = true;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_TRANSLATE_X, &v)) layout_diff = true;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_TRANSLATE_Y, &v)) layout_diff = true;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_WIDTH, &v)) layout_diff = true;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_HEIGHT, &v)) layout_diff = true;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_MIN_WIDTH, &v)) layout_diff = true;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_MAX_WIDTH, &v)) layout_diff = true;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_MIN_HEIGHT, &v)) layout_diff = true;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_MAX_HEIGHT, &v)) layout_diff = true;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_BORDER_WIDTH, &v)) layout_diff = true;

            if(layout_diff) {
                return _SINXOS_STYLE_STATE_CMP_DIFF_LAYOUT;
            }

            /*Check for draw pad changes*/
            if(sinxos_style_get_prop(style, SINXOS_STYLE_TRANSFORM_WIDTH, &v)) res = _SINXOS_STYLE_STATE_CMP_DIFF_DRAW_PAD;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_TRANSFORM_HEIGHT, &v)) res = _SINXOS_STYLE_STATE_CMP_DIFF_DRAW_PAD;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_TRANSFORM_ROTATION, &v)) res = _SINXOS_STYLE_STATE_CMP_DIFF_DRAW_PAD;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_TRANSFORM_SCALE_X, &v)) res = _SINXOS_STYLE_STATE_CMP_DIFF_DRAW_PAD;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_TRANSFORM_SCALE_Y, &v)) res = _SINXOS_STYLE_STATE_CMP_DIFF_DRAW_PAD;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_OUTLINE_OPA, &v)) res = _SINXOS_STYLE_STATE_CMP_DIFF_DRAW_PAD;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_OUTLINE_PAD, &v)) res = _SINXOS_STYLE_STATE_CMP_DIFF_DRAW_PAD;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_OUTLINE_WIDTH, &v)) res = _SINXOS_STYLE_STATE_CMP_DIFF_DRAW_PAD;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_SHADOW_WIDTH, &v)) res = _SINXOS_STYLE_STATE_CMP_DIFF_DRAW_PAD;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_SHADOW_OPA, &v)) res = _SINXOS_STYLE_STATE_CMP_DIFF_DRAW_PAD;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_SHADOW_OFFSET_X, &v)) res = _SINXOS_STYLE_STATE_CMP_DIFF_DRAW_PAD;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_SHADOW_OFFSET_Y, &v)) res = _SINXOS_STYLE_STATE_CMP_DIFF_DRAW_PAD;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_SHADOW_SPREAD, &v)) res = _SINXOS_STYLE_STATE_CMP_DIFF_DRAW_PAD;
            else if(sinxos_style_get_prop(style, SINXOS_STYLE_LINE_WIDTH, &v)) res = _SINXOS_STYLE_STATE_CMP_DIFF_DRAW_PAD;
            else if(res == _SINXOS_STYLE_STATE_CMP_SAME) res = _SINXOS_STYLE_STATE_CMP_DIFF_REDRAW;
        }
    }

    return res;
}

void sinxos_obj_fade_in(sinxos_obj_t * obj, uint32_t time, uint32_t delay)
{
    sinxos_anim_t a;
    sinxos_anim_init(&a);
    sinxos_anim_set_var(&a, obj);
    sinxos_anim_set_values(&a, 0, SINXOS_OPA_COVER);
    sinxos_anim_set_exec_cb(&a, fade_anim_cb);
    sinxos_anim_set_completed_cb(&a, fade_in_anim_completed);
    sinxos_anim_set_duration(&a, time);
    sinxos_anim_set_delay(&a, delay);
    sinxos_anim_start(&a);
}

void sinxos_obj_fade_out(sinxos_obj_t * obj, uint32_t time, uint32_t delay)
{
    sinxos_anim_t a;
    sinxos_anim_init(&a);
    sinxos_anim_set_var(&a, obj);
    sinxos_anim_set_values(&a, sinxos_obj_get_style_opa(obj, 0), SINXOS_OPA_TRANSP);
    sinxos_anim_set_exec_cb(&a, fade_anim_cb);
    sinxos_anim_set_duration(&a, time);
    sinxos_anim_set_delay(&a, delay);
    sinxos_anim_start(&a);
}

sinxos_text_align_t sinxos_obj_calculate_style_text_align(const sinxos_obj_t * obj, sinxos_part_t part, const char * txt)
{
    sinxos_text_align_t align = sinxos_obj_get_style_text_align(obj, part);
    sinxos_base_dir_t base_dir = sinxos_obj_get_style_base_dir(obj, part);
    sinxos_bidi_calculate_align(&align, &base_dir, txt);
    return align;
}

sinxos_opa_t sinxos_obj_get_style_opa_recursive(const sinxos_obj_t * obj, sinxos_part_t part)
{

    sinxos_opa_t opa_obj = sinxos_obj_get_style_opa(obj, part);
    if(opa_obj <= SINXOS_OPA_MIN) return SINXOS_OPA_TRANSP;

    sinxos_opa_t opa_final = SINXOS_OPA_COVER;
    if(opa_obj < SINXOS_OPA_MAX) {
        opa_final = SINXOS_OPA_MIX2(opa_final, opa_obj);
    }

    if(part != SINXOS_PART_MAIN) {
        part = SINXOS_PART_MAIN;
    }
    else {
        obj = sinxos_obj_get_parent(obj);
    }

    while(obj) {
        opa_obj = sinxos_obj_get_style_opa(obj, part);
        if(opa_obj <= SINXOS_OPA_MIN) return SINXOS_OPA_TRANSP;
        if(opa_obj < SINXOS_OPA_MAX) {
            opa_final = SINXOS_OPA_MIX2(opa_final, opa_obj);
        }

        obj = sinxos_obj_get_parent(obj);
    }

    if(opa_final <= SINXOS_OPA_MIN) return SINXOS_OPA_TRANSP;
    if(opa_final >= SINXOS_OPA_MAX) return SINXOS_OPA_COVER;
    return opa_final;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

/**
 * Get the local style of an object for a given part and for a given state.
 * If the local style for the part-state pair doesn't exist allocate and return it.
 * @param obj pointer to an object
 * @param selector OR-ed value of parts and state for which the style should be get
 * @return pointer to the local style
 */
static sinxos_style_t * get_local_style(sinxos_obj_t * obj, sinxos_style_selector_t selector)
{
    uint32_t i;
    for(i = 0; i < obj->style_cnt; i++) {
        if(obj->styles[i].is_local &&
           obj->styles[i].selector == selector) {
            return (sinxos_style_t *)obj->styles[i].style;
        }
    }

    obj->style_cnt++;
    assert(obj->style_cnt != 0);
    obj->styles = realloc(obj->styles, obj->style_cnt * sizeof(sinxos_obj_style_t));
    assert(obj->styles);

    for(i = obj->style_cnt - 1; i > 0 ; i--) {
        /*Copy only normal styles (not local and transition).
         *The new local style will be added as the last local style*/
        if(obj->styles[i - 1].is_local || obj->styles[i - 1].is_trans) break;
        obj->styles[i] = obj->styles[i - 1];
    }

    memset(&obj->styles[i], 0, sizeof(sinxos_obj_style_t));
    obj->styles[i].style = malloc(sizeof(sinxos_style_t));
    sinxos_style_init((sinxos_style_t *)obj->styles[i].style);

    obj->styles[i].is_local = 1;
    obj->styles[i].selector = selector;
    return (sinxos_style_t *)obj->styles[i].style;
}

/**
 * Get the transition style of an object for a given part and for a given state.
 * If the transition style for the part-state pair doesn't exist allocate and return it.
 * @param obj   pointer to an object
 * @param selector OR-ed value of parts and state for which the style should be get
 * @return pointer to the transition style
 */
static sinxos_obj_style_t * get_trans_style(sinxos_obj_t * obj,  sinxos_style_selector_t selector)
{
    uint32_t i;
    for(i = 0; i < obj->style_cnt; i++) {
        if(obj->styles[i].is_trans && obj->styles[i].selector == selector) break;
    }

    /*Already have a transition style for it*/
    if(i != obj->style_cnt) return &obj->styles[i];

    obj->style_cnt++;
    assert(obj->style_cnt != 0);
    obj->styles = realloc(obj->styles, obj->style_cnt * sizeof(sinxos_obj_style_t));

    for(i = obj->style_cnt - 1; i > 0 ; i--) {
        obj->styles[i] = obj->styles[i - 1];
    }

    memset(&obj->styles[0], 0, sizeof(sinxos_obj_style_t));
    obj->styles[0].style = malloc(sizeof(sinxos_style_t));
    sinxos_style_init((sinxos_style_t *)obj->styles[0].style);

    obj->styles[0].is_trans = 1;
    obj->styles[0].selector = selector;
    return &obj->styles[0];
}

static sinxos_style_res_t get_prop_core(const sinxos_obj_t * obj, sinxos_style_selector_t selector, sinxos_style_prop_t prop,
                                    sinxos_style_value_t * v)
{

    const uint32_t group = (uint32_t)1 << _sinxos_style_get_prop_group(prop);
    const sinxos_part_t part = sinxos_obj_style_get_selector_part(selector);
    const sinxos_state_t state = sinxos_obj_style_get_selector_state(selector);
    const sinxos_state_t state_inv = ~state;
    const bool skip_trans = obj->skip_trans;
    int32_t weight = -1;
    sinxos_style_res_t found;
    uint32_t i;
    for(i = 0; i < obj->style_cnt; i++) {
        sinxos_obj_style_t * obj_style = &obj->styles[i];
        if(obj_style->is_trans == false) break;
        if(skip_trans) continue;

        sinxos_part_t part_act = sinxos_obj_style_get_selector_part(obj->styles[i].selector);

        if(part_act != part) continue;
        if((obj_style->style->has_group & group) == 0) continue;
        found = sinxos_style_get_prop_inlined(obj_style->style, prop, v);
        if(found == SINXOS_STYLE_RES_FOUND) {
            return SINXOS_STYLE_RES_FOUND;
        }
    }

    for(; i < obj->style_cnt; i++) {
        if((obj->styles[i].style->has_group & group) == 0) continue;
        sinxos_obj_style_t * obj_style = &obj->styles[i];
        sinxos_part_t part_act = sinxos_obj_style_get_selector_part(obj->styles[i].selector);
        if(part_act != part) continue;

        /*Be sure the style not specifies other state than the requested.
         *E.g. For HOVER+PRESS object state, HOVER style only is OK, but HOVER+FOCUS style is not*/
        sinxos_state_t state_act = sinxos_obj_style_get_selector_state(obj->styles[i].selector);
        if((state_act & state_inv)) continue;

        /*Check only better candidates*/
        if(state_act <= weight) continue;

        found = sinxos_style_get_prop_inlined(obj_style->style, prop, v);
        if(found == SINXOS_STYLE_RES_FOUND) {
            if(state_act == state) {
                return SINXOS_STYLE_RES_FOUND;
            }
            weight = state_act;
        }
    }

    if(weight >= 0) return SINXOS_STYLE_RES_FOUND;
    else return SINXOS_STYLE_RES_NOT_FOUND;
}

/**
 * Refresh the style of all children of an object. (Called recursively)
 * @param style refresh objects only with this
 * @param obj pointer to an object
 */
static void report_style_change_core(void * style, sinxos_obj_t * obj)
{
    uint32_t i;
    for(i = 0; i < obj->style_cnt; i++) {
        if(style == NULL || obj->styles[i].style == style) {
            full_cache_refresh(obj, sinxos_obj_style_get_selector_part(obj->styles[i].selector));
            sinxos_obj_refresh_style(obj, SINXOS_PART_ANY, SINXOS_STYLE_PROP_ANY);
            break;
        }
    }

    uint32_t child_cnt = sinxos_obj_get_child_count(obj);
    for(i = 0; i < child_cnt; i++) {
        report_style_change_core(style, obj->spec_attr->children[i]);
    }
}

/**
 * Recursively refresh the style of the children. Go deeper until a not NULL style is found
 * because the NULL styles are inherited from the parent
 * @param obj pointer to an object
 */
static void refresh_children_style(sinxos_obj_t * obj)
{
    uint32_t i;
    uint32_t child_cnt = sinxos_obj_get_child_count(obj);
    for(i = 0; i < child_cnt; i++) {
        sinxos_obj_t * child = obj->spec_attr->children[i];
        sinxos_obj_invalidate(child);
        sinxos_obj_send_event(child, GUI_EVENT_STYLE_CHANGED, NULL);
        sinxos_obj_invalidate(child);

        refresh_children_style(child); /*Check children too*/
    }
}

/**
 * Remove the transition from object's part's property.
 * - Remove the transition from `sinxos_obj_style_trans_ll` and free it
 * - Delete pending transitions
 * @param obj pointer to an object which transition(s) should be removed
 * @param part a part of object or 0xFF to remove from all parts
 * @param prop a property or 0xFF to remove all properties
 * @param tr_limit delete transitions only "older" than this. `NULL` if not used
 */
static bool trans_delete(sinxos_obj_t * obj, sinxos_part_t part, sinxos_style_prop_t prop, trans_t * tr_limit)
{
    trans_t * tr;
    trans_t * tr_prev;
    bool removed = false;
    tr = sinxos_ll_get_tail(style_trans_ll_p);
    while(tr != NULL) {
        if(tr == tr_limit) break;

        /*'tr' might be deleted, so get the next object while 'tr' is valid*/
        tr_prev = sinxos_ll_get_prev(style_trans_ll_p, tr);

        if(tr->obj == obj && (part == tr->selector || part == SINXOS_PART_ANY) && (prop == tr->prop || prop == SINXOS_STYLE_PROP_ANY)) {
            /*Remove any transitioned properties from the trans. style
             *to allow changing it by normal styles*/
            uint32_t i;
            for(i = 0; i < obj->style_cnt; i++) {
                if(obj->styles[i].is_trans && (part == SINXOS_PART_ANY || obj->styles[i].selector == part)) {
                    sinxos_style_remove_prop((sinxos_style_t *)obj->styles[i].style, tr->prop);
                }
            }

            /*Free the transition descriptor too*/
            sinxos_anim_delete(tr, NULL);
            sinxos_ll_remove(style_trans_ll_p, tr);
            free(tr);
            removed = true;

        }
        tr = tr_prev;
    }
    return removed;
}

static void trans_anim_cb(void * _tr, int32_t v)
{
    trans_t * tr = _tr;
    sinxos_obj_t * obj = tr->obj;

    uint32_t i;
    for(i = 0; i < obj->style_cnt; i++) {
        if(obj->styles[i].is_trans == 0 || obj->styles[i].selector != tr->selector) continue;

        sinxos_style_value_t value_final = {0};
        switch(tr->prop) {

            case SINXOS_STYLE_BORDER_SIDE:
            case SINXOS_STYLE_BORDER_POST:
            case SINXOS_STYLE_BLEND_MODE:
                if(v < 255) value_final.num = tr->start_value.num;
                else value_final.num = tr->end_value.num;
                break;
            case SINXOS_STYLE_TRANSITION:
            case SINXOS_STYLE_TEXT_FONT:
                if(v < 255) value_final.ptr = tr->start_value.ptr;
                else value_final.ptr = tr->end_value.ptr;
                break;
            case SINXOS_STYLE_COLOR_FILTER_DSC:
                if(tr->start_value.ptr == NULL) value_final.ptr = tr->end_value.ptr;
                else if(tr->end_value.ptr == NULL) value_final.ptr = tr->start_value.ptr;
                else if(v < 128) value_final.ptr = tr->start_value.ptr;
                else value_final.ptr = tr->end_value.ptr;
                break;
            case SINXOS_STYLE_BG_COLOR:
            case SINXOS_STYLE_BG_GRAD_COLOR:
            case SINXOS_STYLE_BORDER_COLOR:
            case SINXOS_STYLE_TEXT_COLOR:
            case SINXOS_STYLE_SHADOW_COLOR:
            case SINXOS_STYLE_OUTLINE_COLOR:
            case SINXOS_STYLE_IMAGE_RECOLOR:
                if(v <= 0) value_final.color = tr->start_value.color;
                else if(v >= 255) value_final.color = tr->end_value.color;
                else value_final.color = sinxos_color_mix(tr->end_value.color, tr->start_value.color, v);
                break;

            default:
                if(v == 0) value_final.num = tr->start_value.num;
                else if(v == 255) value_final.num = tr->end_value.num;
                else value_final.num = tr->start_value.num + ((int32_t)((int32_t)(tr->end_value.num - tr->start_value.num) * v) >> 8);
                break;
        }

        sinxos_style_value_t old_value;
        bool refr = true;
        if(sinxos_style_get_prop(obj->styles[i].style, tr->prop, &old_value)) {
            if(value_final.ptr == old_value.ptr && sinxos_color_eq(value_final.color, old_value.color) &&
               value_final.num == old_value.num) {
                refr = false;
            }
        }
        sinxos_style_set_prop((sinxos_style_t *)obj->styles[i].style, tr->prop, value_final);
        if(refr) sinxos_obj_refresh_style(tr->obj, tr->selector, tr->prop);
        break;

    }

}

static void trans_anim_start_cb(sinxos_anim_t * a)
{
    trans_t * tr = a->var;

    sinxos_part_t part = sinxos_obj_style_get_selector_part(tr->selector);
    tr->start_value = sinxos_obj_get_style_prop(tr->obj, part, tr->prop);

    /*Init prop to an invalid values to be sure `trans_del` won't delete this added `tr`*/
    sinxos_style_prop_t prop_tmp = tr->prop;
    tr->prop = SINXOS_STYLE_PROP_INV;

    /*Delete the related transitions if any*/
    trans_delete(tr->obj, part, prop_tmp, tr);

    tr->prop = prop_tmp;

    sinxos_obj_style_t * style_trans = get_trans_style(tr->obj, tr->selector);
    sinxos_style_set_prop((sinxos_style_t *)style_trans->style, tr->prop,
                      tr->start_value);  /*Be sure `trans_style` has a valid value*/

}

static void trans_anim_completed_cb(sinxos_anim_t * a)
{
    trans_t * tr = a->var;
    sinxos_obj_t * obj = tr->obj;
    sinxos_style_prop_t prop = tr->prop;

    /*Remove the transitioned property from trans. style
     *if there no more transitions for this property
     *It allows changing it by normal styles*/
    bool running = false;
    trans_t * tr_i;
    SINXOS_LL_READ(style_trans_ll_p, tr_i) {
        if(tr_i != tr && tr_i->obj == tr->obj && tr_i->selector == tr->selector && tr_i->prop == tr->prop) {
            running = true;
            break;
        }
    }

    if(!running) {
        uint32_t i;
        for(i = 0; i < obj->style_cnt; i++) {
            if(obj->styles[i].is_trans && obj->styles[i].selector == tr->selector) {
                sinxos_ll_remove(style_trans_ll_p, tr);
                free(tr);

                sinxos_obj_style_t * obj_style = &obj->styles[i];
                sinxos_style_remove_prop((sinxos_style_t *)obj_style->style, prop);

                if(sinxos_style_is_empty(obj->styles[i].style)) {
                    sinxos_obj_remove_style(obj, (sinxos_style_t *)obj_style->style, obj_style->selector);

                }
                break;
            }
        }
    }
}

static sinxos_layer_type_t calculate_layer_type(sinxos_obj_t * obj)
{
    if(sinxos_obj_get_style_transform_rotation(obj, 0) != 0) return SINXOS_LAYER_TYPE_TRANSFORM;
    if(sinxos_obj_get_style_transform_scale_x(obj, 0) != 256) return SINXOS_LAYER_TYPE_TRANSFORM;
    if(sinxos_obj_get_style_transform_scale_y(obj, 0) != 256) return SINXOS_LAYER_TYPE_TRANSFORM;
    if(sinxos_obj_get_style_transform_skew_x(obj, 0) != 0) return SINXOS_LAYER_TYPE_TRANSFORM;
    if(sinxos_obj_get_style_transform_skew_y(obj, 0) != 0) return SINXOS_LAYER_TYPE_TRANSFORM;
    if(sinxos_obj_get_style_opa_layered(obj, 0) != SINXOS_OPA_COVER) return SINXOS_LAYER_TYPE_SIMPLE;
    if(sinxos_obj_get_style_blend_mode(obj, 0) != SINXOS_BLEND_MODE_NORMAL) return SINXOS_LAYER_TYPE_SIMPLE;
    return SINXOS_LAYER_TYPE_NONE;
}

static void full_cache_refresh(sinxos_obj_t * obj, sinxos_part_t part)
{
#ifdef CONFIG_USE_OBJ_STYLE_CACHE
    uint32_t i;
    if(part == SINXOS_PART_MAIN || part == SINXOS_PART_ANY) {
        obj->style_main_prop_is_set = 0;
        for(i = 0; i < obj->style_cnt; i++) {
            if(sinxos_obj_style_get_selector_part(obj->styles[i].selector) != SINXOS_PART_MAIN) continue;
            sinxos_style_t * style = (sinxos_style_t *)obj->styles[i].style;
            uint32_t j;
            if(sinxos_style_is_const(style)) {
                sinxos_style_const_prop_t * props = style->values_and_props;
                for(j = 0; props[j].prop_ptr; j++) {
                    obj->style_main_prop_is_set |= STYLE_PROP_SHIFTED(*props[j].prop_ptr);
                }
            }
            else {
                sinxos_style_prop_t * props = (sinxos_style_prop_t *)style->values_and_props + style->prop_cnt * sizeof(sinxos_style_value_t);
                for(j = 0; j < style->prop_cnt; j++) {
                    obj->style_main_prop_is_set |= STYLE_PROP_SHIFTED(props[j]);
                }
            }
        }
    }
    if(part != SINXOS_PART_MAIN || part == SINXOS_PART_ANY) {
        obj->style_other_prop_is_set = 0;
        for(i = 0; i < obj->style_cnt; i++) {
            if(sinxos_obj_style_get_selector_part(obj->styles[i].selector) == SINXOS_PART_MAIN) continue;
            sinxos_style_t * style = (sinxos_style_t *)obj->styles[i].style;
            uint32_t j;
            if(sinxos_style_is_const(style)) {
                sinxos_style_const_prop_t * props = style->values_and_props;
                for(j = 0; props[j].prop_ptr; j++) {
                    obj->style_other_prop_is_set |= STYLE_PROP_SHIFTED(*props[j].prop_ptr);
                }
            }
            else {
                sinxos_style_prop_t * props = (sinxos_style_prop_t *)style->values_and_props + style->prop_cnt * sizeof(sinxos_style_value_t);
                for(j = 0; j < style->prop_cnt; j++) {
                    obj->style_other_prop_is_set |= STYLE_PROP_SHIFTED(props[j]);
                }
            }
        }
    }
#endif
}

static void fade_anim_cb(void * obj, int32_t v)
{
    sinxos_obj_set_style_opa(obj, v, 0);
}

static void fade_in_anim_completed(sinxos_anim_t * a)
{
    sinxos_obj_remove_local_style_prop(a->var, SINXOS_STYLE_OPA, 0);
}

static bool style_has_flag(const sinxos_style_t * style, uint32_t flag)
{
    if(sinxos_style_is_const(style)) {
        sinxos_style_const_prop_t * props = style->values_and_props;
        uint32_t i;
        for(i = 0; props[i].prop_ptr; i++) {
            if(sinxos_style_prop_has_flag(*props[i].prop_ptr, flag)) {
                return true;
            }
        }
    }
    else {
        sinxos_style_prop_t * props = (sinxos_style_prop_t *)style->values_and_props + style->prop_cnt * sizeof(sinxos_style_value_t);
        uint32_t i;
        for(i = 0; i < style->prop_cnt; i++) {
            if(sinxos_style_prop_has_flag(props[i], flag)) {
                return true;
            }
        }
    }
    return false;
}

static sinxos_style_res_t get_selector_style_prop(const sinxos_obj_t * obj, sinxos_style_selector_t selector, sinxos_style_prop_t prop,
                                              sinxos_style_value_t * value_act)
{
    sinxos_style_res_t found;
    sinxos_part_t part = sinxos_obj_style_get_selector_part(selector);

    /*The happy path*/
#ifdef CONFIG_USE_OBJ_STYLE_CACHE
    const uint32_t prop_shifted = STYLE_PROP_SHIFTED(prop);
    if((part == SINXOS_PART_MAIN ? obj->style_main_prop_is_set : obj->style_other_prop_is_set) & prop_shifted)
#endif
    {
        found = get_prop_core(obj, selector, prop, value_act);
        if(found == SINXOS_STYLE_RES_FOUND) return SINXOS_STYLE_RES_FOUND;
    }

    extern const uint8_t _sinxos_style_builtin_prop_flag_lookup_table[];
    bool inheritable = false;
    if(prop < _SINXOS_STYLE_NUM_BUILT_IN_PROPS) {
        inheritable = _sinxos_style_builtin_prop_flag_lookup_table[prop] & SINXOS_STYLE_PROP_FLAG_INHERITABLE;
    }
    else {
        if(_style_custom_prop_flag_lookup_table != NULL) {
            inheritable = _style_custom_prop_flag_lookup_table[prop - _SINXOS_STYLE_NUM_BUILT_IN_PROPS] &
                          SINXOS_STYLE_PROP_FLAG_INHERITABLE;
        }
    }

    if(inheritable) {
        /*If not found, check the `MAIN` style first, if already on the MAIN part go to the parent*/
        if(part != SINXOS_PART_MAIN) part = SINXOS_PART_MAIN;
        else obj = obj->parent;

        while(obj) {
#ifdef CONFIG_USE_OBJ_STYLE_CACHE
            if(obj->style_main_prop_is_set & prop_shifted)
#endif
            {
                selector = part | obj->state;
                found = get_prop_core(obj, selector, prop, value_act);
                if(found == SINXOS_STYLE_RES_FOUND) return SINXOS_STYLE_RES_FOUND;
            }
            /*Check the parent too.*/
            obj = obj->parent;
        }
    }
    else {
        /*Get the width and height from the class.
                * WIDTH and HEIGHT are not inherited so add them in the `else` to skip checking them for inherited properties */
        if(part == SINXOS_PART_MAIN && (prop == SINXOS_STYLE_WIDTH || prop == SINXOS_STYLE_HEIGHT)) {
            const sinxos_obj_class_t * cls = obj->class_p;
            while(cls) {
                if(prop == SINXOS_STYLE_WIDTH) {
                    if(cls->width_def != 0)  {
                        value_act->num = cls->width_def;
                        return SINXOS_STYLE_RES_FOUND;
                    }
                }
                else {
                    if(cls->height_def != 0) {
                        value_act->num = cls->height_def;
                        return SINXOS_STYLE_RES_FOUND;
                    }
                }
                cls = cls->base_class;
            }
        }
    }

    return SINXOS_STYLE_RES_NOT_FOUND;
}






void sinxos_obj_set_style_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_WIDTH, v, selector);
}

void sinxos_obj_set_style_min_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_MIN_WIDTH, v, selector);
}

void sinxos_obj_set_style_max_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_MAX_WIDTH, v, selector);
}

void sinxos_obj_set_style_height(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_HEIGHT, v, selector);
}

void sinxos_obj_set_style_min_height(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_MIN_HEIGHT, v, selector);
}

void sinxos_obj_set_style_max_height(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_MAX_HEIGHT, v, selector);
}

void sinxos_obj_set_style_length(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_LENGTH, v, selector);
}

void sinxos_obj_set_style_x(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_X, v, selector);
}

void sinxos_obj_set_style_y(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_Y, v, selector);
}

void sinxos_obj_set_style_align(sinxos_obj_t * obj, sinxos_align_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_ALIGN, v, selector);
}

void sinxos_obj_set_style_transform_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TRANSFORM_WIDTH, v, selector);
}

void sinxos_obj_set_style_transform_height(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TRANSFORM_HEIGHT, v, selector);
}

void sinxos_obj_set_style_translate_x(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TRANSLATE_X, v, selector);
}

void sinxos_obj_set_style_translate_y(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TRANSLATE_Y, v, selector);
}

void sinxos_obj_set_style_transform_scale_x(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TRANSFORM_SCALE_X, v, selector);
}

void sinxos_obj_set_style_transform_scale_y(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TRANSFORM_SCALE_Y, v, selector);
}

void sinxos_obj_set_style_transform_rotation(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TRANSFORM_ROTATION, v, selector);
}

void sinxos_obj_set_style_transform_pivot_x(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TRANSFORM_PIVOT_X, v, selector);
}

void sinxos_obj_set_style_transform_pivot_y(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TRANSFORM_PIVOT_Y, v, selector);
}

void sinxos_obj_set_style_transform_skew_x(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TRANSFORM_SKEW_X, v, selector);
}

void sinxos_obj_set_style_transform_skew_y(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TRANSFORM_SKEW_Y, v, selector);
}

void sinxos_obj_set_style_pad_top(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_PAD_TOP, v, selector);
}

void sinxos_obj_set_style_pad_bottom(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_PAD_BOTTOM, v, selector);
}

void sinxos_obj_set_style_pad_left(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_PAD_LEFT, v, selector);
}

void sinxos_obj_set_style_pad_right(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_PAD_RIGHT, v, selector);
}

void sinxos_obj_set_style_pad_row(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_PAD_ROW, v, selector);
}

void sinxos_obj_set_style_pad_column(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_PAD_COLUMN, v, selector);
}

void sinxos_obj_set_style_margin_top(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_MARGIN_TOP, v, selector);
}

void sinxos_obj_set_style_margin_bottom(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_MARGIN_BOTTOM, v, selector);
}

void sinxos_obj_set_style_margin_left(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_MARGIN_LEFT, v, selector);
}

void sinxos_obj_set_style_margin_right(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_MARGIN_RIGHT, v, selector);
}

void sinxos_obj_set_style_bg_color(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BG_COLOR, v, selector);
}

void sinxos_obj_set_style_bg_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BG_OPA, v, selector);
}

void sinxos_obj_set_style_bg_grad_color(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BG_GRAD_COLOR, v, selector);
}

void sinxos_obj_set_style_bg_grad_dir(sinxos_obj_t * obj, sinxos_grad_dir_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BG_GRAD_DIR, v, selector);
}

void sinxos_obj_set_style_bg_main_stop(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BG_MAIN_STOP, v, selector);
}

void sinxos_obj_set_style_bg_grad_stop(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BG_GRAD_STOP, v, selector);
}

void sinxos_obj_set_style_bg_main_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BG_MAIN_OPA, v, selector);
}

void sinxos_obj_set_style_bg_grad_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BG_GRAD_OPA, v, selector);
}

void sinxos_obj_set_style_bg_grad(sinxos_obj_t * obj, const sinxos_grad_dsc_t * value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BG_GRAD, v, selector);
}

void sinxos_obj_set_style_bg_image_src(sinxos_obj_t * obj, const void * value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BG_IMAGE_SRC, v, selector);
}

void sinxos_obj_set_style_bg_image_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BG_IMAGE_OPA, v, selector);
}

void sinxos_obj_set_style_bg_image_recolor(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BG_IMAGE_RECOLOR, v, selector);
}

void sinxos_obj_set_style_bg_image_recolor_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BG_IMAGE_RECOLOR_OPA, v, selector);
}

void sinxos_obj_set_style_bg_image_tiled(sinxos_obj_t * obj, bool value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BG_IMAGE_TILED, v, selector);
}

void sinxos_obj_set_style_border_color(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BORDER_COLOR, v, selector);
}

void sinxos_obj_set_style_border_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BORDER_OPA, v, selector);
}

void sinxos_obj_set_style_border_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BORDER_WIDTH, v, selector);
}

void sinxos_obj_set_style_border_side(sinxos_obj_t * obj, sinxos_border_side_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BORDER_SIDE, v, selector);
}

void sinxos_obj_set_style_border_post(sinxos_obj_t * obj, bool value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BORDER_POST, v, selector);
}

void sinxos_obj_set_style_outline_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_OUTLINE_WIDTH, v, selector);
}

void sinxos_obj_set_style_outline_color(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_OUTLINE_COLOR, v, selector);
}

void sinxos_obj_set_style_outline_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_OUTLINE_OPA, v, selector);
}

void sinxos_obj_set_style_outline_pad(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_OUTLINE_PAD, v, selector);
}

void sinxos_obj_set_style_shadow_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_SHADOW_WIDTH, v, selector);
}

void sinxos_obj_set_style_shadow_offset_x(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_SHADOW_OFFSET_X, v, selector);
}

void sinxos_obj_set_style_shadow_offset_y(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_SHADOW_OFFSET_Y, v, selector);
}

void sinxos_obj_set_style_shadow_spread(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_SHADOW_SPREAD, v, selector);
}

void sinxos_obj_set_style_shadow_color(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_SHADOW_COLOR, v, selector);
}

void sinxos_obj_set_style_shadow_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_SHADOW_OPA, v, selector);
}

void sinxos_obj_set_style_image_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_IMAGE_OPA, v, selector);
}

void sinxos_obj_set_style_image_recolor(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_IMAGE_RECOLOR, v, selector);
}

void sinxos_obj_set_style_image_recolor_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_IMAGE_RECOLOR_OPA, v, selector);
}

void sinxos_obj_set_style_line_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_LINE_WIDTH, v, selector);
}

void sinxos_obj_set_style_line_dash_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_LINE_DASH_WIDTH, v, selector);
}

void sinxos_obj_set_style_line_dash_gap(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_LINE_DASH_GAP, v, selector);
}

void sinxos_obj_set_style_line_rounded(sinxos_obj_t * obj, bool value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_LINE_ROUNDED, v, selector);
}

void sinxos_obj_set_style_line_color(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_LINE_COLOR, v, selector);
}

void sinxos_obj_set_style_line_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_LINE_OPA, v, selector);
}

void sinxos_obj_set_style_arc_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_ARC_WIDTH, v, selector);
}

void sinxos_obj_set_style_arc_rounded(sinxos_obj_t * obj, bool value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_ARC_ROUNDED, v, selector);
}

void sinxos_obj_set_style_arc_color(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_ARC_COLOR, v, selector);
}

void sinxos_obj_set_style_arc_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_ARC_OPA, v, selector);
}

void sinxos_obj_set_style_arc_image_src(sinxos_obj_t * obj, const void * value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_ARC_IMAGE_SRC, v, selector);
}

void sinxos_obj_set_style_text_color(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TEXT_COLOR, v, selector);
}

void sinxos_obj_set_style_text_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TEXT_OPA, v, selector);
}

void sinxos_obj_set_style_text_font(sinxos_obj_t * obj, const sinxos_font_t * value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TEXT_FONT, v, selector);
}

void sinxos_obj_set_style_text_letter_space(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TEXT_LETTER_SPACE, v, selector);
}

void sinxos_obj_set_style_text_line_space(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TEXT_LINE_SPACE, v, selector);
}

void sinxos_obj_set_style_text_decor(sinxos_obj_t * obj, sinxos_text_decor_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TEXT_DECOR, v, selector);
}

void sinxos_obj_set_style_text_align(sinxos_obj_t * obj, sinxos_text_align_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TEXT_ALIGN, v, selector);
}

void sinxos_obj_set_style_radius(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_RADIUS, v, selector);
}

void sinxos_obj_set_style_clip_corner(sinxos_obj_t * obj, bool value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_CLIP_CORNER, v, selector);
}

void sinxos_obj_set_style_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_OPA, v, selector);
}

void sinxos_obj_set_style_opa_layered(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_OPA_LAYERED, v, selector);
}

void sinxos_obj_set_style_color_filter_dsc(sinxos_obj_t * obj, const sinxos_color_filter_dsc_t * value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_COLOR_FILTER_DSC, v, selector);
}

void sinxos_obj_set_style_color_filter_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_COLOR_FILTER_OPA, v, selector);
}

void sinxos_obj_set_style_anim(sinxos_obj_t * obj, const sinxos_anim_t * value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_ANIM, v, selector);
}

void sinxos_obj_set_style_anim_duration(sinxos_obj_t * obj, uint32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_ANIM_DURATION, v, selector);
}

void sinxos_obj_set_style_transition(sinxos_obj_t * obj, const sinxos_style_transition_dsc_t * value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_TRANSITION, v, selector);
}

void sinxos_obj_set_style_blend_mode(sinxos_obj_t * obj, sinxos_blend_mode_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BLEND_MODE, v, selector);
}

void sinxos_obj_set_style_layout(sinxos_obj_t * obj, uint16_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_LAYOUT, v, selector);
}

void sinxos_obj_set_style_base_dir(sinxos_obj_t * obj, sinxos_base_dir_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_BASE_DIR, v, selector);
}


#ifdef CONFIG_USE_FLEX

void sinxos_obj_set_style_flex_flow(sinxos_obj_t * obj, sinxos_flex_flow_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_FLEX_FLOW, v, selector);
}

void sinxos_obj_set_style_flex_main_place(sinxos_obj_t * obj, sinxos_flex_align_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_FLEX_MAIN_PLACE, v, selector);
}

void sinxos_obj_set_style_flex_cross_place(sinxos_obj_t * obj, sinxos_flex_align_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_FLEX_CROSS_PLACE, v, selector);
}

void sinxos_obj_set_style_flex_track_place(sinxos_obj_t * obj, sinxos_flex_align_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_FLEX_TRACK_PLACE, v, selector);
}

void sinxos_obj_set_style_flex_grow(sinxos_obj_t * obj, uint8_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_FLEX_GROW, v, selector);
}
#endif /*CONFIG_USE_FLEX*/

#ifdef CONFIG_USE_GRID


void sinxos_obj_set_style_grid_column_dsc_array(sinxos_obj_t * obj, const int32_t * value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_GRID_COLUMN_DSC_ARRAY, v, selector);
}

void sinxos_obj_set_style_grid_column_align(sinxos_obj_t * obj, sinxos_grid_align_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_GRID_COLUMN_ALIGN, v, selector);
}

void sinxos_obj_set_style_grid_row_dsc_array(sinxos_obj_t * obj, const int32_t * value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_GRID_ROW_DSC_ARRAY, v, selector);
}

void sinxos_obj_set_style_grid_row_align(sinxos_obj_t * obj, sinxos_grid_align_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_GRID_ROW_ALIGN, v, selector);
}

void sinxos_obj_set_style_grid_cell_column_pos(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_GRID_CELL_COLUMN_POS, v, selector);
}

void sinxos_obj_set_style_grid_cell_x_align(sinxos_obj_t * obj, sinxos_grid_align_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_GRID_CELL_X_ALIGN, v, selector);
}

void sinxos_obj_set_style_grid_cell_column_span(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_GRID_CELL_COLUMN_SPAN, v, selector);
}

void sinxos_obj_set_style_grid_cell_row_pos(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_GRID_CELL_ROW_POS, v, selector);
}

void sinxos_obj_set_style_grid_cell_y_align(sinxos_obj_t * obj, sinxos_grid_align_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_GRID_CELL_Y_ALIGN, v, selector);
}

void sinxos_obj_set_style_grid_cell_row_span(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_obj_set_local_style_prop(obj, SINXOS_STYLE_GRID_CELL_ROW_SPAN, v, selector);
}
#endif /*CONFIG_USE_GRID*/