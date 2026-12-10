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
#include "sinxos/gui/core/draw/sw/ltd-draw-sw-mask.h"

#ifdef CONFIG_USE_SW

typedef struct _ltd_draw_sw_blend_dsc_t{
    const ltd_area_t * blend_area;   /**< The area with absolute coordinates to draw on `layer->buf`
                                     *   will be clipped to `layer->clip_area` */
    const void * src_buf;     /**< Pointer to an image to blend. If set `fill_color` is ignored */
    uint32_t src_stride;
    ltd_color_format_t src_color_format;
    const ltd_area_t * src_area;
    ltd_opa_t opa;                   /**< The overall opacity*/
    ltd_color_t color;               /**< Fill color*/
    const ltd_opa_t * mask_buf;      /**< NULL if ignored, or an alpha mask to apply on `blend_area`*/
    ltd_draw_sw_mask_res_t mask_res;    /**< The result of the previous mask operation */
    const ltd_area_t * mask_area;    /**< The area of `mask_buf` with absolute coordinates*/
    int32_t mask_stride;
    ltd_blend_mode_t blend_mode;     /**< E.g. LTD_BLEND_MODE_ADDITIVE*/
} ltd_draw_sw_blend_dsc_t;

typedef struct {
    void * dest_buf;
    int32_t dest_w;
    int32_t dest_h;
    int32_t dest_stride;
    const ltd_opa_t * mask_buf;
    int32_t mask_stride;
    ltd_color_t color;
    ltd_opa_t opa;
} _ltd_draw_sw_blend_fill_dsc_t;

typedef struct {
    void * dest_buf;
    int32_t dest_w;
    int32_t dest_h;
    int32_t dest_stride;
    const ltd_opa_t * mask_buf;
    int32_t mask_stride;
    const void * src_buf;
    int32_t src_stride;
    ltd_color_format_t src_color_format;
    ltd_opa_t opa;
    ltd_blend_mode_t blend_mode;
} _ltd_draw_sw_blend_image_dsc_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Call the blend function of the `layer`.
 * @param draw_unit     pointer to a draw unit
 * @param dsc           pointer to an initialized blend descriptor
 */
void ltd_draw_sw_blend(ltd_draw_unit_t * draw_unit, const ltd_draw_sw_blend_dsc_t * dsc);

void ltd_draw_sw_blend_color_to_argb8888(_ltd_draw_sw_blend_fill_dsc_t * dsc);

void ltd_draw_sw_blend_image_to_argb8888(_ltd_draw_sw_blend_image_dsc_t * dsc);

void ltd_draw_sw_blend_color_to_rgb565(_ltd_draw_sw_blend_fill_dsc_t * dsc);

void ltd_draw_sw_blend_image_to_rgb565(_ltd_draw_sw_blend_image_dsc_t * dsc);

#ifdef CONFIG_USE_OPENCL
void ltd_draw_sw_blend_color_to_rgb565_opencl(_ltd_draw_sw_blend_fill_dsc_t * dsc);
#endif

void ltd_draw_sw_blend_color_to_rgb888(_ltd_draw_sw_blend_fill_dsc_t * dsc, uint32_t dest_px_size);

void ltd_draw_sw_blend_image_to_rgb888(_ltd_draw_sw_blend_image_dsc_t * dsc, uint32_t dest_px_size);


#endif /*CONFIG_USE_SW*/

#ifdef __cplusplus
} /*extern "C"*/
#endif
