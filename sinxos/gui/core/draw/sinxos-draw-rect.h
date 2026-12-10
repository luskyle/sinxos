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


#include "sinxos/gui/ltd-gui.h"
#include "sinxos/gui/core/misc/ltd-gui-types.h"
#include "sinxos/gui/core/misc/ltd-style.h"
#include "sinxos/gui/core/draw/ltd-draw.h"
#include "sinxos/gui/core/misc/ltd-color.h"
#include "sinxos/gui/core/misc/ltd-area.h"
#include "sinxos/gui/core/draw/sw/ltd-draw-sw-gradient.h"


#define LTD_RADIUS_CIRCLE        0x7FFF /**< A very big radius to always draw as circle*/
LTD_EXPORT_CONST_INT(LTD_RADIUS_CIRCLE);


typedef struct _ltd_draw_rect_dsc_t{
    ltd_draw_dsc_base_t base;

    int32_t radius;

    /*Background*/
    ltd_opa_t bg_opa;
    ltd_color_t bg_color;        /**< First element of a gradient is a color, so it maps well here*/
    struct _ltd_grad_dsc_t bg_grad;

    /*Background img*/
    const void * bg_image_src;
    const void * bg_image_symbol_font;
    ltd_color_t bg_image_recolor;
    ltd_opa_t bg_image_opa;
    ltd_opa_t bg_image_recolor_opa;
    uint8_t bg_image_tiled;

    /*Border*/
    ltd_color_t border_color;
    int32_t border_width;
    ltd_opa_t border_opa;
    ltd_border_side_t border_side : 5;
    uint8_t border_post : 1; /*The border will be drawn later*/

    /*Outline*/
    ltd_color_t outline_color;
    int32_t outline_width;
    int32_t outline_pad;
    ltd_opa_t outline_opa;

    /*Shadow*/
    ltd_color_t shadow_color;
    int32_t shadow_width;
    int32_t shadow_offset_x;
    int32_t shadow_offset_y;
    int32_t shadow_spread;
    ltd_opa_t shadow_opa;
} ltd_draw_rect_dsc_t;

typedef struct _ltd_draw_fill_dsc_t{
    ltd_draw_dsc_base_t base;
    int32_t radius;
    ltd_opa_t opa;
    ltd_color_t color;
    ltd_grad_dsc_t grad;
} ltd_draw_fill_dsc_t;

typedef struct _ltd_draw_border_dsc_t{
    ltd_draw_dsc_base_t base;
    int32_t radius;
    ltd_color_t color;
    int32_t width;
    ltd_opa_t opa;
    ltd_border_side_t side : 5;
} ltd_draw_border_dsc_t;

typedef struct _ltd_draw_box_shadow_dsc_t{
    ltd_draw_dsc_base_t base;
    int32_t radius;
    ltd_color_t color;
    int32_t width;
    int32_t spread;
    int32_t ofs_x;
    int32_t ofs_y;
    ltd_opa_t opa;
    uint8_t bg_cover    : 1;
} ltd_draw_box_shadow_dsc_t;


/**
 * Initialize a rectangle draw descriptor.
 * @param dsc       pointer to a draw descriptor
 */
void ltd_draw_rect_dsc_init(ltd_draw_rect_dsc_t * dsc);

/**
 * Initialize a fill draw descriptor.
 * @param dsc       pointer to a draw descriptor
 */
void ltd_draw_fill_dsc_init(ltd_draw_fill_dsc_t * dsc);

/**
 * Initialize a border draw descriptor.
 * @param dsc       pointer to a draw descriptor
 */
void ltd_draw_border_dsc_init(ltd_draw_border_dsc_t * dsc);

/**
 * Initialize a box shadow draw descriptor.
 * @param dsc       pointer to a draw descriptor
 */
void ltd_draw_box_shadow_dsc_init(ltd_draw_box_shadow_dsc_t * dsc);

/**
 * The rectangle is a wrapper for fill, border, bg. image and box shadow.
 * Internally fill, border, image and box shadow draw tasks will be created.
 * @param layer         pointer to a layer
 * @param dsc           pointer to an initialized draw descriptor variable
 * @param coords        the coordinates of the rectangle
 */
void ltd_draw_rect(ltd_layer_t * layer, const ltd_draw_rect_dsc_t * dsc, const ltd_area_t * coords);


#ifdef __cplusplus
} /*extern "C"*/
#endif
