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
#include "sinxos/gui/core/draw/ltd-draw.h"
#include "sinxos/gui/core/draw/ltd-image-buf.h"
#include "sinxos/gui/core/draw/ltd-image-decoder.h"


typedef struct _ltd_draw_image_sup_t{
    ltd_color_t alpha_color;
    const ltd_color32_t * palette;
    uint32_t palette_size   : 9;
} ltd_draw_image_sup_t;

struct _ltd_draw_image_dsc_t {
    ltd_draw_dsc_base_t base;

    const void * src;
    ltd_image_header_t header;

    int32_t rotation;
    int32_t scale_x;
    int32_t scale_y;
    int32_t skew_x;
    int32_t skew_y;
    ltd_point_t pivot;

    ltd_color_t recolor;
    ltd_opa_t recolor_opa;

    ltd_opa_t opa;
    ltd_blend_mode_t blend_mode : 4;

    uint16_t antialias      : 1;
    uint16_t tile           : 1;
    ltd_draw_image_sup_t * sup;
};

/**
 * PErform the actual rendering of a decoded image
 * @param draw_unit         pointer to a draw unit
 * @param draw_dsc          the draw descriptor of the image
 * @param decoder_dsc       pointer to the decoded image's descriptor
 * @param sup               supplementary data
 * @param img_coords        the absolute coordinates of the image
 * @param clipped_img_area  the absolute clip coordinates
 */
typedef void (*ltd_draw_image_core_cb)(ltd_draw_unit_t * draw_unit, const ltd_draw_image_dsc_t * draw_dsc,
                                      const ltd_image_decoder_dsc_t * decoder_dsc, ltd_draw_image_sup_t * sup,
                                      const ltd_area_t * img_coords, const ltd_area_t * clipped_img_area);

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Initialize an image draw descriptor.
 * @param dsc       pointer to a draw descriptor
 */
void ltd_draw_image_dsc_init(ltd_draw_image_dsc_t * dsc);

/**
 * Create an image draw task
 * @param layer         pointer to a layer
 * @param dsc           pointer to an initialized draw descriptor
 * @param coords        the coordinates of the image
 */
void ltd_draw_image(ltd_layer_t * layer, const ltd_draw_image_dsc_t * dsc, const ltd_area_t * coords);

/**
 * Create a draw task to blend a layer to an other layer
 * @param layer         pointer to a layer
 * @param dsc           pointer to an initialized draw descriptor
 * @param coords        the coordinates of the layer
 */
void ltd_draw_layer(ltd_layer_t * layer, const ltd_draw_image_dsc_t * dsc, const ltd_area_t * coords);

/**
 * Get the type of an image source
 * @param src pointer to an image source:
 *  - pointer to an 'ltd_image_t' variable (image stored internally and compiled into the code)
 *  - a path to a file (e.g. "S:/folder/image.bin")
 *  - or a symbol (e.g. LTD_SYMBOL_CLOSE)
 * @return type of the image source LTD_IMAGE_SRC_VARIABLE/FILE/SYMBOL/UNKNOWN
 */
ltd_image_src_t ltd_image_src_get_type(const void * src);

/**
 * Can be used by draw units to handle the decoding and
 * prepare everything for the actual image rendering
 * @param draw_unit     pointer to a draw unit
 * @param draw_dsc      the draw descriptor of the image
 * @param coords        the absolute coordinates of the image
 * @param draw_core_cb  a callback to perform the actual rendering
 */
void _ltd_draw_image_normal_helper(ltd_draw_unit_t * draw_unit, const ltd_draw_image_dsc_t * draw_dsc, const ltd_area_t * coords, ltd_draw_image_core_cb draw_core_cb);

/**
 * Can be used by draw units for TILED images to handle the decoding and
 * prepare everything for the actual image rendering
 * @param draw_unit     pointer to a draw unit
 * @param draw_dsc      the draw descriptor of the image
 * @param coords        the absolute coordinates of the image
 * @param draw_core_cb  a callback to perform the actual rendering
 */
void _ltd_draw_image_tiled_helper(ltd_draw_unit_t * draw_unit, const ltd_draw_image_dsc_t * draw_dsc, const ltd_area_t * coords, ltd_draw_image_core_cb draw_core_cb);

#ifdef __cplusplus
} /*extern "C"*/
#endif
