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

#include "sinxos/gui/core/misc/sinxos-style.h"
#include "sinxos/gui/sinxos-gui-global.h"
#include "sinxos/assert.h"
#include "sinxos/gui/core/misc/sinxos-gui-types.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"


#define _sinxos_style_custom_prop_flag_lookup_table_size SINXOS_GLOBAL_DEFAULT()->style_custom_table_size
#define _sinxos_style_custom_prop_flag_lookup_table SINXOS_GLOBAL_DEFAULT()->style_custom_prop_flag_lookup_table
#define last_custom_prop_id SINXOS_GLOBAL_DEFAULT()->style_last_custom_prop_id


const sinxos_style_prop_t sinxos_style_const_prop_id_inv = SINXOS_STYLE_PROP_INV;

const uint8_t _sinxos_style_builtin_prop_flag_lookup_table[_SINXOS_STYLE_NUM_BUILT_IN_PROPS] = {
    [SINXOS_STYLE_WIDTH] =                    SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_MIN_WIDTH] =                SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_MAX_WIDTH] =                SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_HEIGHT] =                   SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_MIN_HEIGHT] =               SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_MAX_HEIGHT] =               SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_LENGTH] =                   SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [SINXOS_STYLE_X] =                        SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_Y] =                        SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_ALIGN] =                    SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_TRANSFORM_WIDTH] =           SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | SINXOS_STYLE_PROP_FLAG_TRANSFORM,
    [SINXOS_STYLE_TRANSFORM_HEIGHT] =          SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | SINXOS_STYLE_PROP_FLAG_TRANSFORM,
    [SINXOS_STYLE_TRANSLATE_X] =               SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE | SINXOS_STYLE_PROP_FLAG_PARENT_LAYOUT_UPDATE,
    [SINXOS_STYLE_TRANSLATE_Y] =               SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE | SINXOS_STYLE_PROP_FLAG_PARENT_LAYOUT_UPDATE,
    [SINXOS_STYLE_TRANSFORM_SCALE_X] =           SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | SINXOS_STYLE_PROP_FLAG_LAYER_UPDATE | SINXOS_STYLE_PROP_FLAG_TRANSFORM,
    [SINXOS_STYLE_TRANSFORM_SCALE_Y] =           SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | SINXOS_STYLE_PROP_FLAG_LAYER_UPDATE | SINXOS_STYLE_PROP_FLAG_TRANSFORM,
    [SINXOS_STYLE_TRANSFORM_SKEW_X] =          SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | SINXOS_STYLE_PROP_FLAG_LAYER_UPDATE | SINXOS_STYLE_PROP_FLAG_TRANSFORM,
    [SINXOS_STYLE_TRANSFORM_SKEW_Y] =          SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | SINXOS_STYLE_PROP_FLAG_LAYER_UPDATE | SINXOS_STYLE_PROP_FLAG_TRANSFORM,
    [SINXOS_STYLE_TRANSFORM_ROTATION] =        SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | SINXOS_STYLE_PROP_FLAG_LAYER_UPDATE | SINXOS_STYLE_PROP_FLAG_TRANSFORM,

    [SINXOS_STYLE_PAD_TOP] =                   SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_PAD_BOTTOM] =                SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_PAD_LEFT] =                  SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_PAD_RIGHT] =                 SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_PAD_ROW] =                   SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_PAD_COLUMN] =                SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_MARGIN_TOP] =                SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_MARGIN_BOTTOM] =             SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_MARGIN_LEFT] =               SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_MARGIN_RIGHT] =              SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE | SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,

    [SINXOS_STYLE_BG_COLOR] = 0,
    [SINXOS_STYLE_BG_OPA] = 0,
    [SINXOS_STYLE_BG_GRAD_COLOR] = 0,
    [SINXOS_STYLE_BG_GRAD_DIR] = 0,
    [SINXOS_STYLE_BG_MAIN_STOP] = 0,
    [SINXOS_STYLE_BG_GRAD_STOP] = 0,
    [SINXOS_STYLE_BG_MAIN_OPA] = 0,
    [SINXOS_STYLE_BG_GRAD_OPA] = 0,
    [SINXOS_STYLE_BG_GRAD] = 0,

    [SINXOS_STYLE_BG_IMAGE_SRC] =                SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [SINXOS_STYLE_BG_IMAGE_OPA] = 0,
    [SINXOS_STYLE_BG_IMAGE_RECOLOR] = 0,
    [SINXOS_STYLE_BG_IMAGE_RECOLOR_OPA] = 0,
    [SINXOS_STYLE_BG_IMAGE_TILED] = 0,

    [SINXOS_STYLE_BORDER_COLOR] = 0,
    [SINXOS_STYLE_BORDER_OPA] = 0,
    [SINXOS_STYLE_BORDER_WIDTH] =              SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_BORDER_SIDE] = 0,
    [SINXOS_STYLE_BORDER_POST] = 0,

    [SINXOS_STYLE_OUTLINE_WIDTH] =             SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [SINXOS_STYLE_OUTLINE_COLOR] = 0,
    [SINXOS_STYLE_OUTLINE_OPA] =               SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [SINXOS_STYLE_OUTLINE_PAD] =               SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,

    [SINXOS_STYLE_SHADOW_WIDTH] =              SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [SINXOS_STYLE_SHADOW_OFFSET_X] =           SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [SINXOS_STYLE_SHADOW_OFFSET_Y] =           SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [SINXOS_STYLE_SHADOW_SPREAD] =             SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [SINXOS_STYLE_SHADOW_COLOR] = 0,
    [SINXOS_STYLE_SHADOW_OPA] =                SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,

    [SINXOS_STYLE_IMAGE_OPA] = 0,
    [SINXOS_STYLE_IMAGE_RECOLOR] = 0,
    [SINXOS_STYLE_IMAGE_RECOLOR_OPA] = 0,

    [SINXOS_STYLE_LINE_WIDTH] =                SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [SINXOS_STYLE_LINE_DASH_WIDTH] = 0,
    [SINXOS_STYLE_LINE_DASH_GAP] = 0,
    [SINXOS_STYLE_LINE_ROUNDED] = 0,
    [SINXOS_STYLE_LINE_COLOR] = 0,
    [SINXOS_STYLE_LINE_OPA] = 0,

    [SINXOS_STYLE_ARC_WIDTH] =                 SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE,
    [SINXOS_STYLE_ARC_ROUNDED] = 0,
    [SINXOS_STYLE_ARC_COLOR] = 0,
    [SINXOS_STYLE_ARC_OPA] = 0,
    [SINXOS_STYLE_ARC_IMAGE_SRC] = 0,

    [SINXOS_STYLE_TEXT_COLOR] =                SINXOS_STYLE_PROP_FLAG_INHERITABLE,
    [SINXOS_STYLE_TEXT_OPA] =                  SINXOS_STYLE_PROP_FLAG_INHERITABLE,
    [SINXOS_STYLE_TEXT_FONT] =                 SINXOS_STYLE_PROP_FLAG_INHERITABLE | SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_TEXT_LETTER_SPACE] =         SINXOS_STYLE_PROP_FLAG_INHERITABLE | SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_TEXT_LINE_SPACE] =           SINXOS_STYLE_PROP_FLAG_INHERITABLE | SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_TEXT_DECOR] =                SINXOS_STYLE_PROP_FLAG_INHERITABLE,
    [SINXOS_STYLE_TEXT_ALIGN] =                SINXOS_STYLE_PROP_FLAG_INHERITABLE | SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,

    [SINXOS_STYLE_RADIUS] = 0,
    [SINXOS_STYLE_CLIP_CORNER] = 0,
    [SINXOS_STYLE_OPA] = 0,
    [SINXOS_STYLE_OPA_LAYERED] =               SINXOS_STYLE_PROP_FLAG_LAYER_UPDATE,
    [SINXOS_STYLE_COLOR_FILTER_DSC] =          SINXOS_STYLE_PROP_FLAG_INHERITABLE,
    [SINXOS_STYLE_COLOR_FILTER_OPA] =          SINXOS_STYLE_PROP_FLAG_INHERITABLE,
    [SINXOS_STYLE_ANIM_DURATION] = 0,
    [SINXOS_STYLE_TRANSITION] = 0,
    [SINXOS_STYLE_BLEND_MODE] =                SINXOS_STYLE_PROP_FLAG_LAYER_UPDATE,
    [SINXOS_STYLE_LAYOUT] =                    SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_BASE_DIR] =                  SINXOS_STYLE_PROP_FLAG_INHERITABLE | SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,

#ifdef CONFIG_USE_FLEX
    [SINXOS_STYLE_FLEX_FLOW] =                    SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_FLEX_MAIN_PLACE] =              SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_FLEX_CROSS_PLACE] =             SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_FLEX_TRACK_PLACE] =             SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_FLEX_GROW] =                    SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
#endif

#ifdef CONFIG_USE_GRID
    [SINXOS_STYLE_GRID_COLUMN_DSC_ARRAY] =      SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_GRID_ROW_DSC_ARRAY] =         SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_GRID_COLUMN_ALIGN] =          SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_GRID_ROW_ALIGN] =             SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_GRID_CELL_ROW_SPAN] =         SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_GRID_CELL_ROW_POS] =          SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_GRID_CELL_COLUMN_SPAN] =      SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_GRID_CELL_COLUMN_POS] =       SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_GRID_CELL_X_ALIGN] =          SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
    [SINXOS_STYLE_GRID_CELL_Y_ALIGN] =          SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE,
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

void sinxos_style_init(sinxos_style_t * style)
{
#ifdef CONFIG_USE_ASSERT_STYLE
    if(style->sentinel == SINXOS_STYLE_SENTINEL_VALUE && style->prop_cnt > 1) {
        SINXOS_LOG_WARN("Style might be already inited. (Potential memory leak)");
    }
#endif

    memset(style, 0, sizeof(sinxos_style_t));
#ifdef CONFIG_USE_ASSERT_STYLE
    style->sentinel = SINXOS_STYLE_SENTINEL_VALUE;
#endif
}

void sinxos_style_reset(sinxos_style_t * style)
{
    SINXOS_ASSERT_STYLE(style);

    if(style->prop_cnt != 255) free(style->values_and_props);
    memset(style, 0, sizeof(sinxos_style_t));
#ifdef CONFIG_USE_ASSERT_STYLE
    style->sentinel = SINXOS_STYLE_SENTINEL_VALUE;
#endif
}

sinxos_style_prop_t sinxos_style_register_prop(uint8_t flag)
{
    if(_sinxos_style_custom_prop_flag_lookup_table == NULL) {
        _sinxos_style_custom_prop_flag_lookup_table_size = 0;
        last_custom_prop_id = (uint16_t)_SINXOS_STYLE_LAST_BUILT_IN_PROP;
    }

    //    if((last_custom_prop_id + 1) != 0) {
    //        SINXOS_LOG_ERROR("No more custom property IDs available");
    //        return SINXOS_STYLE_PROP_INV;
    //    }

    /*
     * Allocate the lookup table if it's not yet available.
     */
    size_t required_size = (last_custom_prop_id + 1 - _SINXOS_STYLE_LAST_BUILT_IN_PROP);
    if(_sinxos_style_custom_prop_flag_lookup_table_size < required_size) {
        /* Round required_size up to the nearest 32-byte value */
        required_size = (required_size + 31) & ~31;
        assert(required_size > 0);
        uint8_t * old_p = _sinxos_style_custom_prop_flag_lookup_table;
        uint8_t * new_p = realloc(old_p, required_size * sizeof(uint8_t));
        if(new_p == NULL) {
            SINXOS_LOG_ERROR("Unable to allocate space for custom property lookup table");
            return SINXOS_STYLE_PROP_INV;
        }
        _sinxos_style_custom_prop_flag_lookup_table = new_p;
        _sinxos_style_custom_prop_flag_lookup_table_size = required_size;
    }
    last_custom_prop_id++;
    /* This should never happen - we should bail out above */
    assert(_sinxos_style_custom_prop_flag_lookup_table);
    _sinxos_style_custom_prop_flag_lookup_table[last_custom_prop_id - _SINXOS_STYLE_NUM_BUILT_IN_PROPS] = flag;
    return last_custom_prop_id;
}

sinxos_style_prop_t sinxos_style_get_num_custom_props(void)
{
    return last_custom_prop_id - _SINXOS_STYLE_LAST_BUILT_IN_PROP;
}

bool sinxos_style_remove_prop(sinxos_style_t * style, sinxos_style_prop_t prop)
{
    SINXOS_ASSERT_STYLE(style);

    if(sinxos_style_is_const(style)) {
        SINXOS_LOG_ERROR("Cannot remove prop from const style");
        return false;
    }

    if(style->prop_cnt == 0)  return false;

    uint8_t * tmp = (sinxos_style_prop_t *)style->values_and_props + style->prop_cnt * sizeof(sinxos_style_value_t);
    uint8_t * old_props = (uint8_t *)tmp;
    uint32_t i;
    for(i = 0; i < style->prop_cnt; i++) {
        if(old_props[i] == prop) {
            sinxos_style_value_t * old_values = (sinxos_style_value_t *)style->values_and_props;

            size_t size = (style->prop_cnt - 1) * (sizeof(sinxos_style_value_t) + sizeof(sinxos_style_prop_t));
            uint8_t * new_values_and_props = malloc(size);
            if(new_values_and_props == NULL) return false;
            style->values_and_props = new_values_and_props;
            style->prop_cnt--;

            tmp = new_values_and_props + style->prop_cnt * sizeof(sinxos_style_value_t);
            uint8_t * new_props = (uint8_t *)tmp;
            sinxos_style_value_t * new_values = (sinxos_style_value_t *)new_values_and_props;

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

void sinxos_style_set_prop(sinxos_style_t * style, sinxos_style_prop_t prop, sinxos_style_value_t value)
{
    SINXOS_ASSERT_STYLE(style);

    if(sinxos_style_is_const(style)) {
        SINXOS_LOG_ERROR("Cannot set property of constant style");
        return;
    }

    assert(prop != SINXOS_STYLE_PROP_INV);

    sinxos_style_prop_t * props;
    int32_t i;

    if(style->values_and_props) {
        props = (sinxos_style_prop_t *)style->values_and_props + style->prop_cnt * sizeof(sinxos_style_value_t);
        for(i = style->prop_cnt - 1; i >= 0; i--) {
            if(props[i] == prop) {
                sinxos_style_value_t * values = (sinxos_style_value_t *)style->values_and_props;
                values[i] = value;
                return;
            }
        }
    }

    size_t size = (style->prop_cnt + 1) * (sizeof(sinxos_style_value_t) + sizeof(sinxos_style_prop_t));
    uint8_t * values_and_props = realloc(style->values_and_props, size);
    if(values_and_props == NULL) return;
    style->values_and_props = values_and_props;

    props = values_and_props + style->prop_cnt * sizeof(sinxos_style_value_t);
    /*Shift all props to make place for the value before them*/
    for(i = style->prop_cnt - 1; i >= 0; i--) {
        props[i + sizeof(sinxos_style_value_t) / sizeof(sinxos_style_prop_t)] = props[i];
    }
    style->prop_cnt++;

    /*Go to the new position with the props*/
    props = values_and_props + style->prop_cnt * sizeof(sinxos_style_value_t);
    sinxos_style_value_t * values = (sinxos_style_value_t *)values_and_props;

    /*Set the new property and value*/
    props[style->prop_cnt - 1] = prop;
    values[style->prop_cnt - 1] = value;

    uint32_t group = _sinxos_style_get_prop_group(prop);
    style->has_group |= (uint32_t)1 << group;
}

sinxos_style_res_t sinxos_style_get_prop(const sinxos_style_t * style, sinxos_style_prop_t prop, sinxos_style_value_t * value)
{
    return sinxos_style_get_prop_inlined(style, prop, value);
}

void sinxos_style_transition_dsc_init(sinxos_style_transition_dsc_t * tr, const sinxos_style_prop_t props[],
                                  sinxos_anim_path_cb_t path_cb, uint32_t time, uint32_t delay, void * user_data)
{
    memset(tr, 0, sizeof(sinxos_style_transition_dsc_t));
    tr->props = props;
    tr->path_xcb = path_cb == NULL ? sinxos_anim_path_linear : path_cb;
    tr->time = time;
    tr->delay = delay;
    tr->user_data = user_data;
}

sinxos_style_value_t sinxos_style_prop_get_default(sinxos_style_prop_t prop)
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
                .color = white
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
                .color = black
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

bool sinxos_style_is_empty(const sinxos_style_t * style)
{
    SINXOS_ASSERT_STYLE(style);

    return style->prop_cnt == 0;
}

uint8_t _sinxos_style_prop_lookup_flags(sinxos_style_prop_t prop)
{
    if(prop == SINXOS_STYLE_PROP_ANY) return SINXOS_STYLE_PROP_FLAG_ALL; /*Any prop can have any flags*/
    if(prop == SINXOS_STYLE_PROP_INV) return 0;

    if(prop < _SINXOS_STYLE_NUM_BUILT_IN_PROPS)
        return _sinxos_style_builtin_prop_flag_lookup_table[prop];
    prop -= _SINXOS_STYLE_NUM_BUILT_IN_PROPS;
    if(_sinxos_style_custom_prop_flag_lookup_table != NULL && prop < _sinxos_style_custom_prop_flag_lookup_table_size)
        return _sinxos_style_custom_prop_flag_lookup_table[prop];
    return 0;
}



/**
 * style settings
 */


void sinxos_style_set_width(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_WIDTH, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_width = SINXOS_STYLE_WIDTH;

void sinxos_style_set_min_width(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_MIN_WIDTH, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_min_width = SINXOS_STYLE_MIN_WIDTH;

void sinxos_style_set_max_width(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_MAX_WIDTH, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_max_width = SINXOS_STYLE_MAX_WIDTH;

void sinxos_style_set_height(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_HEIGHT, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_height = SINXOS_STYLE_HEIGHT;

void sinxos_style_set_min_height(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_MIN_HEIGHT, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_min_height = SINXOS_STYLE_MIN_HEIGHT;

void sinxos_style_set_max_height(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_MAX_HEIGHT, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_max_height = SINXOS_STYLE_MAX_HEIGHT;

void sinxos_style_set_length(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_LENGTH, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_length = SINXOS_STYLE_LENGTH;

void sinxos_style_set_x(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_X, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_x = SINXOS_STYLE_X;

void sinxos_style_set_y(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_Y, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_y = SINXOS_STYLE_Y;

void sinxos_style_set_align(sinxos_style_t * style, sinxos_align_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_ALIGN, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_align = SINXOS_STYLE_ALIGN;

void sinxos_style_set_transform_width(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TRANSFORM_WIDTH, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_width = SINXOS_STYLE_TRANSFORM_WIDTH;

void sinxos_style_set_transform_height(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TRANSFORM_HEIGHT, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_height = SINXOS_STYLE_TRANSFORM_HEIGHT;

void sinxos_style_set_translate_x(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TRANSLATE_X, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_translate_x = SINXOS_STYLE_TRANSLATE_X;

void sinxos_style_set_translate_y(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TRANSLATE_Y, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_translate_y = SINXOS_STYLE_TRANSLATE_Y;

void sinxos_style_set_transform_scale_x(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TRANSFORM_SCALE_X, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_scale_x = SINXOS_STYLE_TRANSFORM_SCALE_X;

void sinxos_style_set_transform_scale_y(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TRANSFORM_SCALE_Y, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_scale_y = SINXOS_STYLE_TRANSFORM_SCALE_Y;

void sinxos_style_set_transform_rotation(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TRANSFORM_ROTATION, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_rotation = SINXOS_STYLE_TRANSFORM_ROTATION;

void sinxos_style_set_transform_pivot_x(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TRANSFORM_PIVOT_X, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_pivot_x = SINXOS_STYLE_TRANSFORM_PIVOT_X;

void sinxos_style_set_transform_pivot_y(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TRANSFORM_PIVOT_Y, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_pivot_y = SINXOS_STYLE_TRANSFORM_PIVOT_Y;

void sinxos_style_set_transform_skew_x(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TRANSFORM_SKEW_X, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_skew_x = SINXOS_STYLE_TRANSFORM_SKEW_X;

void sinxos_style_set_transform_skew_y(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TRANSFORM_SKEW_Y, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_skew_y = SINXOS_STYLE_TRANSFORM_SKEW_Y;

void sinxos_style_set_pad_top(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_PAD_TOP, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_pad_top = SINXOS_STYLE_PAD_TOP;

void sinxos_style_set_pad_bottom(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_PAD_BOTTOM, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_pad_bottom = SINXOS_STYLE_PAD_BOTTOM;

void sinxos_style_set_pad_left(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_PAD_LEFT, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_pad_left = SINXOS_STYLE_PAD_LEFT;

void sinxos_style_set_pad_right(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_PAD_RIGHT, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_pad_right = SINXOS_STYLE_PAD_RIGHT;

void sinxos_style_set_pad_row(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_PAD_ROW, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_pad_row = SINXOS_STYLE_PAD_ROW;

void sinxos_style_set_pad_column(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_PAD_COLUMN, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_pad_column = SINXOS_STYLE_PAD_COLUMN;

void sinxos_style_set_margin_top(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_MARGIN_TOP, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_margin_top = SINXOS_STYLE_MARGIN_TOP;

void sinxos_style_set_margin_bottom(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_MARGIN_BOTTOM, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_margin_bottom = SINXOS_STYLE_MARGIN_BOTTOM;

void sinxos_style_set_margin_left(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_MARGIN_LEFT, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_margin_left = SINXOS_STYLE_MARGIN_LEFT;

void sinxos_style_set_margin_right(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_MARGIN_RIGHT, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_margin_right = SINXOS_STYLE_MARGIN_RIGHT;

void sinxos_style_set_bg_color(sinxos_style_t * style, sinxos_color_t value)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BG_COLOR, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_color = SINXOS_STYLE_BG_COLOR;

void sinxos_style_set_bg_opa(sinxos_style_t * style, sinxos_opa_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BG_OPA, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_opa = SINXOS_STYLE_BG_OPA;

void sinxos_style_set_bg_grad_color(sinxos_style_t * style, sinxos_color_t value)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BG_GRAD_COLOR, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_grad_color = SINXOS_STYLE_BG_GRAD_COLOR;

void sinxos_style_set_bg_grad_dir(sinxos_style_t * style, sinxos_grad_dir_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BG_GRAD_DIR, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_grad_dir = SINXOS_STYLE_BG_GRAD_DIR;

void sinxos_style_set_bg_main_stop(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BG_MAIN_STOP, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_main_stop = SINXOS_STYLE_BG_MAIN_STOP;

void sinxos_style_set_bg_grad_stop(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BG_GRAD_STOP, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_grad_stop = SINXOS_STYLE_BG_GRAD_STOP;

void sinxos_style_set_bg_main_opa(sinxos_style_t * style, sinxos_opa_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BG_MAIN_OPA, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_main_opa = SINXOS_STYLE_BG_MAIN_OPA;

void sinxos_style_set_bg_grad_opa(sinxos_style_t * style, sinxos_opa_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BG_GRAD_OPA, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_grad_opa = SINXOS_STYLE_BG_GRAD_OPA;

void sinxos_style_set_bg_grad(sinxos_style_t * style, const sinxos_grad_dsc_t * value)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BG_GRAD, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_grad = SINXOS_STYLE_BG_GRAD;

void sinxos_style_set_bg_image_src(sinxos_style_t * style, const void * value)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BG_IMAGE_SRC, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_image_src = SINXOS_STYLE_BG_IMAGE_SRC;

void sinxos_style_set_bg_image_opa(sinxos_style_t * style, sinxos_opa_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BG_IMAGE_OPA, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_image_opa = SINXOS_STYLE_BG_IMAGE_OPA;

void sinxos_style_set_bg_image_recolor(sinxos_style_t * style, sinxos_color_t value)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BG_IMAGE_RECOLOR, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_image_recolor = SINXOS_STYLE_BG_IMAGE_RECOLOR;

void sinxos_style_set_bg_image_recolor_opa(sinxos_style_t * style, sinxos_opa_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BG_IMAGE_RECOLOR_OPA, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_image_recolor_opa = SINXOS_STYLE_BG_IMAGE_RECOLOR_OPA;

void sinxos_style_set_bg_image_tiled(sinxos_style_t * style, bool value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BG_IMAGE_TILED, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_image_tiled = SINXOS_STYLE_BG_IMAGE_TILED;

void sinxos_style_set_border_color(sinxos_style_t * style, sinxos_color_t value)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BORDER_COLOR, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_border_color = SINXOS_STYLE_BORDER_COLOR;

void sinxos_style_set_border_opa(sinxos_style_t * style, sinxos_opa_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BORDER_OPA, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_border_opa = SINXOS_STYLE_BORDER_OPA;

void sinxos_style_set_border_width(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BORDER_WIDTH, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_border_width = SINXOS_STYLE_BORDER_WIDTH;

void sinxos_style_set_border_side(sinxos_style_t * style, sinxos_border_side_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BORDER_SIDE, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_border_side = SINXOS_STYLE_BORDER_SIDE;

void sinxos_style_set_border_post(sinxos_style_t * style, bool value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BORDER_POST, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_border_post = SINXOS_STYLE_BORDER_POST;

void sinxos_style_set_outline_width(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_OUTLINE_WIDTH, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_outline_width = SINXOS_STYLE_OUTLINE_WIDTH;

void sinxos_style_set_outline_color(sinxos_style_t * style, sinxos_color_t value)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_OUTLINE_COLOR, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_outline_color = SINXOS_STYLE_OUTLINE_COLOR;

void sinxos_style_set_outline_opa(sinxos_style_t * style, sinxos_opa_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_OUTLINE_OPA, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_outline_opa = SINXOS_STYLE_OUTLINE_OPA;

void sinxos_style_set_outline_pad(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_OUTLINE_PAD, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_outline_pad = SINXOS_STYLE_OUTLINE_PAD;

void sinxos_style_set_shadow_width(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_SHADOW_WIDTH, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_shadow_width = SINXOS_STYLE_SHADOW_WIDTH;

void sinxos_style_set_shadow_offset_x(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_SHADOW_OFFSET_X, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_shadow_offset_x = SINXOS_STYLE_SHADOW_OFFSET_X;

void sinxos_style_set_shadow_offset_y(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_SHADOW_OFFSET_Y, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_shadow_offset_y = SINXOS_STYLE_SHADOW_OFFSET_Y;

void sinxos_style_set_shadow_spread(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_SHADOW_SPREAD, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_shadow_spread = SINXOS_STYLE_SHADOW_SPREAD;

void sinxos_style_set_shadow_color(sinxos_style_t * style, sinxos_color_t value)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_SHADOW_COLOR, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_shadow_color = SINXOS_STYLE_SHADOW_COLOR;

void sinxos_style_set_shadow_opa(sinxos_style_t * style, sinxos_opa_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_SHADOW_OPA, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_shadow_opa = SINXOS_STYLE_SHADOW_OPA;

void sinxos_style_set_image_opa(sinxos_style_t * style, sinxos_opa_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_IMAGE_OPA, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_image_opa = SINXOS_STYLE_IMAGE_OPA;

void sinxos_style_set_image_recolor(sinxos_style_t * style, sinxos_color_t value)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_IMAGE_RECOLOR, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_image_recolor = SINXOS_STYLE_IMAGE_RECOLOR;

void sinxos_style_set_image_recolor_opa(sinxos_style_t * style, sinxos_opa_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_IMAGE_RECOLOR_OPA, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_image_recolor_opa = SINXOS_STYLE_IMAGE_RECOLOR_OPA;

void sinxos_style_set_line_width(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_LINE_WIDTH, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_line_width = SINXOS_STYLE_LINE_WIDTH;

void sinxos_style_set_line_dash_width(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_LINE_DASH_WIDTH, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_line_dash_width = SINXOS_STYLE_LINE_DASH_WIDTH;

void sinxos_style_set_line_dash_gap(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_LINE_DASH_GAP, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_line_dash_gap = SINXOS_STYLE_LINE_DASH_GAP;

void sinxos_style_set_line_rounded(sinxos_style_t * style, bool value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_LINE_ROUNDED, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_line_rounded = SINXOS_STYLE_LINE_ROUNDED;

void sinxos_style_set_line_color(sinxos_style_t * style, sinxos_color_t value)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_LINE_COLOR, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_line_color = SINXOS_STYLE_LINE_COLOR;

void sinxos_style_set_line_opa(sinxos_style_t * style, sinxos_opa_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_LINE_OPA, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_line_opa = SINXOS_STYLE_LINE_OPA;

void sinxos_style_set_arc_width(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_ARC_WIDTH, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_arc_width = SINXOS_STYLE_ARC_WIDTH;

void sinxos_style_set_arc_rounded(sinxos_style_t * style, bool value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_ARC_ROUNDED, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_arc_rounded = SINXOS_STYLE_ARC_ROUNDED;

void sinxos_style_set_arc_color(sinxos_style_t * style, sinxos_color_t value)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_ARC_COLOR, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_arc_color = SINXOS_STYLE_ARC_COLOR;

void sinxos_style_set_arc_opa(sinxos_style_t * style, sinxos_opa_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_ARC_OPA, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_arc_opa = SINXOS_STYLE_ARC_OPA;

void sinxos_style_set_arc_image_src(sinxos_style_t * style, const void * value)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_ARC_IMAGE_SRC, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_arc_image_src = SINXOS_STYLE_ARC_IMAGE_SRC;

void sinxos_style_set_text_color(sinxos_style_t * style, sinxos_color_t value)
{
    sinxos_style_value_t v = {
        .color = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TEXT_COLOR, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_text_color = SINXOS_STYLE_TEXT_COLOR;

void sinxos_style_set_text_opa(sinxos_style_t * style, sinxos_opa_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TEXT_OPA, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_text_opa = SINXOS_STYLE_TEXT_OPA;

void sinxos_style_set_text_font(sinxos_style_t * style, const sinxos_font_t * value)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TEXT_FONT, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_TEXT_FONT = SINXOS_STYLE_TEXT_FONT;

void sinxos_style_set_text_letter_space(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TEXT_LETTER_SPACE, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_text_letter_space = SINXOS_STYLE_TEXT_LETTER_SPACE;

void sinxos_style_set_text_line_space(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TEXT_LINE_SPACE, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_text_line_space = SINXOS_STYLE_TEXT_LINE_SPACE;

void sinxos_style_set_text_decor(sinxos_style_t * style, sinxos_text_decor_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TEXT_DECOR, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_text_decor = SINXOS_STYLE_TEXT_DECOR;

void sinxos_style_set_text_align(sinxos_style_t * style, sinxos_text_align_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TEXT_ALIGN, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_text_align = SINXOS_STYLE_TEXT_ALIGN;

void sinxos_style_set_radius(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_RADIUS, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_radius = SINXOS_STYLE_RADIUS;

void sinxos_style_set_clip_corner(sinxos_style_t * style, bool value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_CLIP_CORNER, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_clip_corner = SINXOS_STYLE_CLIP_CORNER;

void sinxos_style_set_opa(sinxos_style_t * style, sinxos_opa_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_OPA, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_opa = SINXOS_STYLE_OPA;

void sinxos_style_set_opa_layered(sinxos_style_t * style, sinxos_opa_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_OPA_LAYERED, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_opa_layered = SINXOS_STYLE_OPA_LAYERED;

void sinxos_style_set_color_filter_dsc(sinxos_style_t * style, const sinxos_color_filter_dsc_t * value)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_COLOR_FILTER_DSC, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_color_filter_dsc = SINXOS_STYLE_COLOR_FILTER_DSC;

void sinxos_style_set_color_filter_opa(sinxos_style_t * style, sinxos_opa_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_COLOR_FILTER_OPA, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_color_filter_opa = SINXOS_STYLE_COLOR_FILTER_OPA;

void sinxos_style_set_anim(sinxos_style_t * style, const sinxos_anim_t * value)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_ANIM, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_anim = SINXOS_STYLE_ANIM;

void sinxos_style_set_anim_duration(sinxos_style_t * style, uint32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_ANIM_DURATION, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_anim_duration = SINXOS_STYLE_ANIM_DURATION;

void sinxos_style_set_transition(sinxos_style_t * style, const sinxos_style_transition_dsc_t * value)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_TRANSITION, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_transition = SINXOS_STYLE_TRANSITION;

void sinxos_style_set_blend_mode(sinxos_style_t * style, sinxos_blend_mode_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BLEND_MODE, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_blend_mode = SINXOS_STYLE_BLEND_MODE;

void sinxos_style_set_layout(sinxos_style_t * style, uint16_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_LAYOUT, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_layout = SINXOS_STYLE_LAYOUT;

void sinxos_style_set_base_dir(sinxos_style_t * style, sinxos_base_dir_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_BASE_DIR, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_base_dir = SINXOS_STYLE_BASE_DIR;
#ifdef CONFIG_USE_FLEX

void sinxos_style_set_flex_flow(sinxos_style_t * style, sinxos_flex_flow_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_FLEX_FLOW, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_flex_flow = SINXOS_STYLE_FLEX_FLOW;

void sinxos_style_set_flex_main_place(sinxos_style_t * style, sinxos_flex_align_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_FLEX_MAIN_PLACE, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_flex_main_place = SINXOS_STYLE_FLEX_MAIN_PLACE;

void sinxos_style_set_flex_cross_place(sinxos_style_t * style, sinxos_flex_align_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_FLEX_CROSS_PLACE, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_flex_cross_place = SINXOS_STYLE_FLEX_CROSS_PLACE;

void sinxos_style_set_flex_track_place(sinxos_style_t * style, sinxos_flex_align_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_FLEX_TRACK_PLACE, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_flex_trace_place = SINXOS_STYLE_FLEX_TRACK_PLACE;

void sinxos_style_set_flex_grow(sinxos_style_t * style, uint8_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_FLEX_GROW, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_flex_grow = SINXOS_STYLE_FLEX_GROW;
#endif /*CONFIG_USE_FLEX*/

#ifdef CONFIG_USE_GRID

void sinxos_style_set_grid_column_dsc_array(sinxos_style_t * style, const int32_t * value)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_GRID_COLUMN_DSC_ARRAY, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_column_dsc_array = SINXOS_STYLE_GRID_COLUMN_DSC_ARRAY;

void sinxos_style_set_grid_column_align(sinxos_style_t * style, sinxos_grid_align_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_GRID_COLUMN_ALIGN, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_column_align = SINXOS_STYLE_GRID_COLUMN_ALIGN;

void sinxos_style_set_grid_row_dsc_array(sinxos_style_t * style, const int32_t * value)
{
    sinxos_style_value_t v = {
        .ptr = value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_GRID_ROW_DSC_ARRAY, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_row_dsc_array = SINXOS_STYLE_GRID_ROW_DSC_ARRAY;

void sinxos_style_set_grid_row_align(sinxos_style_t * style, sinxos_grid_align_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_GRID_ROW_ALIGN, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_row_align = SINXOS_STYLE_GRID_ROW_ALIGN;

void sinxos_style_set_grid_cell_column_pos(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_GRID_CELL_COLUMN_POS, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_cell_column_pos = SINXOS_STYLE_GRID_CELL_COLUMN_POS;

void sinxos_style_set_grid_cell_x_align(sinxos_style_t * style, sinxos_grid_align_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_GRID_CELL_X_ALIGN, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_cell_x_align = SINXOS_STYLE_GRID_CELL_X_ALIGN;

void sinxos_style_set_grid_cell_column_span(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_GRID_CELL_COLUMN_SPAN, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_cell_column_span = SINXOS_STYLE_GRID_CELL_COLUMN_SPAN;

void sinxos_style_set_grid_cell_row_pos(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_GRID_CELL_ROW_POS, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_cell_row_pos = SINXOS_STYLE_GRID_CELL_ROW_POS;

void sinxos_style_set_grid_cell_y_align(sinxos_style_t * style, sinxos_grid_align_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_GRID_CELL_Y_ALIGN, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_cell_y_align = SINXOS_STYLE_GRID_CELL_Y_ALIGN;

void sinxos_style_set_grid_cell_row_span(sinxos_style_t * style, int32_t value)
{
    sinxos_style_value_t v = {
        .num = (int32_t)value
    };
    sinxos_style_set_prop(style, SINXOS_STYLE_GRID_CELL_ROW_SPAN, v);
}

const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_cell_row_span = SINXOS_STYLE_GRID_CELL_ROW_SPAN;
#endif /*CONFIG_USE_GRID*/
