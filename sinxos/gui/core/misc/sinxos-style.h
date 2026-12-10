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
#include "sinxos/gui/core/font/sinxos-font.h"
#include "sinxos/gui/core/misc/sinxos-color.h"
#include "sinxos/gui/core/misc/sinxos-area.h"
#include "sinxos/gui/core/misc/sinxos-anim.h"
#include "sinxos/gui/core/misc/sinxos-misc-text.h"
#include "sinxos/gui/core/misc/sinxos-gui-types.h"
#include "sinxos/gui/core/misc/sinxos-bidi.h"
#include "sinxos/gui/controls/sinxos-layout.h"

#define SINXOS_STYLE_SENTINEL_VALUE     0xAABBCCDD

/**
 * Flags for style behavior
 *
 * The rest of the flags will have _FLAG added to their name in v9.
 */
#define SINXOS_STYLE_PROP_FLAG_NONE                     (0)
#define SINXOS_STYLE_PROP_FLAG_INHERITABLE              (1 << 0)  /*Inherited*/
#define SINXOS_STYLE_PROP_FLAG_EXT_DRAW_UPDATE          (1 << 1)  /*Requires ext. draw size update when changed*/
#define SINXOS_STYLE_PROP_FLAG_LAYOUT_UPDATE            (1 << 2)  /*Requires layout update when changed*/
#define SINXOS_STYLE_PROP_FLAG_PARENT_LAYOUT_UPDATE     (1 << 3)  /*Requires layout update on parent when changed*/
#define SINXOS_STYLE_PROP_FLAG_LAYER_UPDATE             (1 << 4)  /*Affects layer handling*/
#define SINXOS_STYLE_PROP_FLAG_TRANSFORM                (1 << 5)  /*Affects the object's transformation*/
#define SINXOS_STYLE_PROP_FLAG_ALL                      (0x3F)    /*Indicating all flags*/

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
} sinxos_style_t;

/**
 * Other constants
 */
#define SINXOS_SCALE_NONE            256        /*Value for not zooming the image*/
SINXOS_EXPORT_CONST_INT(SINXOS_SCALE_NONE);

// *INDENT-OFF*
#ifdef CONFIG_USE_ASSERT_STYLE
#define SINXOS_STYLE_CONST_INIT(var_name, prop_array)                       \
    const sinxos_style_t var_name = {                                       \
        .sentinel = SINXOS_STYLE_SENTINEL_VALUE,                            \
        .values_and_props = (void*)prop_array,                                      \
        .has_group = 0xFFFFFFFF,                                        \
        .prop_cnt = 255                                               \
    }
#else
#define SINXOS_STYLE_CONST_INIT(var_name, prop_array)                       \
    const sinxos_style_t var_name = {                                       \
        .values_and_props = prop_array,                                      \
        .has_group = 0xFFFFFFFF,                                        \
        .prop_cnt = 255,                                               \
    }
#endif

#define SINXOS_STYLE_CONST_PROPS_END { .prop_ptr = NULL, .value = { .num = 0 } }


/**
 * Possible options how to blend opaque drawings
 */
enum _sinxos_blend_mode_t{
    SINXOS_BLEND_MODE_NORMAL,     /**< Simply mix according to the opacity value*/
    SINXOS_BLEND_MODE_ADDITIVE,   /**< Add the respective color channels*/
    SINXOS_BLEND_MODE_SUBTRACTIVE,/**< Subtract the foreground from the background*/
    SINXOS_BLEND_MODE_MULTIPLY,   /**< Multiply the foreground and background*/
};

/**
 * Some options to apply decorations on texts.
 * 'OR'ed values can be used.
 */
enum _sinxos_text_decor_t {
    SINXOS_TEXT_DECOR_NONE          = 0x00,
    SINXOS_TEXT_DECOR_UNDERLINE     = 0x01,
    SINXOS_TEXT_DECOR_STRIKETHROUGH = 0x02,
};

/**
 * Selects on which sides border should be drawn
 * 'OR'ed values can be used.
 */
enum _sinxos_border_side_t {
    SINXOS_BORDER_SIDE_NONE     = 0x00,
    SINXOS_BORDER_SIDE_BOTTOM   = 0x01,
    SINXOS_BORDER_SIDE_TOP      = 0x02,
    SINXOS_BORDER_SIDE_LEFT     = 0x04,
    SINXOS_BORDER_SIDE_RIGHT    = 0x08,
    SINXOS_BORDER_SIDE_FULL     = 0x0F,
    SINXOS_BORDER_SIDE_INTERNAL = 0x10, /**< FOR matrix-like objects (e.g. Button matrix)*/
};

typedef uint8_t sinxos_border_side_t;

/**
 * The direction of the gradient.
 */
enum _sinxos_grad_dir_t {
    SINXOS_GRAD_DIR_NONE, /**< No gradient (the `grad_color` property is ignored)*/
    SINXOS_GRAD_DIR_VER,  /**< Vertical (top to bottom) gradient*/
    SINXOS_GRAD_DIR_HOR,  /**< Horizontal (left to right) gradient*/
};

typedef uint8_t sinxos_grad_dir_t;

/** A gradient stop definition.
 *  This matches a color and a position in a virtual 0-255 scale.
 */
typedef struct {
    sinxos_color_t color;   /**< The stop color */
    sinxos_opa_t   opa;     /**< The opacity of the color*/
    uint8_t    frac;    /**< The stop position in 1/255 unit */
} sinxos_gradient_stop_t;

/** A descriptor of a gradient. */
struct _sinxos_grad_dsc_t{
    sinxos_gradient_stop_t   stops[2]; /**< A gradient stop array */
    uint8_t              stops_count;                  /**< The number of used stops in the array */
    sinxos_grad_dir_t        dir : 3;                      /**< The gradient direction.
                                                        * Any of SINXOS_GRAD_DIR_HOR, SINXOS_GRAD_DIR_VER, SINXOS_GRAD_DIR_NONE */
};

/**
 * A common type to handle all the property types in the same way.
 */
typedef union _sinxos_style_value_t{
    int32_t num;         /**< Number integer number (opacity, enums, booleans or "normal" numbers)*/
    const void * ptr;    /**< Constant pointers  (font, cone text, etc)*/
    sinxos_color_t color;    /**< Colors*/
}sinxos_style_value_t;

/**
 * Enumeration of all built in style properties
 *
 * Props are split into groups of 16. When adding a new prop to a group, ensure it does not overflow into the next one.
 */
enum _sinxos_style_prop_t {
    SINXOS_STYLE_PROP_INV               = 0,

    /*Group 0*/
    SINXOS_STYLE_WIDTH                  = 1,
    SINXOS_STYLE_HEIGHT                 = 2,
    SINXOS_STYLE_LENGTH                 = 3,

    SINXOS_STYLE_MIN_WIDTH              = 4,
    SINXOS_STYLE_MAX_WIDTH              = 5,
    SINXOS_STYLE_MIN_HEIGHT             = 6,
    SINXOS_STYLE_MAX_HEIGHT             = 7,

    SINXOS_STYLE_X                      = 8,
    SINXOS_STYLE_Y                      = 9,
    SINXOS_STYLE_ALIGN                  = 10,

    SINXOS_STYLE_RADIUS                 = 12,

    /*Group 1*/
    SINXOS_STYLE_PAD_TOP                = 16,
    SINXOS_STYLE_PAD_BOTTOM             = 17,
    SINXOS_STYLE_PAD_LEFT               = 18,
    SINXOS_STYLE_PAD_RIGHT              = 19,

    SINXOS_STYLE_PAD_ROW                = 20,
    SINXOS_STYLE_PAD_COLUMN             = 21,
    SINXOS_STYLE_LAYOUT                 = 22,

    SINXOS_STYLE_MARGIN_TOP             = 24,
    SINXOS_STYLE_MARGIN_BOTTOM          = 25,
    SINXOS_STYLE_MARGIN_LEFT            = 26,
    SINXOS_STYLE_MARGIN_RIGHT           = 27,

    /*Group 2*/
    SINXOS_STYLE_BG_COLOR               = 28,
    SINXOS_STYLE_BG_OPA                 = 29,

    SINXOS_STYLE_BG_GRAD_DIR            = 32,
    SINXOS_STYLE_BG_MAIN_STOP           = 33,
    SINXOS_STYLE_BG_GRAD_STOP           = 34,
    SINXOS_STYLE_BG_GRAD_COLOR          = 35,

    SINXOS_STYLE_BG_MAIN_OPA            = 36,
    SINXOS_STYLE_BG_GRAD_OPA            = 37,
    SINXOS_STYLE_BG_GRAD                = 38,
    SINXOS_STYLE_BASE_DIR               = 39,

    SINXOS_STYLE_BG_IMAGE_SRC             = 40,
    SINXOS_STYLE_BG_IMAGE_OPA             = 41,
    SINXOS_STYLE_BG_IMAGE_RECOLOR         = 42,
    SINXOS_STYLE_BG_IMAGE_RECOLOR_OPA     = 43,

    SINXOS_STYLE_BG_IMAGE_TILED           = 44,
    SINXOS_STYLE_CLIP_CORNER            = 45,

    /*Group 3*/
    SINXOS_STYLE_BORDER_WIDTH           = 48,
    SINXOS_STYLE_BORDER_COLOR           = 49,
    SINXOS_STYLE_BORDER_OPA             = 50,

    SINXOS_STYLE_BORDER_SIDE            = 52,
    SINXOS_STYLE_BORDER_POST            = 53,

    SINXOS_STYLE_OUTLINE_WIDTH          = 56,
    SINXOS_STYLE_OUTLINE_COLOR          = 57,
    SINXOS_STYLE_OUTLINE_OPA            = 58,
    SINXOS_STYLE_OUTLINE_PAD            = 59,

    /*Group 4*/
    SINXOS_STYLE_SHADOW_WIDTH           = 60,
    SINXOS_STYLE_SHADOW_COLOR           = 61,
    SINXOS_STYLE_SHADOW_OPA             = 62,

    SINXOS_STYLE_SHADOW_OFFSET_X        = 64,
    SINXOS_STYLE_SHADOW_OFFSET_Y        = 65,
    SINXOS_STYLE_SHADOW_SPREAD          = 66,

    SINXOS_STYLE_IMAGE_OPA                = 68,
    SINXOS_STYLE_IMAGE_RECOLOR            = 69,
    SINXOS_STYLE_IMAGE_RECOLOR_OPA        = 70,

    SINXOS_STYLE_LINE_WIDTH             = 72,
    SINXOS_STYLE_LINE_DASH_WIDTH        = 73,
    SINXOS_STYLE_LINE_DASH_GAP          = 74,
    SINXOS_STYLE_LINE_ROUNDED           = 75,
    SINXOS_STYLE_LINE_COLOR             = 76,
    SINXOS_STYLE_LINE_OPA               = 77,

    /*Group 5*/
    SINXOS_STYLE_ARC_WIDTH              = 80,
    SINXOS_STYLE_ARC_ROUNDED            = 81,
    SINXOS_STYLE_ARC_COLOR              = 82,
    SINXOS_STYLE_ARC_OPA                = 83,
    SINXOS_STYLE_ARC_IMAGE_SRC            = 84,

    SINXOS_STYLE_TEXT_COLOR             = 88,
    SINXOS_STYLE_TEXT_OPA               = 89,
    SINXOS_STYLE_TEXT_FONT              = 90,

    SINXOS_STYLE_TEXT_LETTER_SPACE      = 91,
    SINXOS_STYLE_TEXT_LINE_SPACE        = 92,
    SINXOS_STYLE_TEXT_DECOR             = 93,
    SINXOS_STYLE_TEXT_ALIGN             = 94,

    SINXOS_STYLE_OPA                    = 95,
    SINXOS_STYLE_OPA_LAYERED            = 96,
    SINXOS_STYLE_COLOR_FILTER_DSC       = 97,
    SINXOS_STYLE_COLOR_FILTER_OPA       = 98,
    SINXOS_STYLE_ANIM                   = 99,
    SINXOS_STYLE_ANIM_DURATION          = 100,
    SINXOS_STYLE_TRANSITION             = 102,
    SINXOS_STYLE_BLEND_MODE             = 103,
    SINXOS_STYLE_TRANSFORM_WIDTH        = 104,
    SINXOS_STYLE_TRANSFORM_HEIGHT       = 105,
    SINXOS_STYLE_TRANSLATE_X            = 106,
    SINXOS_STYLE_TRANSLATE_Y            = 107,
    SINXOS_STYLE_TRANSFORM_SCALE_X      = 108,
    SINXOS_STYLE_TRANSFORM_SCALE_Y      = 109,
    SINXOS_STYLE_TRANSFORM_ROTATION     = 110,
    SINXOS_STYLE_TRANSFORM_PIVOT_X      = 111,
    SINXOS_STYLE_TRANSFORM_PIVOT_Y      = 112,
    SINXOS_STYLE_TRANSFORM_SKEW_X       = 113,
    SINXOS_STYLE_TRANSFORM_SKEW_Y       = 114,

#ifdef CONFIG_USE_FLEX
    SINXOS_STYLE_FLEX_FLOW              = 115,
    SINXOS_STYLE_FLEX_MAIN_PLACE        = 116,
    SINXOS_STYLE_FLEX_CROSS_PLACE       = 117,
    SINXOS_STYLE_FLEX_TRACK_PLACE       = 118,
    SINXOS_STYLE_FLEX_GROW              = 119,
#endif

#ifdef CONFIG_USE_GRID
    SINXOS_STYLE_GRID_COLUMN_ALIGN      = 120,
    SINXOS_STYLE_GRID_ROW_ALIGN         = 121,
    SINXOS_STYLE_GRID_ROW_DSC_ARRAY     = 122,
    SINXOS_STYLE_GRID_COLUMN_DSC_ARRAY  = 123,
    SINXOS_STYLE_GRID_CELL_COLUMN_POS   = 124,
    SINXOS_STYLE_GRID_CELL_COLUMN_SPAN  = 125,
    SINXOS_STYLE_GRID_CELL_X_ALIGN      = 126,
    SINXOS_STYLE_GRID_CELL_ROW_POS      = 127,
    SINXOS_STYLE_GRID_CELL_ROW_SPAN     = 128,
    SINXOS_STYLE_GRID_CELL_Y_ALIGN      = 129,
#endif

    _SINXOS_STYLE_LAST_BUILT_IN_PROP     = 130,

    _SINXOS_STYLE_NUM_BUILT_IN_PROPS     = _SINXOS_STYLE_LAST_BUILT_IN_PROP + 1,

    SINXOS_STYLE_PROP_ANY                = 0xFF,
    _SINXOS_STYLE_PROP_CONST             = 0xFF /* magic value for const styles */
};

typedef uint8_t sinxos_style_prop_t;

enum _sinxos_style_res_t {
    SINXOS_STYLE_RES_NOT_FOUND,
    SINXOS_STYLE_RES_FOUND,
};

typedef uint8_t sinxos_style_res_t;

/**
 * Descriptor for style transitions
 */
typedef struct {
    const sinxos_style_prop_t * props; /**< An array with the properties to animate.*/
    void * user_data;              /**< A custom user data that will be passed to the animation's user_data */
    sinxos_anim_path_cb_t path_xcb;     /**< A path for the animation.*/
    uint32_t time;                 /**< Duration of the transition in [ms]*/
    uint32_t delay;                /**< Delay before the transition in [ms]*/
} sinxos_style_transition_dsc_t;

/**
 * Descriptor of a constant style property.
 */
typedef struct {
    const sinxos_style_prop_t * prop_ptr;
    sinxos_style_value_t value;
} sinxos_style_const_prop_t;


/******************
 * STYLE SETTINGS *
 ******************/

void sinxos_style_set_width(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_width;

void sinxos_style_set_min_width(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_min_width;

void sinxos_style_set_max_width(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_max_width;

void sinxos_style_set_height(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_height;

void sinxos_style_set_min_height(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_min_height;

void sinxos_style_set_max_height(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_max_height;

void sinxos_style_set_length(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_length;

void sinxos_style_set_x(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_x;

void sinxos_style_set_y(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_y;

void sinxos_style_set_align(sinxos_style_t * style, sinxos_align_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_align;

void sinxos_style_set_transform_width(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_width;

void sinxos_style_set_transform_height(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_height;

void sinxos_style_set_translate_x(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_translate_x;

void sinxos_style_set_translate_y(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_translate_y;

void sinxos_style_set_transform_scale_x(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_scale_x;

void sinxos_style_set_transform_scale_y(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_scale_y;

void sinxos_style_set_transform_rotation(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_rotation;

void sinxos_style_set_transform_pivot_x(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_pivot_x;

void sinxos_style_set_transform_pivot_y(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_pivot_y;

void sinxos_style_set_transform_skew_x(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_skew_x;

void sinxos_style_set_transform_skew_y(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_transform_skew_y;

void sinxos_style_set_pad_top(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_pad_top;

void sinxos_style_set_pad_bottom(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_pad_bottom;

void sinxos_style_set_pad_left(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_pad_left;

void sinxos_style_set_pad_right(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_pad_right;

void sinxos_style_set_pad_row(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_pad_row;

void sinxos_style_set_pad_column(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_pad_column;

void sinxos_style_set_margin_top(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_margin_top;

void sinxos_style_set_margin_bottom(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_margin_bottom;

void sinxos_style_set_margin_left(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_margin_left;

void sinxos_style_set_margin_right(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_margin_right;

void sinxos_style_set_bg_color(sinxos_style_t * style, sinxos_color_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_color;

void sinxos_style_set_bg_opa(sinxos_style_t * style, sinxos_opa_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_opa;


/*****************************************************
 * THESE FUNCTIONS ARE NOT SUPPORTTED BY SINXOS CSS *
 *****************************************************/

void sinxos_style_set_bg_grad_color(sinxos_style_t * style, sinxos_color_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_grad_color;

void sinxos_style_set_bg_grad_dir(sinxos_style_t * style, sinxos_grad_dir_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_grad_dir;

void sinxos_style_set_bg_main_stop(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_main_stop;

void sinxos_style_set_bg_grad_stop(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_grad_stop;

void sinxos_style_set_bg_main_opa(sinxos_style_t * style, sinxos_opa_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_main_opa;

void sinxos_style_set_bg_grad_opa(sinxos_style_t * style, sinxos_opa_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_grad_opa;

void sinxos_style_set_bg_grad(sinxos_style_t * style, const sinxos_grad_dsc_t * value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_grad;

void sinxos_style_set_bg_image_src(sinxos_style_t * style, const void * value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_image_src;

void sinxos_style_set_bg_image_opa(sinxos_style_t * style, sinxos_opa_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_image_opa;

void sinxos_style_set_bg_image_recolor(sinxos_style_t * style, sinxos_color_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_image_recolor;

void sinxos_style_set_bg_image_recolor_opa(sinxos_style_t * style, sinxos_opa_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_image_recolor_opa;

void sinxos_style_set_bg_image_tiled(sinxos_style_t * style, bool value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_bg_image_tiled;

void sinxos_style_set_border_color(sinxos_style_t * style, sinxos_color_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_border_color;

void sinxos_style_set_border_opa(sinxos_style_t * style, sinxos_opa_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_border_opa;

void sinxos_style_set_border_width(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_border_width;

void sinxos_style_set_border_side(sinxos_style_t * style, sinxos_border_side_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_border_side;


/*****************************************************
 * THESE FUNCTIONS ARE NOT SUPPORTTED BY SINXOS CSS *
 *****************************************************/

void sinxos_style_set_border_post(sinxos_style_t * style, bool value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_border_post;


void sinxos_style_set_outline_width(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_outline_width;

void sinxos_style_set_outline_color(sinxos_style_t * style, sinxos_color_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_outline_color;

void sinxos_style_set_outline_opa(sinxos_style_t * style, sinxos_opa_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_outline_opa;

void sinxos_style_set_outline_pad(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_outline_pad;

void sinxos_style_set_shadow_width(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_shadow_width;

void sinxos_style_set_shadow_offset_x(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_shadow_offset_x;

void sinxos_style_set_shadow_offset_y(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_shadow_offset_y;

void sinxos_style_set_shadow_spread(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_shadow_spread;

void sinxos_style_set_shadow_color(sinxos_style_t * style, sinxos_color_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_shadow_color;

void sinxos_style_set_shadow_opa(sinxos_style_t * style, sinxos_opa_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_shadow_opa;

void sinxos_style_set_image_opa(sinxos_style_t * style, sinxos_opa_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_image_opa;

void sinxos_style_set_image_recolor(sinxos_style_t * style, sinxos_color_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_image_recolor;

void sinxos_style_set_image_recolor_opa(sinxos_style_t * style, sinxos_opa_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_image_recolor_opa;

void sinxos_style_set_line_width(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_line_width;

void sinxos_style_set_line_dash_width(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_line_dash_width;

void sinxos_style_set_line_dash_gap(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_line_dash_gap;

void sinxos_style_set_line_rounded(sinxos_style_t * style, bool value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_line_rounded;

void sinxos_style_set_line_color(sinxos_style_t * style, sinxos_color_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_line_color;

void sinxos_style_set_line_opa(sinxos_style_t * style, sinxos_opa_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_line_opa;

void sinxos_style_set_arc_width(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_arc_width;

void sinxos_style_set_arc_rounded(sinxos_style_t * style, bool value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_arc_rounded;

void sinxos_style_set_arc_color(sinxos_style_t * style, sinxos_color_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_arc_color;

void sinxos_style_set_arc_opa(sinxos_style_t * style, sinxos_opa_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_arc_opa;

void sinxos_style_set_arc_image_src(sinxos_style_t * style, const void * value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_arc_image_src;

void sinxos_style_set_text_color(sinxos_style_t * style, sinxos_color_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_text_color;

void sinxos_style_set_text_opa(sinxos_style_t * style, sinxos_opa_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_text_opa;


/**************************************************
 * THIS FUNCTION IS NOT SUPPORTTED BY SINXOS CSS *
 **************************************************/

void sinxos_style_set_text_font(sinxos_style_t * style, const sinxos_font_t * value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_TEXT_FONT;



void sinxos_style_set_text_letter_space(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_text_letter_space;

void sinxos_style_set_text_line_space(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_text_line_space;

void sinxos_style_set_text_decor(sinxos_style_t * style, sinxos_text_decor_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_text_decor;

void sinxos_style_set_text_align(sinxos_style_t * style, sinxos_text_align_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_text_align;

void sinxos_style_set_radius(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_radius;

void sinxos_style_set_clip_corner(sinxos_style_t * style, bool value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_clip_corner;

void sinxos_style_set_opa(sinxos_style_t * style, sinxos_opa_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_opa;


/*****************************************************
 * THESE FUNCTIONS ARE NOT SUPPORTTED BY SINXOS CSS *
 *****************************************************/

void sinxos_style_set_opa_layered(sinxos_style_t * style, sinxos_opa_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_opa_layered;

void sinxos_style_set_color_filter_dsc(sinxos_style_t * style, const sinxos_color_filter_dsc_t * value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_color_filter_dsc;

void sinxos_style_set_color_filter_opa(sinxos_style_t * style, sinxos_opa_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_color_filter_opa;

void sinxos_style_set_anim(sinxos_style_t * style, const sinxos_anim_t * value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_anim;

void sinxos_style_set_anim_duration(sinxos_style_t * style, uint32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_anim_duration;

void sinxos_style_set_transition(sinxos_style_t * style, const sinxos_style_transition_dsc_t * value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_transition;

void sinxos_style_set_blend_mode(sinxos_style_t * style, sinxos_blend_mode_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_blend_mode;

void sinxos_style_set_layout(sinxos_style_t * style, uint16_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_layout;

void sinxos_style_set_base_dir(sinxos_style_t * style, sinxos_base_dir_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_base_dir;

#ifdef CONFIG_USE_FLEX

void sinxos_style_set_flex_flow(sinxos_style_t * style, sinxos_flex_flow_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_flex_flow;

void sinxos_style_set_flex_main_place(sinxos_style_t * style, sinxos_flex_align_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_flex_main_place;

void sinxos_style_set_flex_cross_place(sinxos_style_t * style, sinxos_flex_align_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_flex_cross_place;

void sinxos_style_set_flex_track_place(sinxos_style_t * style, sinxos_flex_align_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_flex_trace_place;

void sinxos_style_set_flex_grow(sinxos_style_t * style, uint8_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_flex_grow;

#endif /*CONFIG_USE_FLEX*/

#ifdef CONFIG_USE_GRID

void sinxos_style_set_grid_column_dsc_array(sinxos_style_t * style, const int32_t * value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_column_dsc_array;

void sinxos_style_set_grid_column_align(sinxos_style_t * style, sinxos_grid_align_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_column_align;

void sinxos_style_set_grid_row_dsc_array(sinxos_style_t * style, const int32_t * value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_row_dsc_array;

void sinxos_style_set_grid_row_align(sinxos_style_t * style, sinxos_grid_align_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_row_align;

void sinxos_style_set_grid_cell_column_pos(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_cell_column_pos;

void sinxos_style_set_grid_cell_x_align(sinxos_style_t * style, sinxos_grid_align_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_cell_x_align;

void sinxos_style_set_grid_cell_column_span(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_cell_column_span;

void sinxos_style_set_grid_cell_row_pos(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_cell_row_pos;

void sinxos_style_set_grid_cell_y_align(sinxos_style_t * style, sinxos_grid_align_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_cell_y_align;

void sinxos_style_set_grid_cell_row_span(sinxos_style_t * style, int32_t value);
extern const sinxos_style_prop_t _sinxos_style_const_prop_id_grid_cell_row_span;

#endif /*CONFIG_USE_GRID*/

#define SINXOS_STYLE_CONST_WIDTH(val) { .prop_ptr = &_sinxos_style_const_prop_id_width, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_MIN_WIDTH(val) { .prop_ptr = &_sinxos_style_const_prop_id_min_width, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_MAX_WIDTH(val) { .prop_ptr = &_sinxos_style_const_prop_id_max_width, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_HEIGHT(val) { .prop_ptr = &_sinxos_style_const_prop_id_height, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_MIN_HEIGHT(val) { .prop_ptr = &_sinxos_style_const_prop_id_min_height, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_MAX_HEIGHT(val) { .prop_ptr = &_sinxos_style_const_prop_id_max_height, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_LENGTH(val) { .prop_ptr = &_sinxos_style_const_prop_id_length, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_X(val) { .prop_ptr = &_sinxos_style_const_prop_id_x, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_Y(val) { .prop_ptr = &_sinxos_style_const_prop_id_y, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_ALIGN(val) { .prop_ptr = &_sinxos_style_const_prop_id_align, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_TRANSFORM_WIDTH(val) { .prop_ptr = &_sinxos_style_const_prop_id_transform_width, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_TRANSFORM_HEIGHT(val) { .prop_ptr = &_sinxos_style_const_prop_id_transform_height, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_TRANSLATE_X(val) { .prop_ptr = &_sinxos_style_const_prop_id_translate_x, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_TRANSLATE_Y(val) { .prop_ptr = &_sinxos_style_const_prop_id_translate_y, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_TRANSFORM_SCALE_X(val) { .prop_ptr = &_sinxos_style_const_prop_id_transform_scale_x, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_TRANSFORM_SCALE_Y(val) { .prop_ptr = &_sinxos_style_const_prop_id_transform_scale_y, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_TRANSFORM_ROTATION(val) { .prop_ptr = &_sinxos_style_const_prop_id_transform_rotation, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_TRANSFORM_PIVOT_X(val) { .prop_ptr = &_sinxos_style_const_prop_id_transform_pivot_x, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_TRANSFORM_PIVOT_Y(val) { .prop_ptr = &_sinxos_style_const_prop_id_transform_pivot_y, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_TRANSFORM_SKEW_X(val) { .prop_ptr = &_sinxos_style_const_prop_id_transform_skew_x, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_TRANSFORM_SKEW_Y(val) { .prop_ptr = &_sinxos_style_const_prop_id_transform_skew_y, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_PAD_TOP(val) { .prop_ptr = &_sinxos_style_const_prop_id_pad_top, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_PAD_BOTTOM(val) { .prop_ptr = &_sinxos_style_const_prop_id_pad_bottom, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_PAD_LEFT(val) { .prop_ptr = &_sinxos_style_const_prop_id_pad_left, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_PAD_RIGHT(val) { .prop_ptr = &_sinxos_style_const_prop_id_pad_right, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_PAD_ROW(val) { .prop_ptr = &_sinxos_style_const_prop_id_pad_row, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_PAD_COLUMN(val) { .prop_ptr = &_sinxos_style_const_prop_id_pad_column, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_MARGIN_TOP(val) { .prop_ptr = &_sinxos_style_const_prop_id_margin_top, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_MARGIN_BOTTOM(val) { .prop_ptr = &_sinxos_style_const_prop_id_margin_bottom, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_MARGIN_LEFT(val) { .prop_ptr = &_sinxos_style_const_prop_id_margin_left, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_MARGIN_RIGHT(val) { .prop_ptr = &_sinxos_style_const_prop_id_margin_right, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_BG_COLOR(val) { .prop_ptr = &_sinxos_style_const_prop_id_bg_color, .value = { .color = val } }

#define SINXOS_STYLE_CONST_BG_OPA(val) { .prop_ptr = &_sinxos_style_const_prop_id_bg_opa, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_BG_GRAD_COLOR(val) { .prop_ptr = &_sinxos_style_const_prop_id_bg_grad_color, .value = { .color = val } }

#define SINXOS_STYLE_CONST_BG_GRAD_DIR(val) { .prop_ptr = &_sinxos_style_const_prop_id_bg_grad_dir, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_BG_MAIN_STOP(val) { .prop_ptr = &_sinxos_style_const_prop_id_bg_main_stop, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_BG_GRAD_STOP(val) { .prop_ptr = &_sinxos_style_const_prop_id_bg_grad_stop, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_BG_MAIN_OPA(val) { .prop_ptr = &_sinxos_style_const_prop_id_bg_main_opa, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_BG_GRAD_OPA(val) { .prop_ptr = &_sinxos_style_const_prop_id_bg_grad_opa, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_BG_GRAD(val) { .prop_ptr = &_sinxos_style_const_prop_id_bg_grad, .value = { .ptr = val } }

#define SINXOS_STYLE_CONST_BG_IMAGE_SRC(val) { .prop_ptr = &_sinxos_style_const_prop_id_bg_image_src, .value = { .ptr = val } }

#define SINXOS_STYLE_CONST_BG_IMAGE_OPA(val) { .prop_ptr = &_sinxos_style_const_prop_id_bg_image_opa, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_BG_IMAGE_RECOLOR(val) { .prop_ptr = &_sinxos_style_const_prop_id_bg_image_recolor, .value = { .color = val } }

#define SINXOS_STYLE_CONST_BG_IMAGE_RECOLOR_OPA(val) { .prop_ptr = &_sinxos_style_const_prop_id_bg_image_recolor_opa, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_BG_IMAGE_TILED(val) { .prop_ptr = &_sinxos_style_const_prop_id_bg_image_tiled, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_BORDER_COLOR(val) { .prop_ptr = &_sinxos_style_const_prop_id_border_color, .value = { .color = val } }

#define SINXOS_STYLE_CONST_BORDER_OPA(val) { .prop_ptr = &_sinxos_style_const_prop_id_border_opa, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_BORDER_WIDTH(val) { .prop_ptr = &_sinxos_style_const_prop_id_border_width, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_BORDER_SIDE(val) { .prop_ptr = &_sinxos_style_const_prop_id_border_side, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_BORDER_POST(val) { .prop_ptr = &_sinxos_style_const_prop_id_border_post, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_OUTLINE_WIDTH(val) { .prop_ptr = &_sinxos_style_const_prop_id_outline_width, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_OUTLINE_COLOR(val) { .prop_ptr = &_sinxos_style_const_prop_id_outline_color, .value = { .color = val } }

#define SINXOS_STYLE_CONST_OUTLINE_OPA(val) { .prop_ptr = &_sinxos_style_const_prop_id_outline_opa, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_OUTLINE_PAD(val) { .prop_ptr = &_sinxos_style_const_prop_id_outline_pad, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_SHADOW_WIDTH(val) { .prop_ptr = &_sinxos_style_const_prop_id_shadow_width, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_SHADOW_OFFSET_X(val) { .prop_ptr = &_sinxos_style_const_prop_id_shadow_offset_x, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_SHADOW_OFFSET_Y(val) { .prop_ptr = &_sinxos_style_const_prop_id_shadow_offset_y, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_SHADOW_SPREAD(val) { .prop_ptr = &_sinxos_style_const_prop_id_shadow_spread, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_SHADOW_COLOR(val) { .prop_ptr = &_sinxos_style_const_prop_id_shadow_color, .value = { .color = val } }

#define SINXOS_STYLE_CONST_SHADOW_OPA(val) { .prop_ptr = &_sinxos_style_const_prop_id_shadow_opa, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_IMAGE_OPA(val) { .prop_ptr = &_sinxos_style_const_prop_id_image_opa, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_IMAGE_RECOLOR(val) { .prop_ptr = &_sinxos_style_const_prop_id_image_recolor, .value = { .color = val } }

#define SINXOS_STYLE_CONST_IMAGE_RECOLOR_OPA(val) { .prop_ptr = &_sinxos_style_const_prop_id_image_recolor_opa, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_LINE_WIDTH(val) { .prop_ptr = &_sinxos_style_const_prop_id_line_width, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_LINE_DASH_WIDTH(val) { .prop_ptr = &_sinxos_style_const_prop_id_line_dash_width, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_LINE_DASH_GAP(val) { .prop_ptr = &_sinxos_style_const_prop_id_line_dash_gap, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_LINE_ROUNDED(val) { .prop_ptr = &_sinxos_style_const_prop_id_line_rounded, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_LINE_COLOR(val) { .prop_ptr = &_sinxos_style_const_prop_id_line_color, .value = { .color = val } }

#define SINXOS_STYLE_CONST_LINE_OPA(val) { .prop_ptr = &_sinxos_style_const_prop_id_line_opa, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_ARC_WIDTH(val) { .prop_ptr = &_sinxos_style_const_prop_id_arc_width, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_ARC_ROUNDED(val) { .prop_ptr = &_sinxos_style_const_prop_id_arc_rounded, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_ARC_COLOR(val) { .prop_ptr = &_sinxos_style_const_prop_id_arc_color, .value = { .color = val } }

#define SINXOS_STYLE_CONST_ARC_OPA(val) { .prop_ptr = &_sinxos_style_const_prop_id_arc_opa, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_ARC_IMAGE_SRC(val) { .prop_ptr = &_sinxos_style_const_prop_id_arc_image_src, .value = { .ptr = val } }

#define SINXOS_STYLE_CONST_TEXT_COLOR(val) { .prop_ptr = &_sinxos_style_const_prop_id_text_color, .value = { .color = val } }

#define SINXOS_STYLE_CONST_TEXT_OPA(val) { .prop_ptr = &_sinxos_style_const_prop_id_text_opa, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_TEXT_FONT(val) { .prop_ptr = &_sinxos_style_const_prop_id_TEXT_FONT, .value = { .ptr = val } }

#define SINXOS_STYLE_CONST_TEXT_LETTER_SPACE(val) { .prop_ptr = &_sinxos_style_const_prop_id_text_letter_space, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_TEXT_LINE_SPACE(val) { .prop_ptr = &_sinxos_style_const_prop_id_text_line_space, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_TEXT_DECOR(val) { .prop_ptr = &_sinxos_style_const_prop_id_text_decor, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_TEXT_ALIGN(val) { .prop_ptr = &_sinxos_style_const_prop_id_text_align, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_RADIUS(val) { .prop_ptr = &_sinxos_style_const_prop_id_radius, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_CLIP_CORNER(val) { .prop_ptr = &_sinxos_style_const_prop_id_clip_corner, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_OPA(val) { .prop_ptr = &_sinxos_style_const_prop_id_opa, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_OPA_LAYERED(val) { .prop_ptr = &_sinxos_style_const_prop_id_opa_layered, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_COLOR_FILTER_DSC(val) { .prop_ptr = &_sinxos_style_const_prop_id_color_filter_dsc, .value = { .ptr = val } }

#define SINXOS_STYLE_CONST_COLOR_FILTER_OPA(val) { .prop_ptr = &_sinxos_style_const_prop_id_color_filter_opa, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_ANIM(val) { .prop_ptr = &_sinxos_style_const_prop_id_anim, .value = { .ptr = val } }

#define SINXOS_STYLE_CONST_ANIM_DURATION(val) { .prop_ptr = &_sinxos_style_const_prop_id_anim_duration, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_TRANSITION(val) { .prop_ptr = &_sinxos_style_const_prop_id_transition, .value = { .ptr = val } }

#define SINXOS_STYLE_CONST_BLEND_MODE(val) { .prop_ptr = &_sinxos_style_const_prop_id_blend_mode, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_LAYOUT(val) { .prop_ptr = &_sinxos_style_const_prop_id_layout, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_BASE_DIR(val) { .prop_ptr = &_sinxos_style_const_prop_id_base_dir, .value = { .num = (int32_t)val } }

#ifdef CONFIG_USE_FLEX

#define SINXOS_STYLE_CONST_FLEX_FLOW(val) { .prop_ptr = &_sinxos_style_const_prop_id_flex_flow, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_FLEX_MAIN_PLACE(val) { .prop_ptr = &_sinxos_style_const_prop_id_flex_main_place, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_FLEX_CROSS_PLACE(val) { .prop_ptr = &_sinxos_style_const_prop_id_flex_cross_place, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_FLEX_TRACK_PLACE(val) { .prop_ptr = &_sinxos_style_const_prop_id_flex_trace_place, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_FLEX_GROW(val) { .prop_ptr = &_sinxos_style_const_prop_id_flex_grow, .value = { .num = (int32_t)val } }

#endif /*CONFIG_USE_FLEX*/

#ifdef CONFIG_USE_GRID

#define SINXOS_STYLE_CONST_GRID_COLUMN_DSC_ARRAY(val) { .prop_ptr = &_sinxos_style_const_prop_id_grid_column_dsc_array, .value = { .ptr = val } }

#define SINXOS_STYLE_CONST_GRID_COLUMN_ALIGN(val) { .prop_ptr = &_sinxos_style_const_prop_id_grid_column_align, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_GRID_ROW_DSC_ARRAY(val) { .prop_ptr = &_sinxos_style_const_prop_id_grid_row_dsc_array, .value = { .ptr = val } }

#define SINXOS_STYLE_CONST_GRID_ROW_ALIGN(val) { .prop_ptr = &_sinxos_style_const_prop_id_grid_row_align, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_GRID_CELL_COLUMN_POS(val) { .prop_ptr = &_sinxos_style_const_prop_id_grid_cell_column_pos, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_GRID_CELL_X_ALIGN(val) { .prop_ptr = &_sinxos_style_const_prop_id_grid_cell_x_align, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_GRID_CELL_COLUMN_SPAN(val) { .prop_ptr = &_sinxos_style_const_prop_id_grid_cell_column_span, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_GRID_CELL_ROW_POS(val) { .prop_ptr = &_sinxos_style_const_prop_id_grid_cell_row_pos, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_GRID_CELL_Y_ALIGN(val) { .prop_ptr = &_sinxos_style_const_prop_id_grid_cell_y_align, .value = { .num = (int32_t)val } }

#define SINXOS_STYLE_CONST_GRID_CELL_ROW_SPAN(val) { .prop_ptr = &_sinxos_style_const_prop_id_grid_cell_row_span, .value = { .num = (int32_t)val } }

#endif /*CONFIG_USE_GRID*/


/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Initialize a style
 * @param style pointer to a style to initialize
 * @note Do not call `sinxos_style_init` on styles that already have some properties
 *       because this function won't free the used memory, just sets a default state for the style.
 *       In other words be sure to initialize styles only once!
 */
void sinxos_style_init(sinxos_style_t * style);

/**
 * Clear all properties from a style and free all allocated memories.
 * @param style pointer to a style
 */
void sinxos_style_reset(sinxos_style_t * style);

/**
 * Check if a style is constant
 * @param style     pointer to a style
 * @return          true: the style is constant
 */
static inline bool sinxos_style_is_const(const sinxos_style_t * style)
{
    if(style->prop_cnt == 255) return true;
    return false;
}

/**
 * Register a new style property for custom usage
 * @return a new property ID, or SINXOS_STYLE_PROP_INV if there are no more available.
 * @example
 * sinxos_style_prop_t MY_PROP;
 * static inline void lv_style_set_my_prop(sinxos_style_t * style, sinxos_color_t value) {
 * sinxos_style_value_t v = {.color = value}; sinxos_style_set_prop(style, MY_PROP, v); }
 *
 * ...
 * MY_PROP = sinxos_style_register_prop();
 * ...
 * lv_style_set_my_prop(&style1, sinxos_palette_main(SINXOS_PALETTE_RED));
 */
sinxos_style_prop_t sinxos_style_register_prop(uint8_t flag);

/**
 * Get the number of custom properties that have been registered thus far.
 */
sinxos_style_prop_t sinxos_style_get_num_custom_props(void);

/**
 * Remove a property from a style
 * @param style pointer to a style
 * @param prop  a style property ORed with a state.
 * @return true: the property was found and removed; false: the property wasn't found
 */
bool sinxos_style_remove_prop(sinxos_style_t * style, sinxos_style_prop_t prop);

/**
 * Set the value of property in a style.
 * This function shouldn't be used directly by the user.
 * Instead use `lv_style_set_<prop_name>()`. E.g. `sinxos_style_set_bg_color()`
 * @param style pointer to style
 * @param prop the ID of a property (e.g. `SINXOS_STYLE_BG_COLOR`)
 * @param value `sinxos_style_value_t` variable in which a field is set according to the type of `prop`
 */
void sinxos_style_set_prop(sinxos_style_t * style, sinxos_style_prop_t prop, sinxos_style_value_t value);

/**
 * Get the value of a property
 * @param style pointer to a style
 * @param prop  the ID of a property
 * @param value pointer to a `sinxos_style_value_t` variable to store the value
 * @return false: the property wasn't found in the style (`value` is unchanged)
 *         true: the property was fond, and `value` is set accordingly
 * @note For performance reasons there are no sanity check on `style`
 */
sinxos_style_res_t sinxos_style_get_prop(const sinxos_style_t * style, sinxos_style_prop_t prop, sinxos_style_value_t * value);

/**
 * Initialize a transition descriptor.
 * @param tr        pointer to a transition descriptor to initialize
 * @param props     an array with the properties to transition. The last element must be zero.
 * @param path_cb   an animation path (ease) callback. If `NULL` liner path will be used.
 * @param time      duration of the transition in [ms]
 * @param delay     delay before the transition in [ms]
 * @param user_data any custom data that will be saved in the transition animation and will be available when `path_cb` is called
 * @example
 * const static sinxos_style_prop_t trans_props[] = { SINXOS_STYLE_BG_OPA, SINXOS_STYLE_BG_COLOR, 0 };
 *  static sinxos_style_transition_dsc_t trans1;
 *  sinxos_style_transition_dsc_init(&trans1, trans_props, NULL, 300, 0, NULL);
 */
void sinxos_style_transition_dsc_init(sinxos_style_transition_dsc_t * tr, const sinxos_style_prop_t props[],
                                  sinxos_anim_path_cb_t path_cb, uint32_t time, uint32_t delay, void * user_data);

/**
 * Get the default value of a property
 * @param prop the ID of a property
 * @return the default value
 */
sinxos_style_value_t sinxos_style_prop_get_default(sinxos_style_prop_t prop);

/**
 * Get the value of a property
 * @param style pointer to a style
 * @param prop  the ID of a property
 * @param value pointer to a `sinxos_style_value_t` variable to store the value
 * @return false: the property wasn't found in the style (`value` is unchanged)
 *         true: the property was fond, and `value` is set accordingly
 * @note For performance reasons there are no sanity check on `style`
 * @note This function is the same as ::sinxos_style_get_prop but inlined. Use it only on performance critical places
 */
static inline sinxos_style_res_t sinxos_style_get_prop_inlined(const sinxos_style_t * style, sinxos_style_prop_t prop, sinxos_style_value_t * value)
{
    if(sinxos_style_is_const(style)) {
        sinxos_style_const_prop_t * props = (sinxos_style_const_prop_t *)style->values_and_props;
        uint32_t i;
        for(i = 0; props[i].prop_ptr; i++) {
            if(*props[i].prop_ptr == prop) {
                *value = props[i].value;
                return SINXOS_STYLE_RES_FOUND;
            }
        }
    }
    else {
        sinxos_style_prop_t * props = (sinxos_style_prop_t *)style->values_and_props + style->prop_cnt * sizeof(sinxos_style_value_t);
        uint32_t i;
        for(i = 0; i < style->prop_cnt; i++) {
            if(props[i] == prop) {
                sinxos_style_value_t * values = (sinxos_style_value_t *)style->values_and_props;
                *value = values[i];
                return SINXOS_STYLE_RES_FOUND;
            }
        }
    }
    return SINXOS_STYLE_RES_NOT_FOUND;
}

/**
 * Checks if a style is empty (has no properties)
 * @param style pointer to a style
 * @return true if the style is empty
 */
bool sinxos_style_is_empty(const sinxos_style_t * style);

/**
 * Tell the group of a property. If the a property from a group is set in a style the (1 << group) bit of style->has_group is set.
 * It allows early skipping the style if the property is not exists in the style at all.
 * @param prop a style property
 * @return the group [0..30] 30 means all the custom properties with index > 120
 */
static inline uint32_t _sinxos_style_get_prop_group(sinxos_style_prop_t prop)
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
uint8_t _sinxos_style_prop_lookup_flags(sinxos_style_prop_t prop);


static inline void sinxos_style_set_size(sinxos_style_t * style, int32_t width, int32_t height)
{
    sinxos_style_set_width(style, width);
    sinxos_style_set_height(style, height);
}

static inline void sinxos_style_set_pad_all(sinxos_style_t * style, int32_t value)
{
    sinxos_style_set_pad_left(style, value);
    sinxos_style_set_pad_right(style, value);
    sinxos_style_set_pad_top(style, value);
    sinxos_style_set_pad_bottom(style, value);
}

static inline void sinxos_style_set_pad_hor(sinxos_style_t * style, int32_t value)
{
    sinxos_style_set_pad_left(style, value);
    sinxos_style_set_pad_right(style, value);
}

static inline void sinxos_style_set_pad_ver(sinxos_style_t * style, int32_t value)
{
    sinxos_style_set_pad_top(style, value);
    sinxos_style_set_pad_bottom(style, value);
}

static inline void sinxos_style_set_pad_gap(sinxos_style_t * style, int32_t value)
{
    sinxos_style_set_pad_row(style, value);
    sinxos_style_set_pad_column(style, value);
}

static inline void sinxos_style_set_transform_scale(sinxos_style_t * style, int32_t value)
{
    sinxos_style_set_transform_scale_x(style, value);
    sinxos_style_set_transform_scale_y(style, value);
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
static inline bool sinxos_style_prop_has_flag(sinxos_style_prop_t prop, uint8_t flag)
{
    return _sinxos_style_prop_lookup_flags(prop) & flag;
}

/*************************
 *    GLOBAL VARIABLES
 *************************/

extern const sinxos_style_prop_t sinxos_style_const_prop_id_inv;

/**********************
 *      MACROS
 **********************/

#ifdef CONFIG_USE_ASSERT_STYLE
#  define SINXOS_ASSERT_STYLE(style_p)                                                                            \
    do {                                                                                                      \
        assert(style_p != NULL, "The style is NULL");                                                  \
        assert(style_p->sentinel == SINXOS_STYLE_SENTINEL_VALUE, "Style is not initialized or corrupted"); \
    } while(0)
#else
#  define SINXOS_ASSERT_STYLE(p) do{}while(0)
#endif


typedef enum {
    _SINXOS_STYLE_STATE_CMP_SAME,           /*The style properties in the 2 states are identical*/
    _SINXOS_STYLE_STATE_CMP_DIFF_REDRAW,    /*The differences can be shown with a simple redraw*/
    _SINXOS_STYLE_STATE_CMP_DIFF_DRAW_PAD,  /*The differences can be shown with a simple redraw*/
    _SINXOS_STYLE_STATE_CMP_DIFF_LAYOUT,    /*The differences can be shown with a simple redraw*/
} _sinxos_style_state_cmp_t;

typedef uint32_t sinxos_style_selector_t;

struct _sinxos_obj_style_t{
    const sinxos_style_t * style;
    uint32_t selector : 24;
    uint32_t is_local : 1;
    uint32_t is_trans : 1;
};

typedef struct {
    uint16_t time;
    uint16_t delay;
    sinxos_style_selector_t selector;
    sinxos_style_prop_t prop;
    sinxos_anim_path_cb_t path_cb;
    void * user_data;
} sinxos_obj_style_transition_dsc_t;


void _sinxos_obj_style_init(void);

void _sinxos_obj_style_deinit(void);

/**
 * Add a style to an object.
 * @param obj       pointer to an object
 * @param style     pointer to a style to add
 * @param selector  OR-ed value of parts and state to which the style should be added
 * @example         sinxos_obj_add_style(btn, &style_btn, 0); //Default button style
 * @example         sinxos_obj_add_style(btn, &btn_red, SINXOS_STATE_PRESSED); //Overwrite only some colors to red when pressed
 */
void sinxos_obj_add_style(sinxos_obj_t * obj, const sinxos_style_t * style, sinxos_style_selector_t selector);

/**
 * Replaces a style of an object, preserving the order of the style stack (local styles and transitions are ignored).
 * @param obj           pointer to an object
 * @param old_style     pointer to a style to replace.
 * @param new_style     pointer to a style to replace the old style with.
 * @param selector      OR-ed values of states and a part to replace only styles with matching selectors. SINXOS_STATE_ANY and SINXOS_PART_ANY can be used
 * @example sinxos_obj_replace_style(obj, &yellow_style, &blue_style, SINXOS_PART_ANY | SINXOS_STATE_ANY); //Replace a specific style
 * @example sinxos_obj_replace_style(obj, &yellow_style, &blue_style, SINXOS_PART_MAIN | SINXOS_STATE_PRESSED); //Replace a specific style assigned to the main part when it is pressed
 */
bool sinxos_obj_replace_style(sinxos_obj_t * obj, const sinxos_style_t * old_style, const sinxos_style_t * new_style, sinxos_style_selector_t selector);

/**
 * Remove a style from an object.
 * @param obj       pointer to an object
 * @param style     pointer to a style to remove. Can be NULL to check only the selector
 * @param selector  OR-ed values of states and a part to remove only styles with matching selectors. SINXOS_STATE_ANY and SINXOS_PART_ANY can be used
 * @example sinxos_obj_remove_style(obj, &style, SINXOS_PART_ANY | SINXOS_STATE_ANY); //Remove a specific style
 * @example sinxos_obj_remove_style(obj, NULL, SINXOS_PART_MAIN | SINXOS_STATE_ANY); //Remove all styles from the main part
 * @example sinxos_obj_remove_style(obj, NULL, SINXOS_PART_ANY | SINXOS_STATE_ANY); //Remove all styles
 */
void sinxos_obj_remove_style(sinxos_obj_t * obj, const sinxos_style_t * style, sinxos_style_selector_t selector);

/**
 * Remove all styles from an object
 * @param obj       pointer to an object
 */
void sinxos_obj_remove_style_all(sinxos_obj_t * obj);

/**
 * Notify all object if a style is modified
 * @param style     pointer to a style. Only the objects with this style will be notified
 *                  (NULL to notify all objects)
 */
void sinxos_obj_report_style_change(sinxos_style_t * style);

/**
 * Notify an object and its children about its style is modified.
 * @param obj       pointer to an object
 * @param part      the part whose style was changed. E.g. `SINXOS_PART_ANY`, `SINXOS_PART_MAIN`
 * @param prop      `SINXOS_STYLE_PROP_ANY` or an `LV_STYLE_...` property.
 *                  It is used to optimize what needs to be refreshed.
 *                  `SINXOS_STYLE_PROP_INV` to perform only a style cache update
 */
void sinxos_obj_refresh_style(sinxos_obj_t * obj, sinxos_part_t part, sinxos_style_prop_t prop);

/**
 * Enable or disable automatic style refreshing when a new style is added/removed to/from an object
 * or any other style change happens.
 * @param en        true: enable refreshing; false: disable refreshing
 */
void sinxos_obj_enable_style_refresh(bool en);

/**
 * Get the value of a style property. The current state of the object will be considered.
 * Inherited properties will be inherited.
 * If a property is not set a default value will be returned.
 * @param obj       pointer to an object
 * @param part      a part from which the property should be get
 * @param prop      the property to get
 * @return          the value of the property.
 *                  Should be read from the correct field of the `sinxos_style_value_t` according to the type of the property.
 */
sinxos_style_value_t sinxos_obj_get_style_prop(const sinxos_obj_t * obj, sinxos_part_t part, sinxos_style_prop_t prop);

/**
 * Check if an object has a specified style property for a given style selector.
 * @param obj       pointer to an object
 * @param selector  the style selector to be checked, defining the scope of the style to be examined.
 * @param prop      the property to be checked.
 * @return          true if the object has the specified selector and property, false otherwise.
 */
bool sinxos_obj_has_style_prop(const sinxos_obj_t * obj, sinxos_style_selector_t selector, sinxos_style_prop_t prop);

/**
 * Set local style property on an object's part and state.
 * @param obj       pointer to an object
 * @param prop      the property
 * @param value     value of the property. The correct element should be set according to the type of the property
 * @param selector  OR-ed value of parts and state for which the style should be set
 */
void sinxos_obj_set_local_style_prop(sinxos_obj_t * obj, sinxos_style_prop_t prop, sinxos_style_value_t value, sinxos_style_selector_t selector);

sinxos_style_res_t sinxos_obj_get_local_style_prop(sinxos_obj_t * obj, sinxos_style_prop_t prop, sinxos_style_value_t * value, sinxos_style_selector_t selector);

/**
 * Remove a local style property from a part of an object with a given state.
 * @param obj       pointer to an object
 * @param prop      a style property to remove.
 * @param selector  OR-ed value of parts and state for which the style should be removed
 * @return true     the property was found and removed; false: the property was not found
 */
bool sinxos_obj_remove_local_style_prop(sinxos_obj_t * obj, sinxos_style_prop_t prop, sinxos_style_selector_t selector);

/**
 * Used internally for color filtering
 */
sinxos_style_value_t _sinxos_obj_style_apply_color_filter(const sinxos_obj_t * obj, uint32_t part, sinxos_style_value_t v);

void _sinxos_obj_style_create_transition(sinxos_obj_t * obj, sinxos_part_t part, sinxos_state_t prev_state, sinxos_state_t new_state, const sinxos_obj_style_transition_dsc_t * tr);

/**
 * Used internally to compare the appearance of an object in 2 states
 */
_sinxos_style_state_cmp_t _sinxos_obj_style_state_compare(sinxos_obj_t * obj, sinxos_state_t state1, sinxos_state_t state2);

/**
 * Fade in an an object and all its children.
 * @param obj       the object to fade in
 * @param time      time of fade
 * @param delay     delay to start the animation
 */
void sinxos_obj_fade_in(sinxos_obj_t * obj, uint32_t time, uint32_t delay);

/**
 * Fade out an an object and all its children.
 * @param obj       the object to fade out
 * @param time      time of fade
 * @param delay     delay to start the animation
 */
void sinxos_obj_fade_out(sinxos_obj_t * obj, uint32_t time, uint32_t delay);

static inline sinxos_state_t sinxos_obj_style_get_selector_state(sinxos_style_selector_t selector)
{
    return selector & 0xFFFF;
}

static inline sinxos_part_t sinxos_obj_style_get_selector_part(sinxos_style_selector_t selector)
{
    return selector & 0xFF0000;
}

static inline int32_t sinxos_obj_get_style_width(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_WIDTH);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_min_width(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_MIN_WIDTH);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_max_width(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_MAX_WIDTH);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_height(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_HEIGHT);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_min_height(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_MIN_HEIGHT);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_max_height(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_MAX_HEIGHT);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_length(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_LENGTH);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_x(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_X);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_y(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_Y);
    return (int32_t)v.num;
}

static inline sinxos_align_t sinxos_obj_get_style_align(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_ALIGN);
    return (sinxos_align_t)v.num;
}

static inline int32_t sinxos_obj_get_style_transform_width(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TRANSFORM_WIDTH);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_transform_height(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TRANSFORM_HEIGHT);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_translate_x(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TRANSLATE_X);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_translate_y(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TRANSLATE_Y);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_transform_scale_x(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TRANSFORM_SCALE_X);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_transform_scale_y(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TRANSFORM_SCALE_Y);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_transform_rotation(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TRANSFORM_ROTATION);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_transform_pivot_x(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TRANSFORM_PIVOT_X);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_transform_pivot_y(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TRANSFORM_PIVOT_Y);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_transform_skew_x(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TRANSFORM_SKEW_X);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_transform_skew_y(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TRANSFORM_SKEW_Y);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_pad_top(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_PAD_TOP);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_pad_bottom(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_PAD_BOTTOM);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_pad_left(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_PAD_LEFT);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_pad_right(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_PAD_RIGHT);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_pad_row(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_PAD_ROW);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_pad_column(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_PAD_COLUMN);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_margin_top(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_MARGIN_TOP);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_margin_bottom(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_MARGIN_BOTTOM);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_margin_left(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_MARGIN_LEFT);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_margin_right(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_MARGIN_RIGHT);
    return (int32_t)v.num;
}

static inline sinxos_color_t sinxos_obj_get_style_bg_color(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BG_COLOR);
    return v.color;
}

static inline sinxos_color_t sinxos_obj_get_style_bg_color_filtered(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = _sinxos_obj_style_apply_color_filter(obj, part, sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BG_COLOR));
    return v.color;
}

static inline sinxos_opa_t sinxos_obj_get_style_bg_opa(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BG_OPA);
    return (sinxos_opa_t)v.num;
}

static inline sinxos_color_t sinxos_obj_get_style_bg_grad_color(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BG_GRAD_COLOR);
    return v.color;
}

static inline sinxos_color_t sinxos_obj_get_style_bg_grad_color_filtered(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = _sinxos_obj_style_apply_color_filter(obj, part, sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BG_GRAD_COLOR));
    return v.color;
}

static inline sinxos_grad_dir_t sinxos_obj_get_style_bg_grad_dir(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BG_GRAD_DIR);
    return (sinxos_grad_dir_t)v.num;
}

static inline int32_t sinxos_obj_get_style_bg_main_stop(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BG_MAIN_STOP);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_bg_grad_stop(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BG_GRAD_STOP);
    return (int32_t)v.num;
}

static inline sinxos_opa_t sinxos_obj_get_style_bg_main_opa(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BG_MAIN_OPA);
    return (sinxos_opa_t)v.num;
}

static inline sinxos_opa_t sinxos_obj_get_style_bg_grad_opa(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BG_GRAD_OPA);
    return (sinxos_opa_t)v.num;
}

static inline const sinxos_grad_dsc_t * sinxos_obj_get_style_bg_grad(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BG_GRAD);
    return (const sinxos_grad_dsc_t *)v.ptr;
}

static inline const void * sinxos_obj_get_style_bg_image_src(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BG_IMAGE_SRC);
    return (const void *)v.ptr;
}

static inline sinxos_opa_t sinxos_obj_get_style_bg_image_opa(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BG_IMAGE_OPA);
    return (sinxos_opa_t)v.num;
}

static inline sinxos_color_t sinxos_obj_get_style_bg_image_recolor(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BG_IMAGE_RECOLOR);
    return v.color;
}

static inline sinxos_color_t sinxos_obj_get_style_bg_image_recolor_filtered(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = _sinxos_obj_style_apply_color_filter(obj, part, sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BG_IMAGE_RECOLOR));
    return v.color;
}

static inline sinxos_opa_t sinxos_obj_get_style_bg_image_recolor_opa(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BG_IMAGE_RECOLOR_OPA);
    return (sinxos_opa_t)v.num;
}

static inline bool sinxos_obj_get_style_bg_image_tiled(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BG_IMAGE_TILED);
    return (bool)v.num;
}

static inline sinxos_color_t sinxos_obj_get_style_border_color(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BORDER_COLOR);
    return v.color;
}

static inline sinxos_color_t sinxos_obj_get_style_border_color_filtered(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = _sinxos_obj_style_apply_color_filter(obj, part, sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BORDER_COLOR));
    return v.color;
}

static inline sinxos_opa_t sinxos_obj_get_style_border_opa(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BORDER_OPA);
    return (sinxos_opa_t)v.num;
}

static inline int32_t sinxos_obj_get_style_border_width(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BORDER_WIDTH);
    return (int32_t)v.num;
}

static inline sinxos_border_side_t sinxos_obj_get_style_border_side(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BORDER_SIDE);
    return (sinxos_border_side_t)v.num;
}

static inline bool sinxos_obj_get_style_border_post(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BORDER_POST);
    return (bool)v.num;
}

static inline int32_t sinxos_obj_get_style_outline_width(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_OUTLINE_WIDTH);
    return (int32_t)v.num;
}

static inline sinxos_color_t sinxos_obj_get_style_outline_color(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_OUTLINE_COLOR);
    return v.color;
}

static inline sinxos_color_t sinxos_obj_get_style_outline_color_filtered(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = _sinxos_obj_style_apply_color_filter(obj, part, sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_OUTLINE_COLOR));
    return v.color;
}

static inline sinxos_opa_t sinxos_obj_get_style_outline_opa(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_OUTLINE_OPA);
    return (sinxos_opa_t)v.num;
}

static inline int32_t sinxos_obj_get_style_outline_pad(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_OUTLINE_PAD);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_shadow_width(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_SHADOW_WIDTH);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_shadow_offset_x(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_SHADOW_OFFSET_X);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_shadow_offset_y(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_SHADOW_OFFSET_Y);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_shadow_spread(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_SHADOW_SPREAD);
    return (int32_t)v.num;
}

static inline sinxos_color_t sinxos_obj_get_style_shadow_color(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_SHADOW_COLOR);
    return v.color;
}

static inline sinxos_color_t sinxos_obj_get_style_shadow_color_filtered(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = _sinxos_obj_style_apply_color_filter(obj, part, sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_SHADOW_COLOR));
    return v.color;
}

static inline sinxos_opa_t sinxos_obj_get_style_shadow_opa(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_SHADOW_OPA);
    return (sinxos_opa_t)v.num;
}

static inline sinxos_opa_t sinxos_obj_get_style_image_opa(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_IMAGE_OPA);
    return (sinxos_opa_t)v.num;
}

static inline sinxos_color_t sinxos_obj_get_style_image_recolor(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_IMAGE_RECOLOR);
    return v.color;
}

static inline sinxos_color_t sinxos_obj_get_style_image_recolor_filtered(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = _sinxos_obj_style_apply_color_filter(obj, part, sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_IMAGE_RECOLOR));
    return v.color;
}

static inline sinxos_opa_t sinxos_obj_get_style_image_recolor_opa(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_IMAGE_RECOLOR_OPA);
    return (sinxos_opa_t)v.num;
}

static inline int32_t sinxos_obj_get_style_line_width(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_LINE_WIDTH);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_line_dash_width(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_LINE_DASH_WIDTH);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_line_dash_gap(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_LINE_DASH_GAP);
    return (int32_t)v.num;
}

static inline bool sinxos_obj_get_style_line_rounded(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_LINE_ROUNDED);
    return (bool)v.num;
}

static inline sinxos_color_t sinxos_obj_get_style_line_color(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_LINE_COLOR);
    return v.color;
}

static inline sinxos_color_t sinxos_obj_get_style_line_color_filtered(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = _sinxos_obj_style_apply_color_filter(obj, part, sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_LINE_COLOR));
    return v.color;
}

static inline sinxos_opa_t sinxos_obj_get_style_line_opa(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_LINE_OPA);
    return (sinxos_opa_t)v.num;
}

static inline int32_t sinxos_obj_get_style_arc_width(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_ARC_WIDTH);
    return (int32_t)v.num;
}

static inline bool sinxos_obj_get_style_arc_rounded(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_ARC_ROUNDED);
    return (bool)v.num;
}

static inline sinxos_color_t sinxos_obj_get_style_arc_color(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_ARC_COLOR);
    return v.color;
}

static inline sinxos_color_t sinxos_obj_get_style_arc_color_filtered(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = _sinxos_obj_style_apply_color_filter(obj, part, sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_ARC_COLOR));
    return v.color;
}

static inline sinxos_opa_t sinxos_obj_get_style_arc_opa(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_ARC_OPA);
    return (sinxos_opa_t)v.num;
}

static inline const void * sinxos_obj_get_style_arc_image_src(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_ARC_IMAGE_SRC);
    return (const void *)v.ptr;
}

static inline sinxos_color_t sinxos_obj_get_style_text_color(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TEXT_COLOR);
    return v.color;
}

static inline sinxos_color_t sinxos_obj_get_style_text_color_filtered(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = _sinxos_obj_style_apply_color_filter(obj, part, sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TEXT_COLOR));
    return v.color;
}

static inline sinxos_opa_t sinxos_obj_get_style_text_opa(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TEXT_OPA);
    return (sinxos_opa_t)v.num;
}

static inline const sinxos_font_t * sinxos_obj_get_style_text_font(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TEXT_FONT);
    return (const sinxos_font_t *)v.ptr;
}

static inline int32_t sinxos_obj_get_style_text_letter_space(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TEXT_LETTER_SPACE);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_text_line_space(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TEXT_LINE_SPACE);
    return (int32_t)v.num;
}

static inline sinxos_text_decor_t sinxos_obj_get_style_text_decor(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TEXT_DECOR);
    return (sinxos_text_decor_t)v.num;
}

static inline sinxos_text_align_t sinxos_obj_get_style_text_align(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TEXT_ALIGN);
    return (sinxos_text_align_t)v.num;
}

static inline int32_t sinxos_obj_get_style_radius(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_RADIUS);
    return (int32_t)v.num;
}

static inline bool sinxos_obj_get_style_clip_corner(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_CLIP_CORNER);
    return (bool)v.num;
}

static inline sinxos_opa_t sinxos_obj_get_style_opa(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_OPA);
    return (sinxos_opa_t)v.num;
}

static inline sinxos_opa_t sinxos_obj_get_style_opa_layered(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_OPA_LAYERED);
    return (sinxos_opa_t)v.num;
}

static inline const sinxos_color_filter_dsc_t * sinxos_obj_get_style_color_filter_dsc(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_COLOR_FILTER_DSC);
    return (const sinxos_color_filter_dsc_t *)v.ptr;
}

static inline sinxos_opa_t sinxos_obj_get_style_color_filter_opa(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_COLOR_FILTER_OPA);
    return (sinxos_opa_t)v.num;
}

static inline const sinxos_anim_t * sinxos_obj_get_style_anim(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_ANIM);
    return (const sinxos_anim_t *)v.ptr;
}

static inline uint32_t sinxos_obj_get_style_anim_duration(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_ANIM_DURATION);
    return (uint32_t)v.num;
}

static inline const sinxos_style_transition_dsc_t* sinxos_obj_get_style_transition(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_TRANSITION);
    return (const sinxos_style_transition_dsc_t *)v.ptr;
}

static inline sinxos_blend_mode_t sinxos_obj_get_style_blend_mode(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BLEND_MODE);
    return (sinxos_blend_mode_t)v.num;
}

static inline uint16_t sinxos_obj_get_style_layout(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_LAYOUT);
    return (uint16_t)v.num;
}

static inline sinxos_base_dir_t sinxos_obj_get_style_base_dir(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_BASE_DIR);
    return (sinxos_base_dir_t)v.num;
}

#ifdef CONFIG_USE_FLEX

static inline sinxos_flex_flow_t sinxos_obj_get_style_flex_flow(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_FLEX_FLOW);
    return (sinxos_flex_flow_t)v.num;
}

static inline sinxos_flex_align_t sinxos_obj_get_style_flex_main_place(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_FLEX_MAIN_PLACE);
    return (sinxos_flex_align_t)v.num;
}

static inline sinxos_flex_align_t sinxos_obj_get_style_flex_cross_place(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_FLEX_CROSS_PLACE);
    return (sinxos_flex_align_t)v.num;
}

static inline sinxos_flex_align_t sinxos_obj_get_style_flex_track_place(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_FLEX_TRACK_PLACE);
    return (sinxos_flex_align_t)v.num;
}

static inline uint8_t sinxos_obj_get_style_flex_grow(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_FLEX_GROW);
    return (uint8_t)v.num;
}

#endif /*CONFIG_USE_FLEX*/

#ifdef CONFIG_USE_GRID

static inline const int32_t * sinxos_obj_get_style_grid_column_dsc_array(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_GRID_COLUMN_DSC_ARRAY);
    return (const int32_t *)v.ptr;
}

static inline sinxos_grid_align_t sinxos_obj_get_style_grid_column_align(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_GRID_COLUMN_ALIGN);
    return (sinxos_grid_align_t)v.num;
}

static inline const int32_t * sinxos_obj_get_style_grid_row_dsc_array(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_GRID_ROW_DSC_ARRAY);
    return (const int32_t *)v.ptr;
}

static inline sinxos_grid_align_t sinxos_obj_get_style_grid_row_align(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_GRID_ROW_ALIGN);
    return (sinxos_grid_align_t)v.num;
}

static inline int32_t sinxos_obj_get_style_grid_cell_column_pos(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_GRID_CELL_COLUMN_POS);
    return (int32_t)v.num;
}

static inline sinxos_grid_align_t sinxos_obj_get_style_grid_cell_x_align(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_GRID_CELL_X_ALIGN);
    return (sinxos_grid_align_t)v.num;
}

static inline int32_t sinxos_obj_get_style_grid_cell_column_span(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_GRID_CELL_COLUMN_SPAN);
    return (int32_t)v.num;
}

static inline int32_t sinxos_obj_get_style_grid_cell_row_pos(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_GRID_CELL_ROW_POS);
    return (int32_t)v.num;
}

static inline sinxos_grid_align_t sinxos_obj_get_style_grid_cell_y_align(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_GRID_CELL_Y_ALIGN);
    return (sinxos_grid_align_t)v.num;
}

static inline int32_t sinxos_obj_get_style_grid_cell_row_span(const sinxos_obj_t * obj, uint32_t part)
{
    sinxos_style_value_t v = sinxos_obj_get_style_prop(obj, part, SINXOS_STYLE_GRID_CELL_ROW_SPAN);
    return (int32_t)v.num;
}

#endif /*CONFIG_USE_GRID*/

void sinxos_obj_set_style_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_min_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_max_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_height(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_min_height(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_max_height(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_length(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_x(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_y(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_align(sinxos_obj_t * obj, sinxos_align_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_transform_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_transform_height(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_translate_x(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_translate_y(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_transform_scale_x(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_transform_scale_y(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_transform_rotation(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_transform_pivot_x(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_transform_pivot_y(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_transform_skew_x(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_transform_skew_y(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_pad_top(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_pad_bottom(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_pad_left(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_pad_right(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_pad_row(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_pad_column(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_margin_top(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_margin_bottom(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_margin_left(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_margin_right(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_bg_color(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_bg_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_bg_grad_color(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_bg_grad_dir(sinxos_obj_t * obj, sinxos_grad_dir_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_bg_main_stop(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_bg_grad_stop(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_bg_main_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_bg_grad_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_bg_grad(sinxos_obj_t * obj, const sinxos_grad_dsc_t * value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_bg_image_src(sinxos_obj_t * obj, const void * value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_bg_image_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_bg_image_recolor(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_bg_image_recolor_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_bg_image_tiled(sinxos_obj_t * obj, bool value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_border_color(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_border_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_border_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_border_side(sinxos_obj_t * obj, sinxos_border_side_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_border_post(sinxos_obj_t * obj, bool value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_outline_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_outline_color(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_outline_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_outline_pad(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_shadow_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_shadow_offset_x(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_shadow_offset_y(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_shadow_spread(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_shadow_color(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_shadow_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_image_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_image_recolor(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_image_recolor_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_line_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_line_dash_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_line_dash_gap(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_line_rounded(sinxos_obj_t * obj, bool value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_line_color(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_line_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_arc_width(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_arc_rounded(sinxos_obj_t * obj, bool value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_arc_color(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_arc_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_arc_image_src(sinxos_obj_t * obj, const void * value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_text_color(sinxos_obj_t * obj, sinxos_color_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_text_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_text_font(sinxos_obj_t * obj, const sinxos_font_t * value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_text_letter_space(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_text_line_space(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_text_decor(sinxos_obj_t * obj, sinxos_text_decor_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_text_align(sinxos_obj_t * obj, sinxos_text_align_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_radius(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_clip_corner(sinxos_obj_t * obj, bool value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_opa_layered(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_color_filter_dsc(sinxos_obj_t * obj, const sinxos_color_filter_dsc_t * value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_color_filter_opa(sinxos_obj_t * obj, sinxos_opa_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_anim(sinxos_obj_t * obj, const sinxos_anim_t * value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_anim_duration(sinxos_obj_t * obj, uint32_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_transition(sinxos_obj_t * obj, const sinxos_style_transition_dsc_t * value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_blend_mode(sinxos_obj_t * obj, sinxos_blend_mode_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_layout(sinxos_obj_t * obj, uint16_t value, sinxos_style_selector_t selector);

void sinxos_obj_set_style_base_dir(sinxos_obj_t * obj, sinxos_base_dir_t value, sinxos_style_selector_t selector);

#ifdef CONFIG_USE_FLEX
    void sinxos_obj_set_style_flex_flow(sinxos_obj_t * obj, sinxos_flex_flow_t value, sinxos_style_selector_t selector);
    
    void sinxos_obj_set_style_flex_main_place(sinxos_obj_t * obj, sinxos_flex_align_t value, sinxos_style_selector_t selector);
    
    void sinxos_obj_set_style_flex_cross_place(sinxos_obj_t * obj, sinxos_flex_align_t value, sinxos_style_selector_t selector);
    
    void sinxos_obj_set_style_flex_track_place(sinxos_obj_t * obj, sinxos_flex_align_t value, sinxos_style_selector_t selector);
    
    void sinxos_obj_set_style_flex_grow(sinxos_obj_t * obj, uint8_t value, sinxos_style_selector_t selector);
#endif /*CONFIG_USE_FLEX*/

#ifdef CONFIG_USE_GRID
    void sinxos_obj_set_style_grid_column_dsc_array(sinxos_obj_t * obj, const int32_t * value, sinxos_style_selector_t selector);
    
    void sinxos_obj_set_style_grid_column_align(sinxos_obj_t * obj, sinxos_grid_align_t value, sinxos_style_selector_t selector);
    
    void sinxos_obj_set_style_grid_row_dsc_array(sinxos_obj_t * obj, const int32_t * value, sinxos_style_selector_t selector);
    
    void sinxos_obj_set_style_grid_row_align(sinxos_obj_t * obj, sinxos_grid_align_t value, sinxos_style_selector_t selector);
    
    void sinxos_obj_set_style_grid_cell_column_pos(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);
    
    void sinxos_obj_set_style_grid_cell_x_align(sinxos_obj_t * obj, sinxos_grid_align_t value, sinxos_style_selector_t selector);
    
    void sinxos_obj_set_style_grid_cell_column_span(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);
    
    void sinxos_obj_set_style_grid_cell_row_pos(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);
    
    void sinxos_obj_set_style_grid_cell_y_align(sinxos_obj_t * obj, sinxos_grid_align_t value, sinxos_style_selector_t selector);
    
    void sinxos_obj_set_style_grid_cell_row_span(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector);
#endif /*CONFIG_USE_GRID*/


static inline void sinxos_obj_set_style_pad_all(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_obj_set_style_pad_left(obj, value, selector);
    sinxos_obj_set_style_pad_right(obj, value, selector);
    sinxos_obj_set_style_pad_top(obj, value, selector);
    sinxos_obj_set_style_pad_bottom(obj, value, selector);
}

static inline void sinxos_obj_set_style_pad_hor(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_obj_set_style_pad_left(obj, value, selector);
    sinxos_obj_set_style_pad_right(obj, value, selector);
}

static inline void sinxos_obj_set_style_pad_ver(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_obj_set_style_pad_top(obj, value, selector);
    sinxos_obj_set_style_pad_bottom(obj, value, selector);
}

static inline void sinxos_obj_set_style_margin_all(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_obj_set_style_margin_left(obj, value, selector);
    sinxos_obj_set_style_margin_right(obj, value, selector);
    sinxos_obj_set_style_margin_top(obj, value, selector);
    sinxos_obj_set_style_margin_bottom(obj, value, selector);
}

static inline void sinxos_obj_set_style_margin_hor(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_obj_set_style_margin_left(obj, value, selector);
    sinxos_obj_set_style_margin_right(obj, value, selector);
}

static inline void sinxos_obj_set_style_margin_ver(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_obj_set_style_margin_top(obj, value, selector);
    sinxos_obj_set_style_margin_bottom(obj, value, selector);
}

static inline void sinxos_obj_set_style_pad_gap(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_obj_set_style_pad_row(obj, value, selector);
    sinxos_obj_set_style_pad_column(obj, value, selector);
}

static inline void sinxos_obj_set_style_size(sinxos_obj_t * obj, int32_t width, int32_t height, sinxos_style_selector_t selector)
{
    sinxos_obj_set_style_width(obj, width, selector);
    sinxos_obj_set_style_height(obj, height, selector);
}

static inline void sinxos_obj_set_style_transform_scale(sinxos_obj_t * obj, int32_t value, sinxos_style_selector_t selector)
{
    sinxos_obj_set_style_transform_scale_x(obj, value, selector);
    sinxos_obj_set_style_transform_scale_y(obj, value, selector);
}

static inline int32_t sinxos_obj_get_style_space_left(const sinxos_obj_t * obj, uint32_t part)
{
    int32_t padding = sinxos_obj_get_style_pad_left(obj, part);
    int32_t border_width = sinxos_obj_get_style_border_width(obj, part);
    sinxos_border_side_t border_side = sinxos_obj_get_style_border_side(obj, part);
    return (border_side & SINXOS_BORDER_SIDE_LEFT) ? padding + border_width : padding;
}

static inline int32_t sinxos_obj_get_style_space_right(const sinxos_obj_t * obj, uint32_t part)
{
    int32_t padding = sinxos_obj_get_style_pad_right(obj, part);
    int32_t border_width = sinxos_obj_get_style_border_width(obj, part);
    sinxos_border_side_t border_side = sinxos_obj_get_style_border_side(obj, part);
    return (border_side & SINXOS_BORDER_SIDE_RIGHT) ? padding + border_width : padding;
}

static inline int32_t sinxos_obj_get_style_space_top(const sinxos_obj_t * obj, uint32_t part)
{
    int32_t padding = sinxos_obj_get_style_pad_top(obj, part);
    int32_t border_width = sinxos_obj_get_style_border_width(obj, part);
    sinxos_border_side_t border_side = sinxos_obj_get_style_border_side(obj, part);
    return (border_side & SINXOS_BORDER_SIDE_TOP) ? padding + border_width : padding;
}

static inline int32_t sinxos_obj_get_style_space_bottom(const sinxos_obj_t * obj, uint32_t part)
{
    int32_t padding = sinxos_obj_get_style_pad_bottom(obj, part);
    int32_t border_width = sinxos_obj_get_style_border_width(obj, part);
    sinxos_border_side_t border_side = sinxos_obj_get_style_border_side(obj, part);
    return (border_side & SINXOS_BORDER_SIDE_BOTTOM) ? padding + border_width : padding;
}

sinxos_text_align_t sinxos_obj_calculate_style_text_align(const sinxos_obj_t * obj, sinxos_part_t part, const char * txt);

static inline int32_t sinxos_obj_get_style_transform_scale_x_safe(const sinxos_obj_t * obj, uint32_t part)
{
    int16_t zoom = sinxos_obj_get_style_transform_scale_x(obj, part);
    return zoom != 0 ? zoom : 1;
}

static inline int32_t sinxos_obj_get_style_transform_scale_y_safe(const sinxos_obj_t * obj, uint32_t part)
{
    int16_t zoom = sinxos_obj_get_style_transform_scale_y(obj, part);
    return zoom != 0 ? zoom : 1;
}

/**
 * Get the `opa` style property from all parents and multiply and `>> 8` them.
 * @param obj       the object whose opacity should be get
 * @param part      the part whose opacity should be get. Non-MAIN parts will consider the `opa` of the MAIN part too
 * @return          the final opacity considering the parents' opacity too
 */
sinxos_opa_t sinxos_obj_get_style_opa_recursive(const sinxos_obj_t * obj, sinxos_part_t part);


#ifdef __cplusplus
} /*extern "C"*/
#endif


