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


#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/core/misc/sinxos-gui-types.h"
#include "sinxos/gui/core/misc/sinxos-style.h"
#include "sinxos/gui/core/draw/sinxos-draw.h"
#include "sinxos/gui/core/misc/sinxos-color.h"
#include "sinxos/gui/core/misc/sinxos-area.h"
#include "sinxos/gui/core/draw/sw/sinxos-draw-sw-gradient.h"


#define SINXOS_RADIUS_CIRCLE        0x7FFF /**< A very big radius to always draw as circle*/
SINXOS_EXPORT_CONST_INT(SINXOS_RADIUS_CIRCLE);


typedef struct _sinxos_draw_rect_dsc_t{
    sinxos_draw_dsc_base_t base;

    int32_t radius;

    /*Background*/
    sinxos_opa_t bg_opa;
    sinxos_color_t bg_color;        /**< First element of a gradient is a color, so it maps well here*/
    struct _sinxos_grad_dsc_t bg_grad;

    /*Background img*/
    const void * bg_image_src;
    const void * bg_image_symbol_font;
    sinxos_color_t bg_image_recolor;
    sinxos_opa_t bg_image_opa;
    sinxos_opa_t bg_image_recolor_opa;
    uint8_t bg_image_tiled;

    /*Border*/
    sinxos_color_t border_color;
    int32_t border_width;
    sinxos_opa_t border_opa;
    sinxos_border_side_t border_side : 5;
    uint8_t border_post : 1; /*The border will be drawn later*/

    /*Outline*/
    sinxos_color_t outline_color;
    int32_t outline_width;
    int32_t outline_pad;
    sinxos_opa_t outline_opa;

    /*Shadow*/
    sinxos_color_t shadow_color;
    int32_t shadow_width;
    int32_t shadow_offset_x;
    int32_t shadow_offset_y;
    int32_t shadow_spread;
    sinxos_opa_t shadow_opa;
} sinxos_draw_rect_dsc_t;

typedef struct _sinxos_draw_fill_dsc_t{
    sinxos_draw_dsc_base_t base;
    int32_t radius;
    sinxos_opa_t opa;
    sinxos_color_t color;
    sinxos_grad_dsc_t grad;
} sinxos_draw_fill_dsc_t;

typedef struct _sinxos_draw_border_dsc_t{
    sinxos_draw_dsc_base_t base;
    int32_t radius;
    sinxos_color_t color;
    int32_t width;
    sinxos_opa_t opa;
    sinxos_border_side_t side : 5;
} sinxos_draw_border_dsc_t;

typedef struct _sinxos_draw_box_shadow_dsc_t{
    sinxos_draw_dsc_base_t base;
    int32_t radius;
    sinxos_color_t color;
    int32_t width;
    int32_t spread;
    int32_t ofs_x;
    int32_t ofs_y;
    sinxos_opa_t opa;
    uint8_t bg_cover    : 1;
} sinxos_draw_box_shadow_dsc_t;


/**
 * Initialize a rectangle draw descriptor.
 * @param dsc       pointer to a draw descriptor
 */
void sinxos_draw_rect_dsc_init(sinxos_draw_rect_dsc_t * dsc);

/**
 * Initialize a fill draw descriptor.
 * @param dsc       pointer to a draw descriptor
 */
void sinxos_draw_fill_dsc_init(sinxos_draw_fill_dsc_t * dsc);

/**
 * Initialize a border draw descriptor.
 * @param dsc       pointer to a draw descriptor
 */
void sinxos_draw_border_dsc_init(sinxos_draw_border_dsc_t * dsc);

/**
 * Initialize a box shadow draw descriptor.
 * @param dsc       pointer to a draw descriptor
 */
void sinxos_draw_box_shadow_dsc_init(sinxos_draw_box_shadow_dsc_t * dsc);

/**
 * The rectangle is a wrapper for fill, border, bg. image and box shadow.
 * Internally fill, border, image and box shadow draw tasks will be created.
 * @param layer         pointer to a layer
 * @param dsc           pointer to an initialized draw descriptor variable
 * @param coords        the coordinates of the rectangle
 */
void sinxos_draw_rect(sinxos_layer_t * layer, const sinxos_draw_rect_dsc_t * dsc, const sinxos_area_t * coords);


#ifdef __cplusplus
} /*extern "C"*/
#endif
