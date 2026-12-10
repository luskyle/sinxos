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
#include "sinxos/gui/core/draw/sinxos-draw.h"
#include "sinxos/gui/core/draw/sw/sinxos-draw-sw-mask.h"

#ifdef CONFIG_USE_SW

typedef struct _sinxos_draw_sw_blend_dsc_t{
    const sinxos_area_t * blend_area;   /**< The area with absolute coordinates to draw on `layer->buf`
                                     *   will be clipped to `layer->clip_area` */
    const void * src_buf;     /**< Pointer to an image to blend. If set `fill_color` is ignored */
    uint32_t src_stride;
    sinxos_color_format_t src_color_format;
    const sinxos_area_t * src_area;
    sinxos_opa_t opa;                   /**< The overall opacity*/
    sinxos_color_t color;               /**< Fill color*/
    const sinxos_opa_t * mask_buf;      /**< NULL if ignored, or an alpha mask to apply on `blend_area`*/
    sinxos_draw_sw_mask_res_t mask_res;    /**< The result of the previous mask operation */
    const sinxos_area_t * mask_area;    /**< The area of `mask_buf` with absolute coordinates*/
    int32_t mask_stride;
    sinxos_blend_mode_t blend_mode;     /**< E.g. SINXOS_BLEND_MODE_ADDITIVE*/
} sinxos_draw_sw_blend_dsc_t;

typedef struct {
    void * dest_buf;
    int32_t dest_w;
    int32_t dest_h;
    int32_t dest_stride;
    const sinxos_opa_t * mask_buf;
    int32_t mask_stride;
    sinxos_color_t color;
    sinxos_opa_t opa;
} _sinxos_draw_sw_blend_fill_dsc_t;

typedef struct {
    void * dest_buf;
    int32_t dest_w;
    int32_t dest_h;
    int32_t dest_stride;
    const sinxos_opa_t * mask_buf;
    int32_t mask_stride;
    const void * src_buf;
    int32_t src_stride;
    sinxos_color_format_t src_color_format;
    sinxos_opa_t opa;
    sinxos_blend_mode_t blend_mode;
} _sinxos_draw_sw_blend_image_dsc_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Call the blend function of the `layer`.
 * @param draw_unit     pointer to a draw unit
 * @param dsc           pointer to an initialized blend descriptor
 */
void sinxos_draw_sw_blend(sinxos_draw_unit_t * draw_unit, const sinxos_draw_sw_blend_dsc_t * dsc);

void sinxos_draw_sw_blend_color_to_argb8888(_sinxos_draw_sw_blend_fill_dsc_t * dsc);

void sinxos_draw_sw_blend_image_to_argb8888(_sinxos_draw_sw_blend_image_dsc_t * dsc);

void sinxos_draw_sw_blend_color_to_rgb565(_sinxos_draw_sw_blend_fill_dsc_t * dsc);

void sinxos_draw_sw_blend_image_to_rgb565(_sinxos_draw_sw_blend_image_dsc_t * dsc);

#ifdef CONFIG_USE_OPENCL
void sinxos_draw_sw_blend_color_to_rgb565_opencl(_sinxos_draw_sw_blend_fill_dsc_t * dsc);
#endif

void sinxos_draw_sw_blend_color_to_rgb888(_sinxos_draw_sw_blend_fill_dsc_t * dsc, uint32_t dest_px_size);

void sinxos_draw_sw_blend_image_to_rgb888(_sinxos_draw_sw_blend_image_dsc_t * dsc, uint32_t dest_px_size);


#endif /*CONFIG_USE_SW*/

#ifdef __cplusplus
} /*extern "C"*/
#endif
