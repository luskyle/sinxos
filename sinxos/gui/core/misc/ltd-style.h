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

#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"
#include "sinxos/assert.h"
#include "sinxos/gui/core/font/ltd-font.h"
#include "sinxos/gui/core/misc/ltd-color.h"
#include "sinxos/gui/core/misc/ltd-area.h"
#include "sinxos/gui/core/misc/ltd-anim.h"
#include "sinxos/gui/core/misc/ltd-misc-text.h"
#include "sinxos/gui/core/misc/ltd-gui-types.h"
#include "sinxos/gui/core/misc/ltd-bidi.h"
#include "sinxos/gui/controls/ltd-layout.h"

#define LTD_STYLE_SENTINEL_VALUE     0xAABBCCDD

/**
 * Flags for style behavior
 *
 * The rest of the flags will have _FLAG added to their name in v9.
 */
#define LTD_STYLE_PROP_FLAG_NONE                     (0)
#define LTD_STYLE_PROP_FLAG_INHERITABLE              (1 << 0)  /*Inherited*/
#define LTD_STYLE_PROP_FLAG_EXT_DRAW_UPDATE          (1 << 1)  /*Requires ext. draw size update when changed*/
#define LTD_STYLE_PROP_FLAG_LAYOUT_UPDATE            (1 << 2)  /*Requires layout update when changed*/
#define LTD_STYLE_PROP_FLAG_PARENT_LAYOUT_UPDATE     (1 << 3)  /*Requires layout update on parent when changed*/
#define LTD_STYLE_PROP_FLAG_LAYER_UPDATE             (1 << 4)  /*Affects layer handling*/
#define LTD_STYLE_PROP_FLAG_TRANSFORM                (1 << 5)  /*Affects the object's transformation*/
#define LTD_STYLE_PROP_FLAG_ALL                      (0x3F)    /*Indicating all flags*/

/**
 * Descriptor of a style (a collection of properties and values).
 */
typedef struct {
#ifdef CONFIG_USE_ASSERT_STYLE
    uint32_t sentinel;
#endif

    void * values_and_props;

    uint32_t has_group;
    uint8_t prop_cnt;   /**< 255 means it's a constant style*/
} ltd_style_t;

/**
 * Other constants
 */
#define LTD_SCALE_NONE            256        /*Value for not zooming the image*/
LTD_EXPORT_CONST_INT(LTD_SCALE_NONE);

// *INDENT-OFF*
#ifdef CONFIG_USE_ASSERT_STYLE
#define LTD_STYLE_CONST_INIT(var_name, prop_array)                       \
    const ltd_style_t var_name = {                                       \
        .sentinel = LTD_STYLE_SENTINEL_VALUE,                            \
        .values_and_props = (void*)prop_array,                                      \
        .has_group = 0xFFFFFFFF,                                        \
        .prop_cnt = 255                                               \
    }
#else
#define LTD_STYLE_CONST_INIT(var_name, prop_array)                       \
    const ltd_style_t var_name = {                                       \
        .values_and_props = prop_array,                                      \
        .has_group = 0xFFFFFFFF,                                        \
        .prop_cnt = 255,                                               \
    }
#endif

#define LTD_STYLE_CONST_PROPS_END { .prop_ptr = NULL, .value = { .num = 0 } }


/**
 * Possible options how to blend opaque drawings
 */
enum _ltd_blend_mode_t{
    LTD_BLEND_MODE_NORMAL,     /**< Simply mix according to the opacity value*/
    LTD_BLEND_MODE_ADDITIVE,   /**< Add the respective color channels*/
    LTD_BLEND_MODE_SUBTRACTIVE,/**< Subtract the foreground from the background*/
    LTD_BLEND_MODE_MULTIPLY,   /**< Multiply the foreground and background*/
};

/**
 * Some options to apply decorations on texts.
 * 'OR'ed values can be used.
 */
enum _ltd_text_decor_t {
    LTD_TEXT_DECOR_NONE          = 0x00,
    LTD_TEXT_DECOR_UNDERLINE     = 0x01,
    LTD_TEXT_DECOR_STRIKETHROUGH = 0x02,
};

/**
 * Selects on which sides border should be drawn
 * 'OR'ed values can be used.
 */
enum _ltd_border_side_t {
    LTD_BORDER_SIDE_NONE     = 0x00,
    LTD_BORDER_SIDE_BOTTOM   = 0x01,
    LTD_BORDER_SIDE_TOP      = 0x02,
    LTD_BORDER_SIDE_LEFT     = 0x04,
    LTD_BORDER_SIDE_RIGHT    = 0x08,
    LTD_BORDER_SIDE_FULL     = 0x0F,
    LTD_BORDER_SIDE_INTERNAL = 0x10, /**< FOR matrix-like objects (e.g. Button matrix)*/
};

typedef uint8_t ltd_border_side_t;

/**
 * The direction of the gradient.
 */
enum _ltd_grad_dir_t {
    LTD_GRAD_DIR_NONE, /**< No gradient (the `grad_color` property is ignored)*/
    LTD_GRAD_DIR_VER,  /**< Vertical (top to bottom) gradient*/
    LTD_GRAD_DIR_HOR,  /**< Horizontal (left to right) gradient*/
};

typedef uint8_t ltd_grad_dir_t;

/** A gradient stop definition.
 *  This matches a color and a position in a virtual 0-255 scale.
 */
typedef struct {
    ltd_color_t color;   /**< The stop color */
    ltd_opa_t   opa;     /**< The opacity of the color*/
    uint8_t    frac;    /**< The stop position in 1/255 unit */
} ltd_gradient_stop_t;

/** A descriptor of a gradient. */
struct _ltd_grad_dsc_t{
    ltd_gradient_stop_t   stops[2]; /**< A gradient stop array */
    uint8_t              stops_count;                  /**< The number of used stops in the array */
    ltd_grad_dir_t        dir : 3;                      /**< The gradient direction.
                                                        * Any of LTD_GRAD_DIR_HOR, LTD_GRAD_DIR_VER, LTD_GRAD_DIR_NONE */
};

/**
 * A common type to handle all the property types in the same way.
 */
typedef union _ltd_style_value_t{
    int32_t num;         /**< Number integer number (opacity, enums, booleans or "normal" numbers)*/
    const void * ptr;    /**< Constant pointers  (font, cone text, etc)*/
    ltd_color_t color;    /**< Colors*/
}ltd_style_value_t;

/**
 * Enumeration of all built in style properties
 *
 * Props are split into groups of 16. When adding a new prop to a group, ensure it does not overflow into the next one.
 */
enum _ltd_style_prop_t {
    LTD_STYLE_PROP_INV               = 0,

    /*Group 0*/
    LTD_STYLE_WIDTH                  = 1,
    LTD_STYLE_HEIGHT                 = 2,
    LTD_STYLE_LENGTH                 = 3,

    LTD_STYLE_MIN_WIDTH              = 4,
    LTD_STYLE_MAX_WIDTH              = 5,
    LTD_STYLE_MIN_HEIGHT             = 6,
    LTD_STYLE_MAX_HEIGHT             = 7,

    LTD_STYLE_X                      = 8,
    LTD_STYLE_Y                      = 9,
    LTD_STYLE_ALIGN                  = 10,

    LTD_STYLE_RADIUS                 = 12,

    /*Group 1*/
    LTD_STYLE_PAD_TOP                = 16,
    LTD_STYLE_PAD_BOTTOM             = 17,
    LTD_STYLE_PAD_LEFT               = 18,
    LTD_STYLE_PAD_RIGHT              = 19,

    LTD_STYLE_PAD_ROW                = 20,
    LTD_STYLE_PAD_COLUMN             = 21,
    LTD_STYLE_LAYOUT                 = 22,

    LTD_STYLE_MARGIN_TOP             = 24,
    LTD_STYLE_MARGIN_BOTTOM          = 25,
    LTD_STYLE_MARGIN_LEFT            = 26,
    LTD_STYLE_MARGIN_RIGHT           = 27,

    /*Group 2*/
    LTD_STYLE_BG_COLOR               = 28,
    LTD_STYLE_BG_OPA                 = 29,

    LTD_STYLE_BG_GRAD_DIR            = 32,
    LTD_STYLE_BG_MAIN_STOP           = 33,
    LTD_STYLE_BG_GRAD_STOP           = 34,
    LTD_STYLE_BG_GRAD_COLOR          = 35,

    LTD_STYLE_BG_MAIN_OPA            = 36,
    LTD_STYLE_BG_GRAD_OPA            = 37,
    LTD_STYLE_BG_GRAD                = 38,
    LTD_STYLE_BASE_DIR               = 39,

    LTD_STYLE_BG_IMAGE_SRC             = 40,
    LTD_STYLE_BG_IMAGE_OPA             = 41,
    LTD_STYLE_BG_IMAGE_RECOLOR         = 42,
    LTD_STYLE_BG_IMAGE_RECOLOR_OPA     = 43,

    LTD_STYLE_BG_IMAGE_TILED           = 44,
    LTD_STYLE_CLIP_CORNER            = 45,

    /*Group 3*/
    LTD_STYLE_BORDER_WIDTH           = 48,
    LTD_STYLE_BORDER_COLOR           = 49,
    LTD_STYLE_BORDER_OPA             = 50,

    LTD_STYLE_BORDER_SIDE            = 52,
    LTD_STYLE_BORDER_POST            = 53,

    LTD_STYLE_OUTLINE_WIDTH          = 56,
    LTD_STYLE_OUTLINE_COLOR          = 57,
    LTD_STYLE_OUTLINE_OPA            = 58,
    LTD_STYLE_OUTLINE_PAD            = 59,

    /*Group 4*/
    LTD_STYLE_SHADOW_WIDTH           = 60,
    LTD_STYLE_SHADOW_COLOR           = 61,
    LTD_STYLE_SHADOW_OPA             = 62,

    LTD_STYLE_SHADOW_OFFSET_X        = 64,
    LTD_STYLE_SHADOW_OFFSET_Y        = 65,
    LTD_STYLE_SHADOW_SPREAD          = 66,

    LTD_STYLE_IMAGE_OPA                = 68,
    LTD_STYLE_IMAGE_RECOLOR            = 69,
    LTD_STYLE_IMAGE_RECOLOR_OPA        = 70,

    LTD_STYLE_LINE_WIDTH             = 72,
    LTD_STYLE_LINE_DASH_WIDTH        = 73,
    LTD_STYLE_LINE_DASH_GAP          = 74,
    LTD_STYLE_LINE_ROUNDED           = 75,
    LTD_STYLE_LINE_COLOR             = 76,
    LTD_STYLE_LINE_OPA               = 77,

    /*Group 5*/
    LTD_STYLE_ARC_WIDTH              = 80,
    LTD_STYLE_ARC_ROUNDED            = 81,
    LTD_STYLE_ARC_COLOR              = 82,
    LTD_STYLE_ARC_OPA                = 83,
    LTD_STYLE_ARC_IMAGE_SRC            = 84,

    LTD_STYLE_TEXT_COLOR             = 88,
    LTD_STYLE_TEXT_OPA               = 89,
    LTD_STYLE_TEXT_FONT              = 90,

    LTD_STYLE_TEXT_LETTER_SPACE      = 91,
    LTD_STYLE_TEXT_LINE_SPACE        = 92,
    LTD_STYLE_TEXT_DECOR             = 93,
    LTD_STYLE_TEXT_ALIGN             = 94,

    LTD_STYLE_OPA                    = 95,
    LTD_STYLE_OPA_LAYERED            = 96,
    LTD_STYLE_COLOR_FILTER_DSC       = 97,
    LTD_STYLE_COLOR_FILTER_OPA       = 98,
    LTD_STYLE_ANIM                   = 99,
    LTD_STYLE_ANIM_DURATION          = 100,
    LTD_STYLE_TRANSITION             = 102,
    LTD_STYLE_BLEND_MODE             = 103,
    LTD_STYLE_TRANSFORM_WIDTH        = 104,
    LTD_STYLE_TRANSFORM_HEIGHT       = 105,
    LTD_STYLE_TRANSLATE_X            = 106,
    LTD_STYLE_TRANSLATE_Y            = 107,
    LTD_STYLE_TRANSFORM_SCALE_X      = 108,
    LTD_STYLE_TRANSFORM_SCALE_Y      = 109,
    LTD_STYLE_TRANSFORM_ROTATION     = 110,
    LTD_STYLE_TRANSFORM_PIVOT_X      = 111,
    LTD_STYLE_TRANSFORM_PIVOT_Y      = 112,
    LTD_STYLE_TRANSFORM_SKEW_X       = 113,
    LTD_STYLE_TRANSFORM_SKEW_Y       = 114,

#ifdef CONFIG_USE_FLEX
    LTD_STYLE_FLEX_FLOW              = 115,
    LTD_STYLE_FLEX_MAIN_PLACE        = 116,
    LTD_STYLE_FLEX_CROSS_PLACE       = 117,
    LTD_STYLE_FLEX_TRACK_PLACE       = 118,
    LTD_STYLE_FLEX_GROW              = 119,
#endif

#ifdef CONFIG_USE_GRID
    LTD_STYLE_GRID_COLUMN_ALIGN      = 120,
    LTD_STYLE_GRID_ROW_ALIGN         = 121,
    LTD_STYLE_GRID_ROW_DSC_ARRAY     = 122,
    LTD_STYLE_GRID_COLUMN_DSC_ARRAY  = 123,
    LTD_STYLE_GRID_CELL_COLUMN_POS   = 124,
    LTD_STYLE_GRID_CELL_COLUMN_SPAN  = 125,
    LTD_STYLE_GRID_CELL_X_ALIGN      = 126,
    LTD_STYLE_GRID_CELL_ROW_POS      = 127,
    LTD_STYLE_GRID_CELL_ROW_SPAN     = 128,
    LTD_STYLE_GRID_CELL_Y_ALIGN      = 129,
#endif

    _LTD_STYLE_LAST_BUILT_IN_PROP     = 130,

    _LTD_STYLE_NUM_BUILT_IN_PROPS     = _LTD_STYLE_LAST_BUILT_IN_PROP + 1,

    LTD_STYLE_PROP_ANY                = 0xFF,
    _LTD_STYLE_PROP_CONST             = 0xFF /* magic value for const styles */
};

typedef uint8_t ltd_style_prop_t;

enum _ltd_style_res_t {
    LTD_STYLE_RES_NOT_FOUND,
    LTD_STYLE_RES_FOUND,
};

typedef uint8_t ltd_style_res_t;

/**
 * Descriptor for style transitions
 */
typedef struct {
    const ltd_style_prop_t * props; /**< An array with the properties to animate.*/
    void * user_data;              /**< A custom user data that will be passed to the animation's user_data */
    ltd_anim_path_cb_t path_xcb;     /**< A path for the animation.*/
    uint32_t time;                 /**< Duration of the transition in [ms]*/
    uint32_t delay;                /**< Delay before the transition in [ms]*/
} ltd_style_transition_dsc_t;

/**
 * Descriptor of a constant style property.
 */
typedef struct {
    const ltd_style_prop_t * prop_ptr;
    ltd_style_value_t value;
} ltd_style_const_prop_t;


/******************
 * STYLE SETTINGS *
 ******************/

void ltd_style_set_width(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_width;

void ltd_style_set_min_width(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_min_width;

void ltd_style_set_max_width(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_max_width;

void ltd_style_set_height(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_height;

void ltd_style_set_min_height(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_min_height;

void ltd_style_set_max_height(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_max_height;

void ltd_style_set_length(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_length;

void ltd_style_set_x(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_x;

void ltd_style_set_y(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_y;

void ltd_style_set_align(ltd_style_t * style, ltd_align_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_align;

void ltd_style_set_transform_width(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_transform_width;

void ltd_style_set_transform_height(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_transform_height;

void ltd_style_set_translate_x(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_translate_x;

void ltd_style_set_translate_y(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_translate_y;

void ltd_style_set_transform_scale_x(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_transform_scale_x;

void ltd_style_set_transform_scale_y(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_transform_scale_y;

void ltd_style_set_transform_rotation(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_transform_rotation;

void ltd_style_set_transform_pivot_x(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_transform_pivot_x;

void ltd_style_set_transform_pivot_y(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_transform_pivot_y;

void ltd_style_set_transform_skew_x(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_transform_skew_x;

void ltd_style_set_transform_skew_y(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_transform_skew_y;

void ltd_style_set_pad_top(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_pad_top;

void ltd_style_set_pad_bottom(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_pad_bottom;

void ltd_style_set_pad_left(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_pad_left;

void ltd_style_set_pad_right(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_pad_right;

void ltd_style_set_pad_row(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_pad_row;

void ltd_style_set_pad_column(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_pad_column;

void ltd_style_set_margin_top(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_margin_top;

void ltd_style_set_margin_bottom(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_margin_bottom;

void ltd_style_set_margin_left(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_margin_left;

void ltd_style_set_margin_right(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_margin_right;

void ltd_style_set_bg_color(ltd_style_t * style, ltd_color_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_bg_color;

void ltd_style_set_bg_opa(ltd_style_t * style, ltd_opa_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_bg_opa;


/*****************************************************
 * THESE FUNCTIONS ARE NOT SUPPORTTED BY SINXOS CSS *
 *****************************************************/

void ltd_style_set_bg_grad_color(ltd_style_t * style, ltd_color_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_bg_grad_color;

void ltd_style_set_bg_grad_dir(ltd_style_t * style, ltd_grad_dir_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_bg_grad_dir;

void ltd_style_set_bg_main_stop(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_bg_main_stop;

void ltd_style_set_bg_grad_stop(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_bg_grad_stop;

void ltd_style_set_bg_main_opa(ltd_style_t * style, ltd_opa_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_bg_main_opa;

void ltd_style_set_bg_grad_opa(ltd_style_t * style, ltd_opa_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_bg_grad_opa;

void ltd_style_set_bg_grad(ltd_style_t * style, const ltd_grad_dsc_t * value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_bg_grad;

void ltd_style_set_bg_image_src(ltd_style_t * style, const void * value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_bg_image_src;

void ltd_style_set_bg_image_opa(ltd_style_t * style, ltd_opa_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_bg_image_opa;

void ltd_style_set_bg_image_recolor(ltd_style_t * style, ltd_color_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_bg_image_recolor;

void ltd_style_set_bg_image_recolor_opa(ltd_style_t * style, ltd_opa_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_bg_image_recolor_opa;

void ltd_style_set_bg_image_tiled(ltd_style_t * style, bool value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_bg_image_tiled;

void ltd_style_set_border_color(ltd_style_t * style, ltd_color_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_border_color;

void ltd_style_set_border_opa(ltd_style_t * style, ltd_opa_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_border_opa;

void ltd_style_set_border_width(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_border_width;

void ltd_style_set_border_side(ltd_style_t * style, ltd_border_side_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_border_side;


/*****************************************************
 * THESE FUNCTIONS ARE NOT SUPPORTTED BY SINXOS CSS *
 *****************************************************/

void ltd_style_set_border_post(ltd_style_t * style, bool value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_border_post;


void ltd_style_set_outline_width(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_outline_width;

void ltd_style_set_outline_color(ltd_style_t * style, ltd_color_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_outline_color;

void ltd_style_set_outline_opa(ltd_style_t * style, ltd_opa_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_outline_opa;

void ltd_style_set_outline_pad(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_outline_pad;

void ltd_style_set_shadow_width(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_shadow_width;

void ltd_style_set_shadow_offset_x(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_shadow_offset_x;

void ltd_style_set_shadow_offset_y(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_shadow_offset_y;

void ltd_style_set_shadow_spread(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_shadow_spread;

void ltd_style_set_shadow_color(ltd_style_t * style, ltd_color_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_shadow_color;

void ltd_style_set_shadow_opa(ltd_style_t * style, ltd_opa_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_shadow_opa;

void ltd_style_set_image_opa(ltd_style_t * style, ltd_opa_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_image_opa;

void ltd_style_set_image_recolor(ltd_style_t * style, ltd_color_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_image_recolor;

void ltd_style_set_image_recolor_opa(ltd_style_t * style, ltd_opa_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_image_recolor_opa;

void ltd_style_set_line_width(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_line_width;

void ltd_style_set_line_dash_width(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_line_dash_width;

void ltd_style_set_line_dash_gap(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_line_dash_gap;

void ltd_style_set_line_rounded(ltd_style_t * style, bool value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_line_rounded;

void ltd_style_set_line_color(ltd_style_t * style, ltd_color_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_line_color;

void ltd_style_set_line_opa(ltd_style_t * style, ltd_opa_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_line_opa;

void ltd_style_set_arc_width(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_arc_width;

void ltd_style_set_arc_rounded(ltd_style_t * style, bool value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_arc_rounded;

void ltd_style_set_arc_color(ltd_style_t * style, ltd_color_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_arc_color;

void ltd_style_set_arc_opa(ltd_style_t * style, ltd_opa_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_arc_opa;

void ltd_style_set_arc_image_src(ltd_style_t * style, const void * value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_arc_image_src;

void ltd_style_set_text_color(ltd_style_t * style, ltd_color_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_text_color;

void ltd_style_set_text_opa(ltd_style_t * style, ltd_opa_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_text_opa;


/**************************************************
 * THIS FUNCTION IS NOT SUPPORTTED BY SINXOS CSS *
 **************************************************/

void ltd_style_set_text_font(ltd_style_t * style, const ltd_font_t * value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_TEXT_FONT;



void ltd_style_set_text_letter_space(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_text_letter_space;

void ltd_style_set_text_line_space(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_text_line_space;

void ltd_style_set_text_decor(ltd_style_t * style, ltd_text_decor_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_text_decor;

void ltd_style_set_text_align(ltd_style_t * style, ltd_text_align_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_text_align;

void ltd_style_set_radius(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_radius;

void ltd_style_set_clip_corner(ltd_style_t * style, bool value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_clip_corner;

void ltd_style_set_opa(ltd_style_t * style, ltd_opa_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_opa;


/*****************************************************
 * THESE FUNCTIONS ARE NOT SUPPORTTED BY SINXOS CSS *
 *****************************************************/

void ltd_style_set_opa_layered(ltd_style_t * style, ltd_opa_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_opa_layered;

void ltd_style_set_color_filter_dsc(ltd_style_t * style, const ltd_color_filter_dsc_t * value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_color_filter_dsc;

void ltd_style_set_color_filter_opa(ltd_style_t * style, ltd_opa_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_color_filter_opa;

void ltd_style_set_anim(ltd_style_t * style, const ltd_anim_t * value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_anim;

void ltd_style_set_anim_duration(ltd_style_t * style, uint32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_anim_duration;

void ltd_style_set_transition(ltd_style_t * style, const ltd_style_transition_dsc_t * value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_transition;

void ltd_style_set_blend_mode(ltd_style_t * style, ltd_blend_mode_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_blend_mode;

void ltd_style_set_layout(ltd_style_t * style, uint16_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_layout;

void ltd_style_set_base_dir(ltd_style_t * style, ltd_base_dir_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_base_dir;

#ifdef CONFIG_USE_FLEX

void ltd_style_set_flex_flow(ltd_style_t * style, ltd_flex_flow_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_flex_flow;

void ltd_style_set_flex_main_place(ltd_style_t * style, ltd_flex_align_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_flex_main_place;

void ltd_style_set_flex_cross_place(ltd_style_t * style, ltd_flex_align_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_flex_cross_place;

void ltd_style_set_flex_track_place(ltd_style_t * style, ltd_flex_align_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_flex_trace_place;

void ltd_style_set_flex_grow(ltd_style_t * style, uint8_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_flex_grow;

#endif /*CONFIG_USE_FLEX*/

#ifdef CONFIG_USE_GRID

void ltd_style_set_grid_column_dsc_array(ltd_style_t * style, const int32_t * value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_grid_column_dsc_array;

void ltd_style_set_grid_column_align(ltd_style_t * style, ltd_grid_align_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_grid_column_align;

void ltd_style_set_grid_row_dsc_array(ltd_style_t * style, const int32_t * value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_grid_row_dsc_array;

void ltd_style_set_grid_row_align(ltd_style_t * style, ltd_grid_align_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_grid_row_align;

void ltd_style_set_grid_cell_column_pos(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_grid_cell_column_pos;

void ltd_style_set_grid_cell_x_align(ltd_style_t * style, ltd_grid_align_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_grid_cell_x_align;

void ltd_style_set_grid_cell_column_span(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_grid_cell_column_span;

void ltd_style_set_grid_cell_row_pos(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_grid_cell_row_pos;

void ltd_style_set_grid_cell_y_align(ltd_style_t * style, ltd_grid_align_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_grid_cell_y_align;

void ltd_style_set_grid_cell_row_span(ltd_style_t * style, int32_t value);
extern const ltd_style_prop_t _ltd_style_const_prop_id_grid_cell_row_span;

#endif /*CONFIG_USE_GRID*/

#define LTD_STYLE_CONST_WIDTH(val) { .prop_ptr = &_ltd_style_const_prop_id_width, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_MIN_WIDTH(val) { .prop_ptr = &_ltd_style_const_prop_id_min_width, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_MAX_WIDTH(val) { .prop_ptr = &_ltd_style_const_prop_id_max_width, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_HEIGHT(val) { .prop_ptr = &_ltd_style_const_prop_id_height, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_MIN_HEIGHT(val) { .prop_ptr = &_ltd_style_const_prop_id_min_height, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_MAX_HEIGHT(val) { .prop_ptr = &_ltd_style_const_prop_id_max_height, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_LENGTH(val) { .prop_ptr = &_ltd_style_const_prop_id_length, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_X(val) { .prop_ptr = &_ltd_style_const_prop_id_x, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_Y(val) { .prop_ptr = &_ltd_style_const_prop_id_y, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_ALIGN(val) { .prop_ptr = &_ltd_style_const_prop_id_align, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_TRANSFORM_WIDTH(val) { .prop_ptr = &_ltd_style_const_prop_id_transform_width, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_TRANSFORM_HEIGHT(val) { .prop_ptr = &_ltd_style_const_prop_id_transform_height, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_TRANSLATE_X(val) { .prop_ptr = &_ltd_style_const_prop_id_translate_x, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_TRANSLATE_Y(val) { .prop_ptr = &_ltd_style_const_prop_id_translate_y, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_TRANSFORM_SCALE_X(val) { .prop_ptr = &_ltd_style_const_prop_id_transform_scale_x, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_TRANSFORM_SCALE_Y(val) { .prop_ptr = &_ltd_style_const_prop_id_transform_scale_y, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_TRANSFORM_ROTATION(val) { .prop_ptr = &_ltd_style_const_prop_id_transform_rotation, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_TRANSFORM_PIVOT_X(val) { .prop_ptr = &_ltd_style_const_prop_id_transform_pivot_x, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_TRANSFORM_PIVOT_Y(val) { .prop_ptr = &_ltd_style_const_prop_id_transform_pivot_y, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_TRANSFORM_SKEW_X(val) { .prop_ptr = &_ltd_style_const_prop_id_transform_skew_x, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_TRANSFORM_SKEW_Y(val) { .prop_ptr = &_ltd_style_const_prop_id_transform_skew_y, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_PAD_TOP(val) { .prop_ptr = &_ltd_style_const_prop_id_pad_top, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_PAD_BOTTOM(val) { .prop_ptr = &_ltd_style_const_prop_id_pad_bottom, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_PAD_LEFT(val) { .prop_ptr = &_ltd_style_const_prop_id_pad_left, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_PAD_RIGHT(val) { .prop_ptr = &_ltd_style_const_prop_id_pad_right, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_PAD_ROW(val) { .prop_ptr = &_ltd_style_const_prop_id_pad_row, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_PAD_COLUMN(val) { .prop_ptr = &_ltd_style_const_prop_id_pad_column, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_MARGIN_TOP(val) { .prop_ptr = &_ltd_style_const_prop_id_margin_top, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_MARGIN_BOTTOM(val) { .prop_ptr = &_ltd_style_const_prop_id_margin_bottom, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_MARGIN_LEFT(val) { .prop_ptr = &_ltd_style_const_prop_id_margin_left, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_MARGIN_RIGHT(val) { .prop_ptr = &_ltd_style_const_prop_id_margin_right, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_BG_COLOR(val) { .prop_ptr = &_ltd_style_const_prop_id_bg_color, .value = { .color = val } }

#define LTD_STYLE_CONST_BG_OPA(val) { .prop_ptr = &_ltd_style_const_prop_id_bg_opa, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_BG_GRAD_COLOR(val) { .prop_ptr = &_ltd_style_const_prop_id_bg_grad_color, .value = { .color = val } }

#define LTD_STYLE_CONST_BG_GRAD_DIR(val) { .prop_ptr = &_ltd_style_const_prop_id_bg_grad_dir, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_BG_MAIN_STOP(val) { .prop_ptr = &_ltd_style_const_prop_id_bg_main_stop, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_BG_GRAD_STOP(val) { .prop_ptr = &_ltd_style_const_prop_id_bg_grad_stop, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_BG_MAIN_OPA(val) { .prop_ptr = &_ltd_style_const_prop_id_bg_main_opa, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_BG_GRAD_OPA(val) { .prop_ptr = &_ltd_style_const_prop_id_bg_grad_opa, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_BG_GRAD(val) { .prop_ptr = &_ltd_style_const_prop_id_bg_grad, .value = { .ptr = val } }

#define LTD_STYLE_CONST_BG_IMAGE_SRC(val) { .prop_ptr = &_ltd_style_const_prop_id_bg_image_src, .value = { .ptr = val } }

#define LTD_STYLE_CONST_BG_IMAGE_OPA(val) { .prop_ptr = &_ltd_style_const_prop_id_bg_image_opa, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_BG_IMAGE_RECOLOR(val) { .prop_ptr = &_ltd_style_const_prop_id_bg_image_recolor, .value = { .color = val } }

#define LTD_STYLE_CONST_BG_IMAGE_RECOLOR_OPA(val) { .prop_ptr = &_ltd_style_const_prop_id_bg_image_recolor_opa, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_BG_IMAGE_TILED(val) { .prop_ptr = &_ltd_style_const_prop_id_bg_image_tiled, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_BORDER_COLOR(val) { .prop_ptr = &_ltd_style_const_prop_id_border_color, .value = { .color = val } }

#define LTD_STYLE_CONST_BORDER_OPA(val) { .prop_ptr = &_ltd_style_const_prop_id_border_opa, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_BORDER_WIDTH(val) { .prop_ptr = &_ltd_style_const_prop_id_border_width, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_BORDER_SIDE(val) { .prop_ptr = &_ltd_style_const_prop_id_border_side, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_BORDER_POST(val) { .prop_ptr = &_ltd_style_const_prop_id_border_post, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_OUTLINE_WIDTH(val) { .prop_ptr = &_ltd_style_const_prop_id_outline_width, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_OUTLINE_COLOR(val) { .prop_ptr = &_ltd_style_const_prop_id_outline_color, .value = { .color = val } }

#define LTD_STYLE_CONST_OUTLINE_OPA(val) { .prop_ptr = &_ltd_style_const_prop_id_outline_opa, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_OUTLINE_PAD(val) { .prop_ptr = &_ltd_style_const_prop_id_outline_pad, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_SHADOW_WIDTH(val) { .prop_ptr = &_ltd_style_const_prop_id_shadow_width, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_SHADOW_OFFSET_X(val) { .prop_ptr = &_ltd_style_const_prop_id_shadow_offset_x, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_SHADOW_OFFSET_Y(val) { .prop_ptr = &_ltd_style_const_prop_id_shadow_offset_y, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_SHADOW_SPREAD(val) { .prop_ptr = &_ltd_style_const_prop_id_shadow_spread, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_SHADOW_COLOR(val) { .prop_ptr = &_ltd_style_const_prop_id_shadow_color, .value = { .color = val } }

#define LTD_STYLE_CONST_SHADOW_OPA(val) { .prop_ptr = &_ltd_style_const_prop_id_shadow_opa, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_IMAGE_OPA(val) { .prop_ptr = &_ltd_style_const_prop_id_image_opa, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_IMAGE_RECOLOR(val) { .prop_ptr = &_ltd_style_const_prop_id_image_recolor, .value = { .color = val } }

#define LTD_STYLE_CONST_IMAGE_RECOLOR_OPA(val) { .prop_ptr = &_ltd_style_const_prop_id_image_recolor_opa, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_LINE_WIDTH(val) { .prop_ptr = &_ltd_style_const_prop_id_line_width, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_LINE_DASH_WIDTH(val) { .prop_ptr = &_ltd_style_const_prop_id_line_dash_width, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_LINE_DASH_GAP(val) { .prop_ptr = &_ltd_style_const_prop_id_line_dash_gap, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_LINE_ROUNDED(val) { .prop_ptr = &_ltd_style_const_prop_id_line_rounded, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_LINE_COLOR(val) { .prop_ptr = &_ltd_style_const_prop_id_line_color, .value = { .color = val } }

#define LTD_STYLE_CONST_LINE_OPA(val) { .prop_ptr = &_ltd_style_const_prop_id_line_opa, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_ARC_WIDTH(val) { .prop_ptr = &_ltd_style_const_prop_id_arc_width, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_ARC_ROUNDED(val) { .prop_ptr = &_ltd_style_const_prop_id_arc_rounded, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_ARC_COLOR(val) { .prop_ptr = &_ltd_style_const_prop_id_arc_color, .value = { .color = val } }

#define LTD_STYLE_CONST_ARC_OPA(val) { .prop_ptr = &_ltd_style_const_prop_id_arc_opa, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_ARC_IMAGE_SRC(val) { .prop_ptr = &_ltd_style_const_prop_id_arc_image_src, .value = { .ptr = val } }

#define LTD_STYLE_CONST_TEXT_COLOR(val) { .prop_ptr = &_ltd_style_const_prop_id_text_color, .value = { .color = val } }

#define LTD_STYLE_CONST_TEXT_OPA(val) { .prop_ptr = &_ltd_style_const_prop_id_text_opa, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_TEXT_FONT(val) { .prop_ptr = &_ltd_style_const_prop_id_TEXT_FONT, .value = { .ptr = val } }

#define LTD_STYLE_CONST_TEXT_LETTER_SPACE(val) { .prop_ptr = &_ltd_style_const_prop_id_text_letter_space, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_TEXT_LINE_SPACE(val) { .prop_ptr = &_ltd_style_const_prop_id_text_line_space, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_TEXT_DECOR(val) { .prop_ptr = &_ltd_style_const_prop_id_text_decor, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_TEXT_ALIGN(val) { .prop_ptr = &_ltd_style_const_prop_id_text_align, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_RADIUS(val) { .prop_ptr = &_ltd_style_const_prop_id_radius, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_CLIP_CORNER(val) { .prop_ptr = &_ltd_style_const_prop_id_clip_corner, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_OPA(val) { .prop_ptr = &_ltd_style_const_prop_id_opa, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_OPA_LAYERED(val) { .prop_ptr = &_ltd_style_const_prop_id_opa_layered, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_COLOR_FILTER_DSC(val) { .prop_ptr = &_ltd_style_const_prop_id_color_filter_dsc, .value = { .ptr = val } }

#define LTD_STYLE_CONST_COLOR_FILTER_OPA(val) { .prop_ptr = &_ltd_style_const_prop_id_color_filter_opa, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_ANIM(val) { .prop_ptr = &_ltd_style_const_prop_id_anim, .value = { .ptr = val } }

#define LTD_STYLE_CONST_ANIM_DURATION(val) { .prop_ptr = &_ltd_style_const_prop_id_anim_duration, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_TRANSITION(val) { .prop_ptr = &_ltd_style_const_prop_id_transition, .value = { .ptr = val } }

#define LTD_STYLE_CONST_BLEND_MODE(val) { .prop_ptr = &_ltd_style_const_prop_id_blend_mode, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_LAYOUT(val) { .prop_ptr = &_ltd_style_const_prop_id_layout, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_BASE_DIR(val) { .prop_ptr = &_ltd_style_const_prop_id_base_dir, .value = { .num = (int32_t)val } }

#ifdef CONFIG_USE_FLEX

#define LTD_STYLE_CONST_FLEX_FLOW(val) { .prop_ptr = &_ltd_style_const_prop_id_flex_flow, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_FLEX_MAIN_PLACE(val) { .prop_ptr = &_ltd_style_const_prop_id_flex_main_place, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_FLEX_CROSS_PLACE(val) { .prop_ptr = &_ltd_style_const_prop_id_flex_cross_place, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_FLEX_TRACK_PLACE(val) { .prop_ptr = &_ltd_style_const_prop_id_flex_trace_place, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_FLEX_GROW(val) { .prop_ptr = &_ltd_style_const_prop_id_flex_grow, .value = { .num = (int32_t)val } }

#endif /*CONFIG_USE_FLEX*/

#ifdef CONFIG_USE_GRID

#define LTD_STYLE_CONST_GRID_COLUMN_DSC_ARRAY(val) { .prop_ptr = &_ltd_style_const_prop_id_grid_column_dsc_array, .value = { .ptr = val } }

#define LTD_STYLE_CONST_GRID_COLUMN_ALIGN(val) { .prop_ptr = &_ltd_style_const_prop_id_grid_column_align, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_GRID_ROW_DSC_ARRAY(val) { .prop_ptr = &_ltd_style_const_prop_id_grid_row_dsc_array, .value = { .ptr = val } }

#define LTD_STYLE_CONST_GRID_ROW_ALIGN(val) { .prop_ptr = &_ltd_style_const_prop_id_grid_row_align, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_GRID_CELL_COLUMN_POS(val) { .prop_ptr = &_ltd_style_const_prop_id_grid_cell_column_pos, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_GRID_CELL_X_ALIGN(val) { .prop_ptr = &_ltd_style_const_prop_id_grid_cell_x_align, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_GRID_CELL_COLUMN_SPAN(val) { .prop_ptr = &_ltd_style_const_prop_id_grid_cell_column_span, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_GRID_CELL_ROW_POS(val) { .prop_ptr = &_ltd_style_const_prop_id_grid_cell_row_pos, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_GRID_CELL_Y_ALIGN(val) { .prop_ptr = &_ltd_style_const_prop_id_grid_cell_y_align, .value = { .num = (int32_t)val } }

#define LTD_STYLE_CONST_GRID_CELL_ROW_SPAN(val) { .prop_ptr = &_ltd_style_const_prop_id_grid_cell_row_span, .value = { .num = (int32_t)val } }

#endif /*CONFIG_USE_GRID*/


/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Initialize a style
 * @param style pointer to a style to initialize
 * @note Do not call `ltd_style_init` on styles that already have some properties
 *       because this function won't free the used memory, just sets a default state for the style.
 *       In other words be sure to initialize styles only once!
 */
void ltd_style_init(ltd_style_t * style);

/**
 * Clear all properties from a style and free all allocated memories.
 * @param style pointer to a style
 */
void ltd_style_reset(ltd_style_t * style);

/**
 * Check if a style is constant
 * @param style     pointer to a style
 * @return          true: the style is constant
 */
static inline bool ltd_style_is_const(const ltd_style_t * style)
{
    if(style->prop_cnt == 255) return true;
    return false;
}

/**
 * Register a new style property for custom usage
 * @return a new property ID, or LTD_STYLE_PROP_INV if there are no more available.
 * @example
 * ltd_style_prop_t MY_PROP;
 * static inline void lv_style_set_my_prop(ltd_style_t * style, ltd_color_t value) {
 * ltd_style_value_t v = {.color = value}; ltd_style_set_prop(style, MY_PROP, v); }
 *
 * ...
 * MY_PROP = ltd_style_register_prop();
 * ...
 * lv_style_set_my_prop(&style1, ltd_palette_main(LTD_PALETTE_RED));
 */
ltd_style_prop_t ltd_style_register_prop(uint8_t flag);

/**
 * Get the number of custom properties that have been registered thus far.
 */
ltd_style_prop_t ltd_style_get_num_custom_props(void);

/**
 * Remove a property from a style
 * @param style pointer to a style
 * @param prop  a style property ORed with a state.
 * @return true: the property was found and removed; false: the property wasn't found
 */
bool ltd_style_remove_prop(ltd_style_t * style, ltd_style_prop_t prop);

/**
 * Set the value of property in a style.
 * This function shouldn't be used directly by the user.
 * Instead use `lv_style_set_<prop_name>()`. E.g. `ltd_style_set_bg_color()`
 * @param style pointer to style
 * @param prop the ID of a property (e.g. `LTD_STYLE_BG_COLOR`)
 * @param value `ltd_style_value_t` variable in which a field is set according to the type of `prop`
 */
void ltd_style_set_prop(ltd_style_t * style, ltd_style_prop_t prop, ltd_style_value_t value);

/**
 * Get the value of a property
 * @param style pointer to a style
 * @param prop  the ID of a property
 * @param value pointer to a `ltd_style_value_t` variable to store the value
 * @return false: the property wasn't found in the style (`value` is unchanged)
 *         true: the property was fond, and `value` is set accordingly
 * @note For performance reasons there are no sanity check on `style`
 */
ltd_style_res_t ltd_style_get_prop(const ltd_style_t * style, ltd_style_prop_t prop, ltd_style_value_t * value);

/**
 * Initialize a transition descriptor.
 * @param tr        pointer to a transition descriptor to initialize
 * @param props     an array with the properties to transition. The last element must be zero.
 * @param path_cb   an animation path (ease) callback. If `NULL` liner path will be used.
 * @param time      duration of the transition in [ms]
 * @param delay     delay before the transition in [ms]
 * @param user_data any custom data that will be saved in the transition animation and will be available when `path_cb` is called
 * @example
 * const static ltd_style_prop_t trans_props[] = { LTD_STYLE_BG_OPA, LTD_STYLE_BG_COLOR, 0 };
 *  static ltd_style_transition_dsc_t trans1;
 *  ltd_style_transition_dsc_init(&trans1, trans_props, NULL, 300, 0, NULL);
 */
void ltd_style_transition_dsc_init(ltd_style_transition_dsc_t * tr, const ltd_style_prop_t props[],
                                  ltd_anim_path_cb_t path_cb, uint32_t time, uint32_t delay, void * user_data);

/**
 * Get the default value of a property
 * @param prop the ID of a property
 * @return the default value
 */
ltd_style_value_t ltd_style_prop_get_default(ltd_style_prop_t prop);

/**
 * Get the value of a property
 * @param style pointer to a style
 * @param prop  the ID of a property
 * @param value pointer to a `ltd_style_value_t` variable to store the value
 * @return false: the property wasn't found in the style (`value` is unchanged)
 *         true: the property was fond, and `value` is set accordingly
 * @note For performance reasons there are no sanity check on `style`
 * @note This function is the same as ::ltd_style_get_prop but inlined. Use it only on performance critical places
 */
static inline ltd_style_res_t ltd_style_get_prop_inlined(const ltd_style_t * style, ltd_style_prop_t prop, ltd_style_value_t * value)
{
    if(ltd_style_is_const(style)) {
        ltd_style_const_prop_t * props = (ltd_style_const_prop_t *)style->values_and_props;
        uint32_t i;
        for(i = 0; props[i].prop_ptr; i++) {
            if(*props[i].prop_ptr == prop) {
                *value = props[i].value;
                return LTD_STYLE_RES_FOUND;
            }
        }
    }
    else {
        ltd_style_prop_t * props = (ltd_style_prop_t *)style->values_and_props + style->prop_cnt * sizeof(ltd_style_value_t);
        uint32_t i;
        for(i = 0; i < style->prop_cnt; i++) {
            if(props[i] == prop) {
                ltd_style_value_t * values = (ltd_style_value_t *)style->values_and_props;
                *value = values[i];
                return LTD_STYLE_RES_FOUND;
            }
        }
    }
    return LTD_STYLE_RES_NOT_FOUND;
}

/**
 * Checks if a style is empty (has no properties)
 * @param style pointer to a style
 * @return true if the style is empty
 */
bool ltd_style_is_empty(const ltd_style_t * style);

/**
 * Tell the group of a property. If the a property from a group is set in a style the (1 << group) bit of style->has_group is set.
 * It allows early skipping the style if the property is not exists in the style at all.
 * @param prop a style property
 * @return the group [0..30] 30 means all the custom properties with index > 120
 */
static inline uint32_t _ltd_style_get_prop_group(ltd_style_prop_t prop)
{
    uint32_t group = prop >> 2;
    if(group > 30) group = 31;    /*The MSB marks all the custom properties*/
    return group;

}

/**
 * Get the flags of a built-in or custom property.
 *
 * @param prop a style property
 * @return the flags of the property
 */
uint8_t _ltd_style_prop_lookup_flags(ltd_style_prop_t prop);


static inline void ltd_style_set_size(ltd_style_t * style, int32_t width, int32_t height)
{
    ltd_style_set_width(style, width);
    ltd_style_set_height(style, height);
}

static inline void ltd_style_set_pad_all(ltd_style_t * style, int32_t value)
{
    ltd_style_set_pad_left(style, value);
    ltd_style_set_pad_right(style, value);
    ltd_style_set_pad_top(style, value);
    ltd_style_set_pad_bottom(style, value);
}

static inline void ltd_style_set_pad_hor(ltd_style_t * style, int32_t value)
{
    ltd_style_set_pad_left(style, value);
    ltd_style_set_pad_right(style, value);
}

static inline void ltd_style_set_pad_ver(ltd_style_t * style, int32_t value)
{
    ltd_style_set_pad_top(style, value);
    ltd_style_set_pad_bottom(style, value);
}

static inline void ltd_style_set_pad_gap(ltd_style_t * style, int32_t value)
{
    ltd_style_set_pad_row(style, value);
    ltd_style_set_pad_column(style, value);
}

static inline void ltd_style_set_transform_scale(ltd_style_t * style, int32_t value)
{
    ltd_style_set_transform_scale_x(style, value);
    ltd_style_set_transform_scale_y(style, value);
}

/**
 * @brief Check if the style property has a specified behavioral flag.
 *
 * Do not pass multiple flags to this function as backwards-compatibility is not guaranteed
 * for that.
 *
 * @param prop Property ID
 * @param flag Flag
 * @return true if the flag is set for this property
 */
static inline bool ltd_style_prop_has_flag(ltd_style_prop_t prop, uint8_t flag)
{
    return _ltd_style_prop_lookup_flags(prop) & flag;
}

/*************************
 *    GLOBAL VARIABLES
 *************************/

extern const ltd_style_prop_t ltd_style_const_prop_id_inv;

/**********************
 *      MACROS
 **********************/

#ifdef CONFIG_USE_ASSERT_STYLE
#  define LTD_ASSERT_STYLE(style_p)                                                                            \
    do {                                                                                                      \
        assert(style_p != NULL, "The style is NULL");                                                  \
        assert(style_p->sentinel == LTD_STYLE_SENTINEL_VALUE, "Style is not initialized or corrupted"); \
    } while(0)
#else
#  define LTD_ASSERT_STYLE(p) do{}while(0)
#endif


typedef enum {
    _LTD_STYLE_STATE_CMP_SAME,           /*The style properties in the 2 states are identical*/
    _LTD_STYLE_STATE_CMP_DIFF_REDRAW,    /*The differences can be shown with a simple redraw*/
    _LTD_STYLE_STATE_CMP_DIFF_DRAW_PAD,  /*The differences can be shown with a simple redraw*/
    _LTD_STYLE_STATE_CMP_DIFF_LAYOUT,    /*The differences can be shown with a simple redraw*/
} _ltd_style_state_cmp_t;

typedef uint32_t ltd_style_selector_t;

struct _ltd_obj_style_t{
    const ltd_style_t * style;
    uint32_t selector : 24;
    uint32_t is_local : 1;
    uint32_t is_trans : 1;
};

typedef struct {
    uint16_t time;
    uint16_t delay;
    ltd_style_selector_t selector;
    ltd_style_prop_t prop;
    ltd_anim_path_cb_t path_cb;
    void * user_data;
} ltd_obj_style_transition_dsc_t;


void _ltd_obj_style_init(void);

void _ltd_obj_style_deinit(void);

/**
 * Add a style to an object.
 * @param obj       pointer to an object
 * @param style     pointer to a style to add
 * @param selector  OR-ed value of parts and state to which the style should be added
 * @example         ltd_obj_add_style(btn, &style_btn, 0); //Default button style
 * @example         ltd_obj_add_style(btn, &btn_red, LTD_STATE_PRESSED); //Overwrite only some colors to red when pressed
 */
void ltd_obj_add_style(ltd_obj_t * obj, const ltd_style_t * style, ltd_style_selector_t selector);

/**
 * Replaces a style of an object, preserving the order of the style stack (local styles and transitions are ignored).
 * @param obj           pointer to an object
 * @param old_style     pointer to a style to replace.
 * @param new_style     pointer to a style to replace the old style with.
 * @param selector      OR-ed values of states and a part to replace only styles with matching selectors. LTD_STATE_ANY and LTD_PART_ANY can be used
 * @example ltd_obj_replace_style(obj, &yellow_style, &blue_style, LTD_PART_ANY | LTD_STATE_ANY); //Replace a specific style
 * @example ltd_obj_replace_style(obj, &yellow_style, &blue_style, LTD_PART_MAIN | LTD_STATE_PRESSED); //Replace a specific style assigned to the main part when it is pressed
 */
bool ltd_obj_replace_style(ltd_obj_t * obj, const ltd_style_t * old_style, const ltd_style_t * new_style, ltd_style_selector_t selector);

/**
 * Remove a style from an object.
 * @param obj       pointer to an object
 * @param style     pointer to a style to remove. Can be NULL to check only the selector
 * @param selector  OR-ed values of states and a part to remove only styles with matching selectors. LTD_STATE_ANY and LTD_PART_ANY can be used
 * @example ltd_obj_remove_style(obj, &style, LTD_PART_ANY | LTD_STATE_ANY); //Remove a specific style
 * @example ltd_obj_remove_style(obj, NULL, LTD_PART_MAIN | LTD_STATE_ANY); //Remove all styles from the main part
 * @example ltd_obj_remove_style(obj, NULL, LTD_PART_ANY | LTD_STATE_ANY); //Remove all styles
 */
void ltd_obj_remove_style(ltd_obj_t * obj, const ltd_style_t * style, ltd_style_selector_t selector);

/**
 * Remove all styles from an object
 * @param obj       pointer to an object
 */
void ltd_obj_remove_style_all(ltd_obj_t * obj);

/**
 * Notify all object if a style is modified
 * @param style     pointer to a style. Only the objects with this style will be notified
 *                  (NULL to notify all objects)
 */
void ltd_obj_report_style_change(ltd_style_t * style);

/**
 * Notify an object and its children about its style is modified.
 * @param obj       pointer to an object
 * @param part      the part whose style was changed. E.g. `LTD_PART_ANY`, `LTD_PART_MAIN`
 * @param prop      `LTD_STYLE_PROP_ANY` or an `LV_STYLE_...` property.
 *                  It is used to optimize what needs to be refreshed.
 *                  `LTD_STYLE_PROP_INV` to perform only a style cache update
 */
void ltd_obj_refresh_style(ltd_obj_t * obj, ltd_part_t part, ltd_style_prop_t prop);

/**
 * Enable or disable automatic style refreshing when a new style is added/removed to/from an object
 * or any other style change happens.
 * @param en        true: enable refreshing; false: disable refreshing
 */
void ltd_obj_enable_style_refresh(bool en);

/**
 * Get the value of a style property. The current state of the object will be considered.
 * Inherited properties will be inherited.
 * If a property is not set a default value will be returned.
 * @param obj       pointer to an object
 * @param part      a part from which the property should be get
 * @param prop      the property to get
 * @return          the value of the property.
 *                  Should be read from the correct field of the `ltd_style_value_t` according to the type of the property.
 */
ltd_style_value_t ltd_obj_get_style_prop(const ltd_obj_t * obj, ltd_part_t part, ltd_style_prop_t prop);

/**
 * Check if an object has a specified style property for a given style selector.
 * @param obj       pointer to an object
 * @param selector  the style selector to be checked, defining the scope of the style to be examined.
 * @param prop      the property to be checked.
 * @return          true if the object has the specified selector and property, false otherwise.
 */
bool ltd_obj_has_style_prop(const ltd_obj_t * obj, ltd_style_selector_t selector, ltd_style_prop_t prop);

/**
 * Set local style property on an object's part and state.
 * @param obj       pointer to an object
 * @param prop      the property
 * @param value     value of the property. The correct element should be set according to the type of the property
 * @param selector  OR-ed value of parts and state for which the style should be set
 */
void ltd_obj_set_local_style_prop(ltd_obj_t * obj, ltd_style_prop_t prop, ltd_style_value_t value, ltd_style_selector_t selector);

ltd_style_res_t ltd_obj_get_local_style_prop(ltd_obj_t * obj, ltd_style_prop_t prop, ltd_style_value_t * value, ltd_style_selector_t selector);

/**
 * Remove a local style property from a part of an object with a given state.
 * @param obj       pointer to an object
 * @param prop      a style property to remove.
 * @param selector  OR-ed value of parts and state for which the style should be removed
 * @return true     the property was found and removed; false: the property was not found
 */
bool ltd_obj_remove_local_style_prop(ltd_obj_t * obj, ltd_style_prop_t prop, ltd_style_selector_t selector);

/**
 * Used internally for color filtering
 */
ltd_style_value_t _ltd_obj_style_apply_color_filter(const ltd_obj_t * obj, uint32_t part, ltd_style_value_t v);

void _ltd_obj_style_create_transition(ltd_obj_t * obj, ltd_part_t part, ltd_state_t prev_state, ltd_state_t new_state, const ltd_obj_style_transition_dsc_t * tr);

/**
 * Used internally to compare the appearance of an object in 2 states
 */
_ltd_style_state_cmp_t _ltd_obj_style_state_compare(ltd_obj_t * obj, ltd_state_t state1, ltd_state_t state2);

/**
 * Fade in an an object and all its children.
 * @param obj       the object to fade in
 * @param time      time of fade
 * @param delay     delay to start the animation
 */
void ltd_obj_fade_in(ltd_obj_t * obj, uint32_t time, uint32_t delay);

/**
 * Fade out an an object and all its children.
 * @param obj       the object to fade out
 * @param time      time of fade
 * @param delay     delay to start the animation
 */
void ltd_obj_fade_out(ltd_obj_t * obj, uint32_t time, uint32_t delay);

static inline ltd_state_t ltd_obj_style_get_selector_state(ltd_style_selector_t selector)
{
    return selector & 0xFFFF;
}

static inline ltd_part_t ltd_obj_style_get_selector_part(ltd_style_selector_t selector)
{
    return selector & 0xFF0000;
}

static inline int32_t ltd_obj_get_style_width(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_WIDTH);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_min_width(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_MIN_WIDTH);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_max_width(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_MAX_WIDTH);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_height(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_HEIGHT);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_min_height(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_MIN_HEIGHT);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_max_height(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_MAX_HEIGHT);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_length(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_LENGTH);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_x(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_X);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_y(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_Y);
    return (int32_t)v.num;
}

static inline ltd_align_t ltd_obj_get_style_align(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_ALIGN);
    return (ltd_align_t)v.num;
}

static inline int32_t ltd_obj_get_style_transform_width(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TRANSFORM_WIDTH);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_transform_height(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TRANSFORM_HEIGHT);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_translate_x(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TRANSLATE_X);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_translate_y(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TRANSLATE_Y);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_transform_scale_x(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TRANSFORM_SCALE_X);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_transform_scale_y(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TRANSFORM_SCALE_Y);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_transform_rotation(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TRANSFORM_ROTATION);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_transform_pivot_x(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TRANSFORM_PIVOT_X);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_transform_pivot_y(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TRANSFORM_PIVOT_Y);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_transform_skew_x(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TRANSFORM_SKEW_X);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_transform_skew_y(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TRANSFORM_SKEW_Y);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_pad_top(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_PAD_TOP);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_pad_bottom(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_PAD_BOTTOM);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_pad_left(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_PAD_LEFT);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_pad_right(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_PAD_RIGHT);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_pad_row(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_PAD_ROW);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_pad_column(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_PAD_COLUMN);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_margin_top(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_MARGIN_TOP);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_margin_bottom(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_MARGIN_BOTTOM);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_margin_left(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_MARGIN_LEFT);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_margin_right(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_MARGIN_RIGHT);
    return (int32_t)v.num;
}

static inline ltd_color_t ltd_obj_get_style_bg_color(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BG_COLOR);
    return v.color;
}

static inline ltd_color_t ltd_obj_get_style_bg_color_filtered(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = _ltd_obj_style_apply_color_filter(obj, part, ltd_obj_get_style_prop(obj, part, LTD_STYLE_BG_COLOR));
    return v.color;
}

static inline ltd_opa_t ltd_obj_get_style_bg_opa(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BG_OPA);
    return (ltd_opa_t)v.num;
}

static inline ltd_color_t ltd_obj_get_style_bg_grad_color(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BG_GRAD_COLOR);
    return v.color;
}

static inline ltd_color_t ltd_obj_get_style_bg_grad_color_filtered(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = _ltd_obj_style_apply_color_filter(obj, part, ltd_obj_get_style_prop(obj, part, LTD_STYLE_BG_GRAD_COLOR));
    return v.color;
}

static inline ltd_grad_dir_t ltd_obj_get_style_bg_grad_dir(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BG_GRAD_DIR);
    return (ltd_grad_dir_t)v.num;
}

static inline int32_t ltd_obj_get_style_bg_main_stop(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BG_MAIN_STOP);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_bg_grad_stop(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BG_GRAD_STOP);
    return (int32_t)v.num;
}

static inline ltd_opa_t ltd_obj_get_style_bg_main_opa(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BG_MAIN_OPA);
    return (ltd_opa_t)v.num;
}

static inline ltd_opa_t ltd_obj_get_style_bg_grad_opa(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BG_GRAD_OPA);
    return (ltd_opa_t)v.num;
}

static inline const ltd_grad_dsc_t * ltd_obj_get_style_bg_grad(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BG_GRAD);
    return (const ltd_grad_dsc_t *)v.ptr;
}

static inline const void * ltd_obj_get_style_bg_image_src(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BG_IMAGE_SRC);
    return (const void *)v.ptr;
}

static inline ltd_opa_t ltd_obj_get_style_bg_image_opa(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BG_IMAGE_OPA);
    return (ltd_opa_t)v.num;
}

static inline ltd_color_t ltd_obj_get_style_bg_image_recolor(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BG_IMAGE_RECOLOR);
    return v.color;
}

static inline ltd_color_t ltd_obj_get_style_bg_image_recolor_filtered(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = _ltd_obj_style_apply_color_filter(obj, part, ltd_obj_get_style_prop(obj, part, LTD_STYLE_BG_IMAGE_RECOLOR));
    return v.color;
}

static inline ltd_opa_t ltd_obj_get_style_bg_image_recolor_opa(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BG_IMAGE_RECOLOR_OPA);
    return (ltd_opa_t)v.num;
}

static inline bool ltd_obj_get_style_bg_image_tiled(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BG_IMAGE_TILED);
    return (bool)v.num;
}

static inline ltd_color_t ltd_obj_get_style_border_color(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BORDER_COLOR);
    return v.color;
}

static inline ltd_color_t ltd_obj_get_style_border_color_filtered(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = _ltd_obj_style_apply_color_filter(obj, part, ltd_obj_get_style_prop(obj, part, LTD_STYLE_BORDER_COLOR));
    return v.color;
}

static inline ltd_opa_t ltd_obj_get_style_border_opa(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BORDER_OPA);
    return (ltd_opa_t)v.num;
}

static inline int32_t ltd_obj_get_style_border_width(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BORDER_WIDTH);
    return (int32_t)v.num;
}

static inline ltd_border_side_t ltd_obj_get_style_border_side(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BORDER_SIDE);
    return (ltd_border_side_t)v.num;
}

static inline bool ltd_obj_get_style_border_post(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BORDER_POST);
    return (bool)v.num;
}

static inline int32_t ltd_obj_get_style_outline_width(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_OUTLINE_WIDTH);
    return (int32_t)v.num;
}

static inline ltd_color_t ltd_obj_get_style_outline_color(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_OUTLINE_COLOR);
    return v.color;
}

static inline ltd_color_t ltd_obj_get_style_outline_color_filtered(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = _ltd_obj_style_apply_color_filter(obj, part, ltd_obj_get_style_prop(obj, part, LTD_STYLE_OUTLINE_COLOR));
    return v.color;
}

static inline ltd_opa_t ltd_obj_get_style_outline_opa(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_OUTLINE_OPA);
    return (ltd_opa_t)v.num;
}

static inline int32_t ltd_obj_get_style_outline_pad(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_OUTLINE_PAD);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_shadow_width(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_SHADOW_WIDTH);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_shadow_offset_x(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_SHADOW_OFFSET_X);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_shadow_offset_y(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_SHADOW_OFFSET_Y);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_shadow_spread(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_SHADOW_SPREAD);
    return (int32_t)v.num;
}

static inline ltd_color_t ltd_obj_get_style_shadow_color(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_SHADOW_COLOR);
    return v.color;
}

static inline ltd_color_t ltd_obj_get_style_shadow_color_filtered(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = _ltd_obj_style_apply_color_filter(obj, part, ltd_obj_get_style_prop(obj, part, LTD_STYLE_SHADOW_COLOR));
    return v.color;
}

static inline ltd_opa_t ltd_obj_get_style_shadow_opa(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_SHADOW_OPA);
    return (ltd_opa_t)v.num;
}

static inline ltd_opa_t ltd_obj_get_style_image_opa(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_IMAGE_OPA);
    return (ltd_opa_t)v.num;
}

static inline ltd_color_t ltd_obj_get_style_image_recolor(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_IMAGE_RECOLOR);
    return v.color;
}

static inline ltd_color_t ltd_obj_get_style_image_recolor_filtered(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = _ltd_obj_style_apply_color_filter(obj, part, ltd_obj_get_style_prop(obj, part, LTD_STYLE_IMAGE_RECOLOR));
    return v.color;
}

static inline ltd_opa_t ltd_obj_get_style_image_recolor_opa(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_IMAGE_RECOLOR_OPA);
    return (ltd_opa_t)v.num;
}

static inline int32_t ltd_obj_get_style_line_width(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_LINE_WIDTH);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_line_dash_width(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_LINE_DASH_WIDTH);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_line_dash_gap(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_LINE_DASH_GAP);
    return (int32_t)v.num;
}

static inline bool ltd_obj_get_style_line_rounded(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_LINE_ROUNDED);
    return (bool)v.num;
}

static inline ltd_color_t ltd_obj_get_style_line_color(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_LINE_COLOR);
    return v.color;
}

static inline ltd_color_t ltd_obj_get_style_line_color_filtered(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = _ltd_obj_style_apply_color_filter(obj, part, ltd_obj_get_style_prop(obj, part, LTD_STYLE_LINE_COLOR));
    return v.color;
}

static inline ltd_opa_t ltd_obj_get_style_line_opa(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_LINE_OPA);
    return (ltd_opa_t)v.num;
}

static inline int32_t ltd_obj_get_style_arc_width(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_ARC_WIDTH);
    return (int32_t)v.num;
}

static inline bool ltd_obj_get_style_arc_rounded(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_ARC_ROUNDED);
    return (bool)v.num;
}

static inline ltd_color_t ltd_obj_get_style_arc_color(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_ARC_COLOR);
    return v.color;
}

static inline ltd_color_t ltd_obj_get_style_arc_color_filtered(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = _ltd_obj_style_apply_color_filter(obj, part, ltd_obj_get_style_prop(obj, part, LTD_STYLE_ARC_COLOR));
    return v.color;
}

static inline ltd_opa_t ltd_obj_get_style_arc_opa(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_ARC_OPA);
    return (ltd_opa_t)v.num;
}

static inline const void * ltd_obj_get_style_arc_image_src(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_ARC_IMAGE_SRC);
    return (const void *)v.ptr;
}

static inline ltd_color_t ltd_obj_get_style_text_color(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TEXT_COLOR);
    return v.color;
}

static inline ltd_color_t ltd_obj_get_style_text_color_filtered(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = _ltd_obj_style_apply_color_filter(obj, part, ltd_obj_get_style_prop(obj, part, LTD_STYLE_TEXT_COLOR));
    return v.color;
}

static inline ltd_opa_t ltd_obj_get_style_text_opa(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TEXT_OPA);
    return (ltd_opa_t)v.num;
}

static inline const ltd_font_t * ltd_obj_get_style_text_font(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TEXT_FONT);
    return (const ltd_font_t *)v.ptr;
}

static inline int32_t ltd_obj_get_style_text_letter_space(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TEXT_LETTER_SPACE);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_text_line_space(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TEXT_LINE_SPACE);
    return (int32_t)v.num;
}

static inline ltd_text_decor_t ltd_obj_get_style_text_decor(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TEXT_DECOR);
    return (ltd_text_decor_t)v.num;
}

static inline ltd_text_align_t ltd_obj_get_style_text_align(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TEXT_ALIGN);
    return (ltd_text_align_t)v.num;
}

static inline int32_t ltd_obj_get_style_radius(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_RADIUS);
    return (int32_t)v.num;
}

static inline bool ltd_obj_get_style_clip_corner(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_CLIP_CORNER);
    return (bool)v.num;
}

static inline ltd_opa_t ltd_obj_get_style_opa(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_OPA);
    return (ltd_opa_t)v.num;
}

static inline ltd_opa_t ltd_obj_get_style_opa_layered(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_OPA_LAYERED);
    return (ltd_opa_t)v.num;
}

static inline const ltd_color_filter_dsc_t * ltd_obj_get_style_color_filter_dsc(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_COLOR_FILTER_DSC);
    return (const ltd_color_filter_dsc_t *)v.ptr;
}

static inline ltd_opa_t ltd_obj_get_style_color_filter_opa(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_COLOR_FILTER_OPA);
    return (ltd_opa_t)v.num;
}

static inline const ltd_anim_t * ltd_obj_get_style_anim(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_ANIM);
    return (const ltd_anim_t *)v.ptr;
}

static inline uint32_t ltd_obj_get_style_anim_duration(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_ANIM_DURATION);
    return (uint32_t)v.num;
}

static inline const ltd_style_transition_dsc_t* ltd_obj_get_style_transition(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_TRANSITION);
    return (const ltd_style_transition_dsc_t *)v.ptr;
}

static inline ltd_blend_mode_t ltd_obj_get_style_blend_mode(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BLEND_MODE);
    return (ltd_blend_mode_t)v.num;
}

static inline uint16_t ltd_obj_get_style_layout(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_LAYOUT);
    return (uint16_t)v.num;
}

static inline ltd_base_dir_t ltd_obj_get_style_base_dir(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_BASE_DIR);
    return (ltd_base_dir_t)v.num;
}

#ifdef CONFIG_USE_FLEX

static inline ltd_flex_flow_t ltd_obj_get_style_flex_flow(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_FLEX_FLOW);
    return (ltd_flex_flow_t)v.num;
}

static inline ltd_flex_align_t ltd_obj_get_style_flex_main_place(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_FLEX_MAIN_PLACE);
    return (ltd_flex_align_t)v.num;
}

static inline ltd_flex_align_t ltd_obj_get_style_flex_cross_place(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_FLEX_CROSS_PLACE);
    return (ltd_flex_align_t)v.num;
}

static inline ltd_flex_align_t ltd_obj_get_style_flex_track_place(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_FLEX_TRACK_PLACE);
    return (ltd_flex_align_t)v.num;
}

static inline uint8_t ltd_obj_get_style_flex_grow(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_FLEX_GROW);
    return (uint8_t)v.num;
}

#endif /*CONFIG_USE_FLEX*/

#ifdef CONFIG_USE_GRID

static inline const int32_t * ltd_obj_get_style_grid_column_dsc_array(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_GRID_COLUMN_DSC_ARRAY);
    return (const int32_t *)v.ptr;
}

static inline ltd_grid_align_t ltd_obj_get_style_grid_column_align(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_GRID_COLUMN_ALIGN);
    return (ltd_grid_align_t)v.num;
}

static inline const int32_t * ltd_obj_get_style_grid_row_dsc_array(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_GRID_ROW_DSC_ARRAY);
    return (const int32_t *)v.ptr;
}

static inline ltd_grid_align_t ltd_obj_get_style_grid_row_align(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_GRID_ROW_ALIGN);
    return (ltd_grid_align_t)v.num;
}

static inline int32_t ltd_obj_get_style_grid_cell_column_pos(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_GRID_CELL_COLUMN_POS);
    return (int32_t)v.num;
}

static inline ltd_grid_align_t ltd_obj_get_style_grid_cell_x_align(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_GRID_CELL_X_ALIGN);
    return (ltd_grid_align_t)v.num;
}

static inline int32_t ltd_obj_get_style_grid_cell_column_span(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_GRID_CELL_COLUMN_SPAN);
    return (int32_t)v.num;
}

static inline int32_t ltd_obj_get_style_grid_cell_row_pos(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_GRID_CELL_ROW_POS);
    return (int32_t)v.num;
}

static inline ltd_grid_align_t ltd_obj_get_style_grid_cell_y_align(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_GRID_CELL_Y_ALIGN);
    return (ltd_grid_align_t)v.num;
}

static inline int32_t ltd_obj_get_style_grid_cell_row_span(const ltd_obj_t * obj, uint32_t part)
{
    ltd_style_value_t v = ltd_obj_get_style_prop(obj, part, LTD_STYLE_GRID_CELL_ROW_SPAN);
    return (int32_t)v.num;
}

#endif /*CONFIG_USE_GRID*/

void ltd_obj_set_style_width(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_min_width(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_max_width(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_height(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_min_height(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_max_height(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_length(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_x(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_y(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_align(ltd_obj_t * obj, ltd_align_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_transform_width(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_transform_height(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_translate_x(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_translate_y(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_transform_scale_x(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_transform_scale_y(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_transform_rotation(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_transform_pivot_x(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_transform_pivot_y(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_transform_skew_x(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_transform_skew_y(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_pad_top(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_pad_bottom(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_pad_left(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_pad_right(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_pad_row(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_pad_column(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_margin_top(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_margin_bottom(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_margin_left(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_margin_right(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_bg_color(ltd_obj_t * obj, ltd_color_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_bg_opa(ltd_obj_t * obj, ltd_opa_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_bg_grad_color(ltd_obj_t * obj, ltd_color_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_bg_grad_dir(ltd_obj_t * obj, ltd_grad_dir_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_bg_main_stop(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_bg_grad_stop(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_bg_main_opa(ltd_obj_t * obj, ltd_opa_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_bg_grad_opa(ltd_obj_t * obj, ltd_opa_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_bg_grad(ltd_obj_t * obj, const ltd_grad_dsc_t * value, ltd_style_selector_t selector);

void ltd_obj_set_style_bg_image_src(ltd_obj_t * obj, const void * value, ltd_style_selector_t selector);

void ltd_obj_set_style_bg_image_opa(ltd_obj_t * obj, ltd_opa_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_bg_image_recolor(ltd_obj_t * obj, ltd_color_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_bg_image_recolor_opa(ltd_obj_t * obj, ltd_opa_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_bg_image_tiled(ltd_obj_t * obj, bool value, ltd_style_selector_t selector);

void ltd_obj_set_style_border_color(ltd_obj_t * obj, ltd_color_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_border_opa(ltd_obj_t * obj, ltd_opa_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_border_width(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_border_side(ltd_obj_t * obj, ltd_border_side_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_border_post(ltd_obj_t * obj, bool value, ltd_style_selector_t selector);

void ltd_obj_set_style_outline_width(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_outline_color(ltd_obj_t * obj, ltd_color_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_outline_opa(ltd_obj_t * obj, ltd_opa_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_outline_pad(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_shadow_width(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_shadow_offset_x(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_shadow_offset_y(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_shadow_spread(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_shadow_color(ltd_obj_t * obj, ltd_color_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_shadow_opa(ltd_obj_t * obj, ltd_opa_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_image_opa(ltd_obj_t * obj, ltd_opa_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_image_recolor(ltd_obj_t * obj, ltd_color_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_image_recolor_opa(ltd_obj_t * obj, ltd_opa_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_line_width(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_line_dash_width(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_line_dash_gap(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_line_rounded(ltd_obj_t * obj, bool value, ltd_style_selector_t selector);

void ltd_obj_set_style_line_color(ltd_obj_t * obj, ltd_color_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_line_opa(ltd_obj_t * obj, ltd_opa_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_arc_width(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_arc_rounded(ltd_obj_t * obj, bool value, ltd_style_selector_t selector);

void ltd_obj_set_style_arc_color(ltd_obj_t * obj, ltd_color_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_arc_opa(ltd_obj_t * obj, ltd_opa_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_arc_image_src(ltd_obj_t * obj, const void * value, ltd_style_selector_t selector);

void ltd_obj_set_style_text_color(ltd_obj_t * obj, ltd_color_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_text_opa(ltd_obj_t * obj, ltd_opa_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_text_font(ltd_obj_t * obj, const ltd_font_t * value, ltd_style_selector_t selector);

void ltd_obj_set_style_text_letter_space(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_text_line_space(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_text_decor(ltd_obj_t * obj, ltd_text_decor_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_text_align(ltd_obj_t * obj, ltd_text_align_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_radius(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_clip_corner(ltd_obj_t * obj, bool value, ltd_style_selector_t selector);

void ltd_obj_set_style_opa(ltd_obj_t * obj, ltd_opa_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_opa_layered(ltd_obj_t * obj, ltd_opa_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_color_filter_dsc(ltd_obj_t * obj, const ltd_color_filter_dsc_t * value, ltd_style_selector_t selector);

void ltd_obj_set_style_color_filter_opa(ltd_obj_t * obj, ltd_opa_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_anim(ltd_obj_t * obj, const ltd_anim_t * value, ltd_style_selector_t selector);

void ltd_obj_set_style_anim_duration(ltd_obj_t * obj, uint32_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_transition(ltd_obj_t * obj, const ltd_style_transition_dsc_t * value, ltd_style_selector_t selector);

void ltd_obj_set_style_blend_mode(ltd_obj_t * obj, ltd_blend_mode_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_layout(ltd_obj_t * obj, uint16_t value, ltd_style_selector_t selector);

void ltd_obj_set_style_base_dir(ltd_obj_t * obj, ltd_base_dir_t value, ltd_style_selector_t selector);

#ifdef CONFIG_USE_FLEX
    void ltd_obj_set_style_flex_flow(ltd_obj_t * obj, ltd_flex_flow_t value, ltd_style_selector_t selector);
    
    void ltd_obj_set_style_flex_main_place(ltd_obj_t * obj, ltd_flex_align_t value, ltd_style_selector_t selector);
    
    void ltd_obj_set_style_flex_cross_place(ltd_obj_t * obj, ltd_flex_align_t value, ltd_style_selector_t selector);
    
    void ltd_obj_set_style_flex_track_place(ltd_obj_t * obj, ltd_flex_align_t value, ltd_style_selector_t selector);
    
    void ltd_obj_set_style_flex_grow(ltd_obj_t * obj, uint8_t value, ltd_style_selector_t selector);
#endif /*CONFIG_USE_FLEX*/

#ifdef CONFIG_USE_GRID
    void ltd_obj_set_style_grid_column_dsc_array(ltd_obj_t * obj, const int32_t * value, ltd_style_selector_t selector);
    
    void ltd_obj_set_style_grid_column_align(ltd_obj_t * obj, ltd_grid_align_t value, ltd_style_selector_t selector);
    
    void ltd_obj_set_style_grid_row_dsc_array(ltd_obj_t * obj, const int32_t * value, ltd_style_selector_t selector);
    
    void ltd_obj_set_style_grid_row_align(ltd_obj_t * obj, ltd_grid_align_t value, ltd_style_selector_t selector);
    
    void ltd_obj_set_style_grid_cell_column_pos(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);
    
    void ltd_obj_set_style_grid_cell_x_align(ltd_obj_t * obj, ltd_grid_align_t value, ltd_style_selector_t selector);
    
    void ltd_obj_set_style_grid_cell_column_span(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);
    
    void ltd_obj_set_style_grid_cell_row_pos(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);
    
    void ltd_obj_set_style_grid_cell_y_align(ltd_obj_t * obj, ltd_grid_align_t value, ltd_style_selector_t selector);
    
    void ltd_obj_set_style_grid_cell_row_span(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector);
#endif /*CONFIG_USE_GRID*/


static inline void ltd_obj_set_style_pad_all(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector)
{
    ltd_obj_set_style_pad_left(obj, value, selector);
    ltd_obj_set_style_pad_right(obj, value, selector);
    ltd_obj_set_style_pad_top(obj, value, selector);
    ltd_obj_set_style_pad_bottom(obj, value, selector);
}

static inline void ltd_obj_set_style_pad_hor(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector)
{
    ltd_obj_set_style_pad_left(obj, value, selector);
    ltd_obj_set_style_pad_right(obj, value, selector);
}

static inline void ltd_obj_set_style_pad_ver(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector)
{
    ltd_obj_set_style_pad_top(obj, value, selector);
    ltd_obj_set_style_pad_bottom(obj, value, selector);
}

static inline void ltd_obj_set_style_margin_all(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector)
{
    ltd_obj_set_style_margin_left(obj, value, selector);
    ltd_obj_set_style_margin_right(obj, value, selector);
    ltd_obj_set_style_margin_top(obj, value, selector);
    ltd_obj_set_style_margin_bottom(obj, value, selector);
}

static inline void ltd_obj_set_style_margin_hor(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector)
{
    ltd_obj_set_style_margin_left(obj, value, selector);
    ltd_obj_set_style_margin_right(obj, value, selector);
}

static inline void ltd_obj_set_style_margin_ver(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector)
{
    ltd_obj_set_style_margin_top(obj, value, selector);
    ltd_obj_set_style_margin_bottom(obj, value, selector);
}

static inline void ltd_obj_set_style_pad_gap(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector)
{
    ltd_obj_set_style_pad_row(obj, value, selector);
    ltd_obj_set_style_pad_column(obj, value, selector);
}

static inline void ltd_obj_set_style_size(ltd_obj_t * obj, int32_t width, int32_t height, ltd_style_selector_t selector)
{
    ltd_obj_set_style_width(obj, width, selector);
    ltd_obj_set_style_height(obj, height, selector);
}

static inline void ltd_obj_set_style_transform_scale(ltd_obj_t * obj, int32_t value, ltd_style_selector_t selector)
{
    ltd_obj_set_style_transform_scale_x(obj, value, selector);
    ltd_obj_set_style_transform_scale_y(obj, value, selector);
}

static inline int32_t ltd_obj_get_style_space_left(const ltd_obj_t * obj, uint32_t part)
{
    int32_t padding = ltd_obj_get_style_pad_left(obj, part);
    int32_t border_width = ltd_obj_get_style_border_width(obj, part);
    ltd_border_side_t border_side = ltd_obj_get_style_border_side(obj, part);
    return (border_side & LTD_BORDER_SIDE_LEFT) ? padding + border_width : padding;
}

static inline int32_t ltd_obj_get_style_space_right(const ltd_obj_t * obj, uint32_t part)
{
    int32_t padding = ltd_obj_get_style_pad_right(obj, part);
    int32_t border_width = ltd_obj_get_style_border_width(obj, part);
    ltd_border_side_t border_side = ltd_obj_get_style_border_side(obj, part);
    return (border_side & LTD_BORDER_SIDE_RIGHT) ? padding + border_width : padding;
}

static inline int32_t ltd_obj_get_style_space_top(const ltd_obj_t * obj, uint32_t part)
{
    int32_t padding = ltd_obj_get_style_pad_top(obj, part);
    int32_t border_width = ltd_obj_get_style_border_width(obj, part);
    ltd_border_side_t border_side = ltd_obj_get_style_border_side(obj, part);
    return (border_side & LTD_BORDER_SIDE_TOP) ? padding + border_width : padding;
}

static inline int32_t ltd_obj_get_style_space_bottom(const ltd_obj_t * obj, uint32_t part)
{
    int32_t padding = ltd_obj_get_style_pad_bottom(obj, part);
    int32_t border_width = ltd_obj_get_style_border_width(obj, part);
    ltd_border_side_t border_side = ltd_obj_get_style_border_side(obj, part);
    return (border_side & LTD_BORDER_SIDE_BOTTOM) ? padding + border_width : padding;
}

ltd_text_align_t ltd_obj_calculate_style_text_align(const ltd_obj_t * obj, ltd_part_t part, const char * txt);

static inline int32_t ltd_obj_get_style_transform_scale_x_safe(const ltd_obj_t * obj, uint32_t part)
{
    int16_t zoom = ltd_obj_get_style_transform_scale_x(obj, part);
    return zoom != 0 ? zoom : 1;
}

static inline int32_t ltd_obj_get_style_transform_scale_y_safe(const ltd_obj_t * obj, uint32_t part)
{
    int16_t zoom = ltd_obj_get_style_transform_scale_y(obj, part);
    return zoom != 0 ? zoom : 1;
}

/**
 * Get the `opa` style property from all parents and multiply and `>> 8` them.
 * @param obj       the object whose opacity should be get
 * @param part      the part whose opacity should be get. Non-MAIN parts will consider the `opa` of the MAIN part too
 * @return          the final opacity considering the parents' opacity too
 */
ltd_opa_t ltd_obj_get_style_opa_recursive(const ltd_obj_t * obj, ltd_part_t part);


#ifdef __cplusplus
} /*extern "C"*/
#endif


