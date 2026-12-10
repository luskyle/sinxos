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

#include "sinxos/gui/core/misc/ltd-style.h"
#include "sinxos/gui/ltd-gui-global.h"
#include "sinxos/assert.h"
#include "sinxos/gui/core/misc/ltd-gui-types.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"


#define _ltd_style_custom_prop_flag_lookup_table_size LTD_GLOBAL_DEFAULT()->style_custom_table_size
#define _ltd_style_custom_prop_flag_lookup_table LTD_GLOBAL_DEFAULT()->style_custom_prop_flag_lookup_table
#define last_custom_prop_id LTD_GLOBAL_DEFAULT()->style_last_custom_prop_id


const ltd_style_prop_t ltd_style_const_prop_id_inv = LTD_STYLE_PROP_INV;

const uint8_t _ltd_style_builtin_prop_flag_lookup_table[_LTD_STYLE_NUM_BUILT_IN_PROPS] = {
    [LTD_STYLE_WIDTH] =                    LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_MIN_WIDTH] =                LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_MAX_WIDTH] =                LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_HEIGHT] =                   LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_MIN_HEIGHT] =               LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_MAX_HEIGHT] =               LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_LENGTH] =                   LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [LTD_STYLE_X] =                        LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_Y] =                        LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_ALIGN] =                    LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_TRANSFORM_WIDTH] =           LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | LTD_STYLE_PROP_FLAG_TRANSFORM,
    [LTD_STYLE_TRANSFORM_HEIGHT] =          LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | LTD_STYLE_PROP_FLAG_TRANSFORM,
    [LTD_STYLE_TRANSLATE_X] =               LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE | LTD_STYLE_PROP_FLAG_PARENT_LAYOUT_UPDATE,
    [LTD_STYLE_TRANSLATE_Y] =               LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE | LTD_STYLE_PROP_FLAG_PARENT_LAYOUT_UPDATE,
    [LTD_STYLE_TRANSFORM_SCALE_X] =           LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | LTD_STYLE_PROP_FLAG_LAYER_UPDATE | LTD_STYLE_PROP_FLAG_TRANSFORM,
    [LTD_STYLE_TRANSFORM_SCALE_Y] =           LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | LTD_STYLE_PROP_FLAG_LAYER_UPDATE | LTD_STYLE_PROP_FLAG_TRANSFORM,
    [LTD_STYLE_TRANSFORM_SKEW_X] =          LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | LTD_STYLE_PROP_FLAG_LAYER_UPDATE | LTD_STYLE_PROP_FLAG_TRANSFORM,
    [LTD_STYLE_TRANSFORM_SKEW_Y] =          LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | LTD_STYLE_PROP_FLAG_LAYER_UPDATE | LTD_STYLE_PROP_FLAG_TRANSFORM,
    [LTD_STYLE_TRANSFORM_ROTATION] =        LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | LTD_STYLE_PROP_FLAG_LAYER_UPDATE | LTD_STYLE_PROP_FLAG_TRANSFORM,

    [LTD_STYLE_PAD_TOP] =                   LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_PAD_BOTTOM] =                LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_PAD_LEFT] =                  LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_PAD_RIGHT] =                 LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_PAD_ROW] =                   LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_PAD_COLUMN] =                LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_MARGIN_TOP] =                LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_MARGIN_BOTTOM] =             LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_MARGIN_LEFT] =               LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_MARGIN_RIGHT] =              LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,

    [LTD_STYLE_BG_COLOR] = 0,
    [LTD_STYLE_BG_OPA] = 0,
    [LTD_STYLE_BG_GRAD_COLOR] = 0,
    [LTD_STYLE_BG_GRAD_DIR] = 0,
    [LTD_STYLE_BG_MAIN_STOP] = 0,
    [LTD_STYLE_BG_GRAD_STOP] = 0,
    [LTD_STYLE_BG_MAIN_OPA] = 0,
    [LTD_STYLE_BG_GRAD_OPA] = 0,
    [LTD_STYLE_BG_GRAD] = 0,

    [LTD_STYLE_BG_IMAGE_SRC] =                LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [LTD_STYLE_BG_IMAGE_OPA] = 0,
    [LTD_STYLE_BG_IMAGE_RECOLOR] = 0,
    [LTD_STYLE_BG_IMAGE_RECOLOR_OPA] = 0,
    [LTD_STYLE_BG_IMAGE_TILED] = 0,

    [LTD_STYLE_BORDER_COLOR] = 0,
    [LTD_STYLE_BORDER_OPA] = 0,
    [LTD_STYLE_BORDER_WIDTH] =              LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_BORDER_SIDE] = 0,
    [LTD_STYLE_BORDER_POST] = 0,

    [LTD_STYLE_OUTLINE_WIDTH] =             LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [LTD_STYLE_OUTLINE_COLOR] = 0,
    [LTD_STYLE_OUTLINE_OPA] =               LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [LTD_STYLE_OUTLINE_PAD] =               LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,

    [LTD_STYLE_SHADOW_WIDTH] =              LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [LTD_STYLE_SHADOW_OFFSET_X] =           LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [LTD_STYLE_SHADOW_OFFSET_Y] =           LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [LTD_STYLE_SHADOW_SPREAD] =             LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [LTD_STYLE_SHADOW_COLOR] = 0,
    [LTD_STYLE_SHADOW_OPA] =                LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,

    [LTD_STYLE_IMAGE_OPA] = 0,
    [LTD_STYLE_IMAGE_RECOLOR] = 0,
    [LTD_STYLE_IMAGE_RECOLOR_OPA] = 0,

    [LTD_STYLE_LINE_WIDTH] =                LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [LTD_STYLE_LINE_DASH_WIDTH] = 0,
    [LTD_STYLE_LINE_DASH_GAP] = 0,
    [LTD_STYLE_LINE_ROUNDED] = 0,
    [LTD_STYLE_LINE_COLOR] = 0,
    [LTD_STYLE_LINE_OPA] = 0,

    [LTD_STYLE_ARC_WIDTH] =                 LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [LTD_STYLE_ARC_ROUNDED] = 0,
    [LTD_STYLE_ARC_COLOR] = 0,
    [LTD_STYLE_ARC_OPA] = 0,
    [LTD_STYLE_ARC_IMAGE_SRC] = 0,

    [LTD_STYLE_TEXT_COLOR] =                LTD_STYLE_PROP_FLAG_INHERITABLE,
    [LTD_STYLE_TEXT_OPA] =                  LTD_STYLE_PROP_FLAG_INHERITABLE,
    [LTD_STYLE_TEXT_FONT] =                 LTD_STYLE_PROP_FLAG_INHERITABLE | LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_TEXT_LETTER_SPACE] =         LTD_STYLE_PROP_FLAG_INHERITABLE | LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_TEXT_LINE_SPACE] =           LTD_STYLE_PROP_FLAG_INHERITABLE | LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_TEXT_DECOR] =                LTD_STYLE_PROP_FLAG_INHERITABLE,
    [LTD_STYLE_TEXT_ALIGN] =                LTD_STYLE_PROP_FLAG_INHERITABLE | LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,

    [LTD_STYLE_RADIUS] = 0,
    [LTD_STYLE_CLIP_CORNER] = 0,
    [LTD_STYLE_OPA] = 0,
    [LTD_STYLE_OPA_LAYERED] =               LTD_STYLE_PROP_FLAG_LAYER_UPDATE,
    [LTD_STYLE_COLOR_FILTER_DSC] =          LTD_STYLE_PROP_FLAG_INHERITABLE,
    [LTD_STYLE_COLOR_FILTER_OPA] =          LTD_STYLE_PROP_FLAG_INHERITABLE,
    [LTD_STYLE_ANIM_DURATION] = 0,
    [LTD_STYLE_TRANSITION] = 0,
    [LTD_STYLE_BLEND_MODE] =                LTD_STYLE_PROP_FLAG_LAYER_UPDATE,
    [LTD_STYLE_LAYOUT] =                    LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_BASE_DIR] =                  LTD_STYLE_PROP_FLAG_INHERITABLE | LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,

#ifdef CONFIG_USE_FLEX
    [LTD_STYLE_FLEX_FLOW] =                    LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_FLEX_MAIN_PLACE] =              LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_FLEX_CROSS_PLACE] =             LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_FLEX_TRACK_PLACE] =             LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_FLEX_GROW] =                    LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
#endif

#ifdef CONFIG_USE_GRID
    [LTD_STYLE_GRID_COLUMN_DSC_ARRAY] =      LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_GRID_ROW_DSC_ARRAY] =         LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_GRID_COLUMN_ALIGN] =          LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_GRID_ROW_ALIGN] =             LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_GRID_CELL_ROW_SPAN] =         LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_GRID_CELL_ROW_POS] =          LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_GRID_CELL_COLUMN_SPAN] =      LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_GRID_CELL_COLUMN_POS] =       LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_GRID_CELL_X_ALIGN] =          LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [LTD_STYLE_GRID_CELL_Y_ALIGN] =          LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE,
#endif

};

/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

void ltd_style_init(ltd_style_t * style)
{
#ifdef CONFIG_USE_ASSERT_STYLE
    if(style->sentinel == LTD_STYLE_SENTINEL_VALUE && style->prop_cnt > 1) {
        LTD_LOG_WARN("Style might be already inited. (Potential memory leak)");
    }
#endif

    memset(style, 0, sizeof(ltd_style_t));
#ifdef CONFIG_USE_ASSERT_STYLE
    style->sentinel = LTD_STYLE_SENTINEL_VALUE;
#endif
}

void ltd_style_reset(ltd_style_t * style)
{
    LTD_ASSERT_STYLE(style);

    if(style->prop_cnt != 255) free(style->values_and_props);
    memset(style, 0, sizeof(ltd_style_t));
#ifdef CONFIG_USE_ASSERT_STYLE
    style->sentinel = LTD_STYLE_SENTINEL_VALUE;
#endif
}

ltd_style_prop_t ltd_style_register_prop(uint8_t flag)
{
    if(_ltd_style_custom_prop_flag_lookup_table == NULL) {
        _ltd_style_custom_prop_flag_lookup_table_size = 0;
        last_custom_prop_id = (uint16_t)_LTD_STYLE_LAST_BUILT_IN_PROP;
    }

    //    if((last_custom_prop_id + 1) != 0) {
    //        LTD_LOG_ERROR("No more custom property IDs available");
    //        return LTD_STYLE_PROP_INV;
    //    }

    /*
     * Allocate the lookup table if it's not yet available.
     */
    size_t required_size = (last_custom_prop_id + 1 - _LTD_STYLE_LAST_BUILT_IN_PROP);
    if(_ltd_style_custom_prop_flag_lookup_table_size < required_size) {
        /* Round required_size up to the nearest 32-byte value */
        required_size = (required_size + 31) & ~31;
        assert(required_size > 0);
        uint8_t * old_p = _ltd_style_custom_prop_flag_lookup_table;
        uint8_t * new_p = realloc(old_p, required_size * sizeof(uint8_t));
        if(new_p == NULL) {
            LTD_LOG_ERROR("Unable to allocate space for custom property lookup table");
            return LTD_STYLE_PROP_INV;
        }
        _ltd_style_custom_prop_flag_lookup_table = new_p;
        _ltd_style_custom_prop_flag_lookup_table_size = required_size;
    }
    last_custom_prop_id++;
    /* This should never happen - we should bail out above */
    assert(_ltd_style_custom_prop_flag_lookup_table);
    _ltd_style_custom_prop_flag_lookup_table[last_custom_prop_id - _LTD_STYLE_NUM_BUILT_IN_PROPS] = flag;
    return last_custom_prop_id;
}

ltd_style_prop_t ltd_style_get_num_custom_props(void)
{
    return last_custom_prop_id - _LTD_STYLE_LAST_BUILT_IN_PROP;
}

bool ltd_style_remove_prop(ltd_style_t * style, ltd_style_prop_t prop)
{
    LTD_ASSERT_STYLE(style);

    if(ltd_style_is_const(style)) {
        LTD_LOG_ERROR("Cannot remove prop from const style");
        return false;
    }

    if(style->prop_cnt == 0)  return false;

    uint8_t * tmp = (ltd_style_prop_t *)style->values_and_props + style->prop_cnt * sizeof(ltd_style_value_t);
    uint8_t * old_props = (uint8_t *)tmp;
    uint32_t i;
    for(i = 0; i < style->prop_cnt; i++) {
        if(old_props[i] == prop) {
            ltd_style_value_t * old_values = (ltd_style_value_t *)style->values_and_props;

            size_t size = (style->prop_cnt - 1) * (sizeof(ltd_style_value_t) + sizeof(ltd_style_prop_t));
            uint8_t * new_values_and_props = malloc(size);
            if(new_values_and_props == NULL) return false;
            style->values_and_props = new_values_and_props;
            style->prop_cnt--;

            tmp = new_values_and_props + style->prop_cnt * sizeof(ltd_style_value_t);
            uint8_t * new_props = (uint8_t *)tmp;
            ltd_style_value_t * new_values = (ltd_style_value_t *)new_values_and_props;

            uint32_t j;
            for(i = j = 0; j <= style->prop_cnt;
                j++) { /*<=: because prop_cnt already reduced but all the old props. needs to be checked.*/
                if(old_props[j] != prop) {
                    new_values[i] = old_values[j];
                    new_props[i++] = old_props[j];
                }
            }

            free(old_values);
            return true;
        }
    }

    return false;
}

void ltd_style_set_prop(ltd_style_t * style, ltd_style_prop_t prop, ltd_style_value_t value)
{
    LTD_ASSERT_STYLE(style);

    if(ltd_style_is_const(style)) {
        LTD_LOG_ERROR("Cannot set property of constant style");
        return;
    }

    assert(prop != LTD_STYLE_PROP_INV);

    ltd_style_prop_t * props;
    int32_t i;

    if(style->values_and_props) {
        props = (ltd_style_prop_t *)style->values_and_props + style->prop_cnt * sizeof(ltd_style_value_t);
        for(i = style->prop_cnt - 1; i >= 0; i--) {
            if(props[i] == prop) {
                ltd_style_value_t * values = (ltd_style_value_t *)style->values_and_props;
                values[i] = value;
                return;
            }
        }
    }

    size_t size = (style->prop_cnt + 1) * (sizeof(ltd_style_value_t) + sizeof(ltd_style_prop_t));
    uint8_t * values_and_props = realloc(style->values_and_props, size);
    if(values_and_props == NULL) return;
    style->values_and_props = values_and_props;

    props = values_and_props + style->prop_cnt * sizeof(ltd_style_value_t);
    /*Shift all props to make place for the value before them*/
    for(i = style->prop_cnt - 1; i >= 0; i--) {
        props[i + sizeof(ltd_style_value_t) / sizeof(ltd_style_prop_t)] = props[i];
    }
    style->prop_cnt++;

    /*Go to the new position with the props*/
    props = values_and_props + style->prop_cnt * sizeof(ltd_style_value_t);
    ltd_style_value_t * values = (ltd_style_value_t *)values_and_props;

    /*Set the new property and value*/
    props[style->prop_cnt - 1] = prop;
    values[style->prop_cnt - 1] = value;

    uint32_t group = _ltd_style_get_prop_group(prop);
    style->has_group |= (uint32_t)1 << group;
}

ltd_style_res_t ltd_style_get_prop(const ltd_style_t * style, ltd_style_prop_t prop, ltd_style_value_t * value)
{
    return ltd_style_get_prop_inlined(style, prop, value);
}

void ltd_style_transition_dsc_init(ltd_style_transition_dsc_t * tr, const ltd_style_prop_t props[],
                                  ltd_anim_path_cb_t path_cb, uint32_t time, uint32_t delay, void * user_data)
{
    memset(tr, 0, sizeof(ltd_style_transition_dsc_t));
    tr->props = props;
    tr->path_xcb = path_cb == NULL ? ltd_anim_path_linear : path_cb;
    tr->time = time;
    tr->delay = delay;
    tr->user_data = user_data;
}

ltd_style_value_t ltd_style_prop_get_default(ltd_style_prop_t prop)
{
    const ltd_color_t black = LTD_COLOR_MAKE(0x00, 0x00, 0x00);
    const ltd_color_t white = LTD_COLOR_MAKE(0xff, 0xff, 0xff);
    switch(prop) {
        case LTD_STYLE_TRANSFORM_SCALE_X:
        case LTD_STYLE_TRANSFORM_SCALE_Y:
            return (ltd_style_value_t) {
                .num = LTD_SCALE_NONE
            };
        case LTD_STYLE_BG_COLOR:
            return (ltd_style_value_t) {
                .color = white
            };
        case LTD_STYLE_BG_GRAD_COLOR:
        case LTD_STYLE_BORDER_COLOR:
        case LTD_STYLE_SHADOW_COLOR:
        case LTD_STYLE_OUTLINE_COLOR:
        case LTD_STYLE_ARC_COLOR:
        case LTD_STYLE_LINE_COLOR:
        case LTD_STYLE_TEXT_COLOR:
        case LTD_STYLE_IMAGE_RECOLOR:
            return (ltd_style_value_t) {
                .color = black
            };
        case LTD_STYLE_OPA:
        case LTD_STYLE_OPA_LAYERED:
        case LTD_STYLE_BORDER_OPA:
        case LTD_STYLE_TEXT_OPA:
        case LTD_STYLE_IMAGE_OPA:
        case LTD_STYLE_BG_GRAD_OPA:
        case LTD_STYLE_BG_MAIN_OPA:
        case LTD_STYLE_BG_IMAGE_OPA:
        case LTD_STYLE_OUTLINE_OPA:
        case LTD_STYLE_SHADOW_OPA:
        case LTD_STYLE_LINE_OPA:
        case LTD_STYLE_ARC_OPA:
            return (ltd_style_value_t) {
                .num = LTD_OPA_COVER
            };
        case LTD_STYLE_BG_GRAD_STOP:
            return (ltd_style_value_t) {
                .num = 255
            };
        case LTD_STYLE_BORDER_SIDE:
            return (ltd_style_value_t) {
                .num = LTD_BORDER_SIDE_FULL
            };
        case LTD_STYLE_TEXT_FONT:
            return (ltd_style_value_t) {
                .ptr = CONFIG_FONT_DEFAULT
            };
        case LTD_STYLE_MAX_WIDTH:
        case LTD_STYLE_MAX_HEIGHT:
            return (ltd_style_value_t) {
                .num = LTD_COORD_MAX
            };
        default:
            return (ltd_style_value_t) {
                .ptr = 0
            };
    }
}

bool ltd_style_is_empty(const ltd_style_t * style)
{
    LTD_ASSERT_STYLE(style);

    return style->prop_cnt == 0;
}

uint8_t _ltd_style_prop_lookup_flags(ltd_style_prop_t prop)
{
    if(prop == LTD_STYLE_PROP_ANY) return LTD_STYLE_PROP_FLAG_ALL; /*Any prop can have any flags*/
    if(prop == LTD_STYLE_PROP_INV) return 0;

    if(prop < _LTD_STYLE_NUM_BUILT_IN_PROPS)
        return _ltd_style_builtin_prop_flag_lookup_table[prop];
    prop -= _LTD_STYLE_NUM_BUILT_IN_PROPS;
    if(_ltd_style_custom_prop_flag_lookup_table != NULL && prop < _ltd_style_custom_prop_flag_lookup_table_size)
        return _ltd_style_custom_prop_flag_lookup_table[prop];
    return 0;
}



/**
 * style settings
 */


void ltd_style_set_width(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_WIDTH, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_width = LTD_STYLE_WIDTH;

void ltd_style_set_min_width(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_MIN_WIDTH, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_min_width = LTD_STYLE_MIN_WIDTH;

void ltd_style_set_max_width(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_MAX_WIDTH, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_max_width = LTD_STYLE_MAX_WIDTH;

void ltd_style_set_height(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_HEIGHT, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_height = LTD_STYLE_HEIGHT;

void ltd_style_set_min_height(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_MIN_HEIGHT, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_min_height = LTD_STYLE_MIN_HEIGHT;

void ltd_style_set_max_height(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_MAX_HEIGHT, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_max_height = LTD_STYLE_MAX_HEIGHT;

void ltd_style_set_length(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_LENGTH, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_length = LTD_STYLE_LENGTH;

void ltd_style_set_x(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_X, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_x = LTD_STYLE_X;

void ltd_style_set_y(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_Y, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_y = LTD_STYLE_Y;

void ltd_style_set_align(ltd_style_t * style, ltd_align_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_ALIGN, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_align = LTD_STYLE_ALIGN;

void ltd_style_set_transform_width(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_TRANSFORM_WIDTH, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_transform_width = LTD_STYLE_TRANSFORM_WIDTH;

void ltd_style_set_transform_height(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_TRANSFORM_HEIGHT, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_transform_height = LTD_STYLE_TRANSFORM_HEIGHT;

void ltd_style_set_translate_x(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_TRANSLATE_X, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_translate_x = LTD_STYLE_TRANSLATE_X;

void ltd_style_set_translate_y(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_TRANSLATE_Y, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_translate_y = LTD_STYLE_TRANSLATE_Y;

void ltd_style_set_transform_scale_x(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_TRANSFORM_SCALE_X, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_transform_scale_x = LTD_STYLE_TRANSFORM_SCALE_X;

void ltd_style_set_transform_scale_y(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_TRANSFORM_SCALE_Y, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_transform_scale_y = LTD_STYLE_TRANSFORM_SCALE_Y;

void ltd_style_set_transform_rotation(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_TRANSFORM_ROTATION, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_transform_rotation = LTD_STYLE_TRANSFORM_ROTATION;

void ltd_style_set_transform_pivot_x(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_TRANSFORM_PIVOT_X, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_transform_pivot_x = LTD_STYLE_TRANSFORM_PIVOT_X;

void ltd_style_set_transform_pivot_y(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_TRANSFORM_PIVOT_Y, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_transform_pivot_y = LTD_STYLE_TRANSFORM_PIVOT_Y;

void ltd_style_set_transform_skew_x(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_TRANSFORM_SKEW_X, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_transform_skew_x = LTD_STYLE_TRANSFORM_SKEW_X;

void ltd_style_set_transform_skew_y(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_TRANSFORM_SKEW_Y, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_transform_skew_y = LTD_STYLE_TRANSFORM_SKEW_Y;

void ltd_style_set_pad_top(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_PAD_TOP, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_pad_top = LTD_STYLE_PAD_TOP;

void ltd_style_set_pad_bottom(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_PAD_BOTTOM, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_pad_bottom = LTD_STYLE_PAD_BOTTOM;

void ltd_style_set_pad_left(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_PAD_LEFT, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_pad_left = LTD_STYLE_PAD_LEFT;

void ltd_style_set_pad_right(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_PAD_RIGHT, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_pad_right = LTD_STYLE_PAD_RIGHT;

void ltd_style_set_pad_row(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_PAD_ROW, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_pad_row = LTD_STYLE_PAD_ROW;

void ltd_style_set_pad_column(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_PAD_COLUMN, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_pad_column = LTD_STYLE_PAD_COLUMN;

void ltd_style_set_margin_top(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_MARGIN_TOP, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_margin_top = LTD_STYLE_MARGIN_TOP;

void ltd_style_set_margin_bottom(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_MARGIN_BOTTOM, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_margin_bottom = LTD_STYLE_MARGIN_BOTTOM;

void ltd_style_set_margin_left(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_MARGIN_LEFT, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_margin_left = LTD_STYLE_MARGIN_LEFT;

void ltd_style_set_margin_right(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_MARGIN_RIGHT, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_margin_right = LTD_STYLE_MARGIN_RIGHT;

void ltd_style_set_bg_color(ltd_style_t * style, ltd_color_t value)
{
    ltd_style_value_t v = {
        .color = value
    };
    ltd_style_set_prop(style, LTD_STYLE_BG_COLOR, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_bg_color = LTD_STYLE_BG_COLOR;

void ltd_style_set_bg_opa(ltd_style_t * style, ltd_opa_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_BG_OPA, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_bg_opa = LTD_STYLE_BG_OPA;

void ltd_style_set_bg_grad_color(ltd_style_t * style, ltd_color_t value)
{
    ltd_style_value_t v = {
        .color = value
    };
    ltd_style_set_prop(style, LTD_STYLE_BG_GRAD_COLOR, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_bg_grad_color = LTD_STYLE_BG_GRAD_COLOR;

void ltd_style_set_bg_grad_dir(ltd_style_t * style, ltd_grad_dir_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_BG_GRAD_DIR, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_bg_grad_dir = LTD_STYLE_BG_GRAD_DIR;

void ltd_style_set_bg_main_stop(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_BG_MAIN_STOP, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_bg_main_stop = LTD_STYLE_BG_MAIN_STOP;

void ltd_style_set_bg_grad_stop(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_BG_GRAD_STOP, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_bg_grad_stop = LTD_STYLE_BG_GRAD_STOP;

void ltd_style_set_bg_main_opa(ltd_style_t * style, ltd_opa_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_BG_MAIN_OPA, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_bg_main_opa = LTD_STYLE_BG_MAIN_OPA;

void ltd_style_set_bg_grad_opa(ltd_style_t * style, ltd_opa_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_BG_GRAD_OPA, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_bg_grad_opa = LTD_STYLE_BG_GRAD_OPA;

void ltd_style_set_bg_grad(ltd_style_t * style, const ltd_grad_dsc_t * value)
{
    ltd_style_value_t v = {
        .ptr = value
    };
    ltd_style_set_prop(style, LTD_STYLE_BG_GRAD, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_bg_grad = LTD_STYLE_BG_GRAD;

void ltd_style_set_bg_image_src(ltd_style_t * style, const void * value)
{
    ltd_style_value_t v = {
        .ptr = value
    };
    ltd_style_set_prop(style, LTD_STYLE_BG_IMAGE_SRC, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_bg_image_src = LTD_STYLE_BG_IMAGE_SRC;

void ltd_style_set_bg_image_opa(ltd_style_t * style, ltd_opa_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_BG_IMAGE_OPA, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_bg_image_opa = LTD_STYLE_BG_IMAGE_OPA;

void ltd_style_set_bg_image_recolor(ltd_style_t * style, ltd_color_t value)
{
    ltd_style_value_t v = {
        .color = value
    };
    ltd_style_set_prop(style, LTD_STYLE_BG_IMAGE_RECOLOR, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_bg_image_recolor = LTD_STYLE_BG_IMAGE_RECOLOR;

void ltd_style_set_bg_image_recolor_opa(ltd_style_t * style, ltd_opa_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_BG_IMAGE_RECOLOR_OPA, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_bg_image_recolor_opa = LTD_STYLE_BG_IMAGE_RECOLOR_OPA;

void ltd_style_set_bg_image_tiled(ltd_style_t * style, bool value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_BG_IMAGE_TILED, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_bg_image_tiled = LTD_STYLE_BG_IMAGE_TILED;

void ltd_style_set_border_color(ltd_style_t * style, ltd_color_t value)
{
    ltd_style_value_t v = {
        .color = value
    };
    ltd_style_set_prop(style, LTD_STYLE_BORDER_COLOR, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_border_color = LTD_STYLE_BORDER_COLOR;

void ltd_style_set_border_opa(ltd_style_t * style, ltd_opa_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_BORDER_OPA, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_border_opa = LTD_STYLE_BORDER_OPA;

void ltd_style_set_border_width(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_BORDER_WIDTH, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_border_width = LTD_STYLE_BORDER_WIDTH;

void ltd_style_set_border_side(ltd_style_t * style, ltd_border_side_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_BORDER_SIDE, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_border_side = LTD_STYLE_BORDER_SIDE;

void ltd_style_set_border_post(ltd_style_t * style, bool value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_BORDER_POST, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_border_post = LTD_STYLE_BORDER_POST;

void ltd_style_set_outline_width(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_OUTLINE_WIDTH, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_outline_width = LTD_STYLE_OUTLINE_WIDTH;

void ltd_style_set_outline_color(ltd_style_t * style, ltd_color_t value)
{
    ltd_style_value_t v = {
        .color = value
    };
    ltd_style_set_prop(style, LTD_STYLE_OUTLINE_COLOR, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_outline_color = LTD_STYLE_OUTLINE_COLOR;

void ltd_style_set_outline_opa(ltd_style_t * style, ltd_opa_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_OUTLINE_OPA, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_outline_opa = LTD_STYLE_OUTLINE_OPA;

void ltd_style_set_outline_pad(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_OUTLINE_PAD, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_outline_pad = LTD_STYLE_OUTLINE_PAD;

void ltd_style_set_shadow_width(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_SHADOW_WIDTH, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_shadow_width = LTD_STYLE_SHADOW_WIDTH;

void ltd_style_set_shadow_offset_x(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_SHADOW_OFFSET_X, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_shadow_offset_x = LTD_STYLE_SHADOW_OFFSET_X;

void ltd_style_set_shadow_offset_y(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_SHADOW_OFFSET_Y, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_shadow_offset_y = LTD_STYLE_SHADOW_OFFSET_Y;

void ltd_style_set_shadow_spread(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_SHADOW_SPREAD, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_shadow_spread = LTD_STYLE_SHADOW_SPREAD;

void ltd_style_set_shadow_color(ltd_style_t * style, ltd_color_t value)
{
    ltd_style_value_t v = {
        .color = value
    };
    ltd_style_set_prop(style, LTD_STYLE_SHADOW_COLOR, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_shadow_color = LTD_STYLE_SHADOW_COLOR;

void ltd_style_set_shadow_opa(ltd_style_t * style, ltd_opa_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_SHADOW_OPA, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_shadow_opa = LTD_STYLE_SHADOW_OPA;

void ltd_style_set_image_opa(ltd_style_t * style, ltd_opa_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_IMAGE_OPA, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_image_opa = LTD_STYLE_IMAGE_OPA;

void ltd_style_set_image_recolor(ltd_style_t * style, ltd_color_t value)
{
    ltd_style_value_t v = {
        .color = value
    };
    ltd_style_set_prop(style, LTD_STYLE_IMAGE_RECOLOR, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_image_recolor = LTD_STYLE_IMAGE_RECOLOR;

void ltd_style_set_image_recolor_opa(ltd_style_t * style, ltd_opa_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_IMAGE_RECOLOR_OPA, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_image_recolor_opa = LTD_STYLE_IMAGE_RECOLOR_OPA;

void ltd_style_set_line_width(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_LINE_WIDTH, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_line_width = LTD_STYLE_LINE_WIDTH;

void ltd_style_set_line_dash_width(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_LINE_DASH_WIDTH, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_line_dash_width = LTD_STYLE_LINE_DASH_WIDTH;

void ltd_style_set_line_dash_gap(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_LINE_DASH_GAP, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_line_dash_gap = LTD_STYLE_LINE_DASH_GAP;

void ltd_style_set_line_rounded(ltd_style_t * style, bool value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_LINE_ROUNDED, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_line_rounded = LTD_STYLE_LINE_ROUNDED;

void ltd_style_set_line_color(ltd_style_t * style, ltd_color_t value)
{
    ltd_style_value_t v = {
        .color = value
    };
    ltd_style_set_prop(style, LTD_STYLE_LINE_COLOR, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_line_color = LTD_STYLE_LINE_COLOR;

void ltd_style_set_line_opa(ltd_style_t * style, ltd_opa_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_LINE_OPA, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_line_opa = LTD_STYLE_LINE_OPA;

void ltd_style_set_arc_width(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_ARC_WIDTH, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_arc_width = LTD_STYLE_ARC_WIDTH;

void ltd_style_set_arc_rounded(ltd_style_t * style, bool value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_ARC_ROUNDED, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_arc_rounded = LTD_STYLE_ARC_ROUNDED;

void ltd_style_set_arc_color(ltd_style_t * style, ltd_color_t value)
{
    ltd_style_value_t v = {
        .color = value
    };
    ltd_style_set_prop(style, LTD_STYLE_ARC_COLOR, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_arc_color = LTD_STYLE_ARC_COLOR;

void ltd_style_set_arc_opa(ltd_style_t * style, ltd_opa_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_ARC_OPA, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_arc_opa = LTD_STYLE_ARC_OPA;

void ltd_style_set_arc_image_src(ltd_style_t * style, const void * value)
{
    ltd_style_value_t v = {
        .ptr = value
    };
    ltd_style_set_prop(style, LTD_STYLE_ARC_IMAGE_SRC, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_arc_image_src = LTD_STYLE_ARC_IMAGE_SRC;

void ltd_style_set_text_color(ltd_style_t * style, ltd_color_t value)
{
    ltd_style_value_t v = {
        .color = value
    };
    ltd_style_set_prop(style, LTD_STYLE_TEXT_COLOR, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_text_color = LTD_STYLE_TEXT_COLOR;

void ltd_style_set_text_opa(ltd_style_t * style, ltd_opa_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_TEXT_OPA, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_text_opa = LTD_STYLE_TEXT_OPA;

void ltd_style_set_text_font(ltd_style_t * style, const ltd_font_t * value)
{
    ltd_style_value_t v = {
        .ptr = value
    };
    ltd_style_set_prop(style, LTD_STYLE_TEXT_FONT, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_TEXT_FONT = LTD_STYLE_TEXT_FONT;

void ltd_style_set_text_letter_space(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_TEXT_LETTER_SPACE, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_text_letter_space = LTD_STYLE_TEXT_LETTER_SPACE;

void ltd_style_set_text_line_space(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_TEXT_LINE_SPACE, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_text_line_space = LTD_STYLE_TEXT_LINE_SPACE;

void ltd_style_set_text_decor(ltd_style_t * style, ltd_text_decor_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_TEXT_DECOR, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_text_decor = LTD_STYLE_TEXT_DECOR;

void ltd_style_set_text_align(ltd_style_t * style, ltd_text_align_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_TEXT_ALIGN, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_text_align = LTD_STYLE_TEXT_ALIGN;

void ltd_style_set_radius(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_RADIUS, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_radius = LTD_STYLE_RADIUS;

void ltd_style_set_clip_corner(ltd_style_t * style, bool value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_CLIP_CORNER, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_clip_corner = LTD_STYLE_CLIP_CORNER;

void ltd_style_set_opa(ltd_style_t * style, ltd_opa_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_OPA, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_opa = LTD_STYLE_OPA;

void ltd_style_set_opa_layered(ltd_style_t * style, ltd_opa_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_OPA_LAYERED, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_opa_layered = LTD_STYLE_OPA_LAYERED;

void ltd_style_set_color_filter_dsc(ltd_style_t * style, const ltd_color_filter_dsc_t * value)
{
    ltd_style_value_t v = {
        .ptr = value
    };
    ltd_style_set_prop(style, LTD_STYLE_COLOR_FILTER_DSC, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_color_filter_dsc = LTD_STYLE_COLOR_FILTER_DSC;

void ltd_style_set_color_filter_opa(ltd_style_t * style, ltd_opa_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_COLOR_FILTER_OPA, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_color_filter_opa = LTD_STYLE_COLOR_FILTER_OPA;

void ltd_style_set_anim(ltd_style_t * style, const ltd_anim_t * value)
{
    ltd_style_value_t v = {
        .ptr = value
    };
    ltd_style_set_prop(style, LTD_STYLE_ANIM, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_anim = LTD_STYLE_ANIM;

void ltd_style_set_anim_duration(ltd_style_t * style, uint32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_ANIM_DURATION, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_anim_duration = LTD_STYLE_ANIM_DURATION;

void ltd_style_set_transition(ltd_style_t * style, const ltd_style_transition_dsc_t * value)
{
    ltd_style_value_t v = {
        .ptr = value
    };
    ltd_style_set_prop(style, LTD_STYLE_TRANSITION, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_transition = LTD_STYLE_TRANSITION;

void ltd_style_set_blend_mode(ltd_style_t * style, ltd_blend_mode_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_BLEND_MODE, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_blend_mode = LTD_STYLE_BLEND_MODE;

void ltd_style_set_layout(ltd_style_t * style, uint16_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_LAYOUT, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_layout = LTD_STYLE_LAYOUT;

void ltd_style_set_base_dir(ltd_style_t * style, ltd_base_dir_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_BASE_DIR, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_base_dir = LTD_STYLE_BASE_DIR;
#ifdef CONFIG_USE_FLEX

void ltd_style_set_flex_flow(ltd_style_t * style, ltd_flex_flow_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_FLEX_FLOW, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_flex_flow = LTD_STYLE_FLEX_FLOW;

void ltd_style_set_flex_main_place(ltd_style_t * style, ltd_flex_align_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_FLEX_MAIN_PLACE, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_flex_main_place = LTD_STYLE_FLEX_MAIN_PLACE;

void ltd_style_set_flex_cross_place(ltd_style_t * style, ltd_flex_align_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_FLEX_CROSS_PLACE, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_flex_cross_place = LTD_STYLE_FLEX_CROSS_PLACE;

void ltd_style_set_flex_track_place(ltd_style_t * style, ltd_flex_align_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_FLEX_TRACK_PLACE, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_flex_trace_place = LTD_STYLE_FLEX_TRACK_PLACE;

void ltd_style_set_flex_grow(ltd_style_t * style, uint8_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_FLEX_GROW, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_flex_grow = LTD_STYLE_FLEX_GROW;
#endif /*CONFIG_USE_FLEX*/

#ifdef CONFIG_USE_GRID

void ltd_style_set_grid_column_dsc_array(ltd_style_t * style, const int32_t * value)
{
    ltd_style_value_t v = {
        .ptr = value
    };
    ltd_style_set_prop(style, LTD_STYLE_GRID_COLUMN_DSC_ARRAY, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_grid_column_dsc_array = LTD_STYLE_GRID_COLUMN_DSC_ARRAY;

void ltd_style_set_grid_column_align(ltd_style_t * style, ltd_grid_align_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_GRID_COLUMN_ALIGN, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_grid_column_align = LTD_STYLE_GRID_COLUMN_ALIGN;

void ltd_style_set_grid_row_dsc_array(ltd_style_t * style, const int32_t * value)
{
    ltd_style_value_t v = {
        .ptr = value
    };
    ltd_style_set_prop(style, LTD_STYLE_GRID_ROW_DSC_ARRAY, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_grid_row_dsc_array = LTD_STYLE_GRID_ROW_DSC_ARRAY;

void ltd_style_set_grid_row_align(ltd_style_t * style, ltd_grid_align_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_GRID_ROW_ALIGN, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_grid_row_align = LTD_STYLE_GRID_ROW_ALIGN;

void ltd_style_set_grid_cell_column_pos(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_GRID_CELL_COLUMN_POS, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_grid_cell_column_pos = LTD_STYLE_GRID_CELL_COLUMN_POS;

void ltd_style_set_grid_cell_x_align(ltd_style_t * style, ltd_grid_align_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_GRID_CELL_X_ALIGN, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_grid_cell_x_align = LTD_STYLE_GRID_CELL_X_ALIGN;

void ltd_style_set_grid_cell_column_span(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_GRID_CELL_COLUMN_SPAN, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_grid_cell_column_span = LTD_STYLE_GRID_CELL_COLUMN_SPAN;

void ltd_style_set_grid_cell_row_pos(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_GRID_CELL_ROW_POS, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_grid_cell_row_pos = LTD_STYLE_GRID_CELL_ROW_POS;

void ltd_style_set_grid_cell_y_align(ltd_style_t * style, ltd_grid_align_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_GRID_CELL_Y_ALIGN, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_grid_cell_y_align = LTD_STYLE_GRID_CELL_Y_ALIGN;

void ltd_style_set_grid_cell_row_span(ltd_style_t * style, int32_t value)
{
    ltd_style_value_t v = {
        .num = (int32_t)value
    };
    ltd_style_set_prop(style, LTD_STYLE_GRID_CELL_ROW_SPAN, v);
}

const ltd_style_prop_t _ltd_style_const_prop_id_grid_cell_row_span = LTD_STYLE_GRID_CELL_ROW_SPAN;
#endif /*CONFIG_USE_GRID*/
