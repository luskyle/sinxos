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

#ifdef CONFIG_USE_SW

#include "sinxos/gui/core/misc/sinxos-area.h"
#include "sinxos/gui/core/misc/sinxos-color.h"
#include "sinxos/gui/core/sinxos-display.h"
#include "sinxos/gui/core/draw/sinxos-draw-vector.h"
#include "sinxos/gui/core/draw/sinxos-draw-triangle.h"
#include "sinxos/gui/core/draw/sinxos-draw-mask.h"
#include "sinxos/gui/core/draw/sinxos-draw-label.h"
#include "sinxos/gui/core/draw/sinxos-draw-arc.h"

typedef struct {
    sinxos_draw_unit_t base_unit;
    sinxos_draw_task_t * task_act;
    uint32_t idx;
} sinxos_draw_sw_unit_t;

#if CONFIG_DRAW_SW_SHADOW_CACHE_SIZE
typedef struct {
    uint8_t cache[CONFIG_DRAW_SW_SHADOW_CACHE_SIZE * CONFIG_DRAW_SW_SHADOW_CACHE_SIZE];
    int32_t cache_size;
    int32_t cache_r;
} sinxos_draw_sw_shadow_cache_t;
#endif

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Initialize the SW renderer. Called in internally.
 * It creates as many SW renderers as defined in CONFIG_SW_DRAW_UNIT_CNT
 */
void sinxos_draw_sw_init(void);

/**
 * Deinitialize the SW renderers
 */
void sinxos_draw_sw_deinit(void);

/**
 * Fill an area using SW render. Handle gradient and radius.
 * @param draw_unit     pointer to a draw unit
 * @param dsc           the draw descriptor
 * @param coords        the coordinates of the rectangle
 */
void sinxos_draw_sw_fill(sinxos_draw_unit_t * draw_unit, const sinxos_draw_fill_dsc_t * dsc, const sinxos_area_t * coords);

/**
 * Draw border with SW render.
 * @param draw_unit     pointer to a draw unit
 * @param dsc           the draw descriptor
 * @param coords        the coordinates of the rectangle
 */
void sinxos_draw_sw_border(sinxos_draw_unit_t * draw_unit, const sinxos_draw_border_dsc_t * dsc, const sinxos_area_t * coords);

/**
 * Draw box shadow with SW render.
 * @param draw_unit     pointer to a draw unit
 * @param dsc           the draw descriptor
 * @param coords        the coordinates of the rectangle for which the box shadow should be drawn
 */
void sinxos_draw_sw_box_shadow(sinxos_draw_unit_t * draw_unit, const sinxos_draw_box_shadow_dsc_t * dsc, const sinxos_area_t * coords);

/**
 * Draw an image with SW render. It handles image decoding, tiling, transformations, and recoloring.
 * @param draw_unit     pointer to a draw unit
 * @param dsc           the draw descriptor
 * @param coords        the coordinates of the image
 */
void sinxos_draw_sw_image(sinxos_draw_unit_t * draw_unit, const sinxos_draw_image_dsc_t * draw_dsc, const sinxos_area_t * coords);

/**
 * Draw a label with SW render.
 * @param draw_unit     pointer to a draw unit
 * @param dsc           the draw descriptor
 * @param coords        the coordinates of the label
 */
void sinxos_draw_sw_label(sinxos_draw_unit_t * draw_unit, const sinxos_draw_label_dsc_t * dsc, const sinxos_area_t * coords);

/**
 * Draw an arc with SW render.
 * @param draw_unit     pointer to a draw unit
 * @param dsc           the draw descriptor
 * @param coords        the coordinates of the arc
 */
void sinxos_draw_sw_arc(sinxos_draw_unit_t * draw_unit, const sinxos_draw_arc_dsc_t * dsc, const sinxos_area_t * coords);

/**
 * Draw a line with SW render.
 * @param draw_unit     pointer to a draw unit
 * @param dsc           the draw descriptor
 */
void sinxos_draw_sw_line(sinxos_draw_unit_t * draw_unit, const sinxos_draw_line_dsc_t * dsc);

/**
 * Blend a layer with SW render
 * @param draw_unit     pointer to a draw unit
 * @param dsc           the draw descriptor
 * @param coords        the coordinates of the layer
 */
void sinxos_draw_sw_layer(sinxos_draw_unit_t * draw_unit, const sinxos_draw_image_dsc_t * draw_dsc, const sinxos_area_t * coords);

/**
 * Draw a triangle with SW render.
 * @param draw_unit     pointer to a draw unit
 * @param dsc           the draw descriptor
 */
void sinxos_draw_sw_triangle(sinxos_draw_unit_t * draw_unit, const sinxos_draw_triangle_dsc_t * dsc);

/**
 * Mask out a rectangle with radius from a current layer
 * @param draw_unit     pointer to a draw unit
 * @param dsc           the draw descriptor
 * @param coords        the coordinates of the mask
 */
void sinxos_draw_sw_mask_rect(sinxos_draw_unit_t * draw_unit, const sinxos_draw_mask_rect_dsc_t * dsc, const sinxos_area_t * coords);

/**
 * Used internally to get a transformed are of an image
 * @param draw_unit     pointer to a draw unit
 * @param dest_area     the area to calculate, i.e. get this area from the transformed image
 * @param src_buf       the source buffer
 * @param src_w         source buffer width in pixels
 * @param src_h         source buffer height in pixels
 * @param src_stride    source buffer stride in bytes
 * @param dsc           the draw descriptor
 * @param sup           supplementary data
 * @param cf            color format of the source buffer
 * @param dest_buf      the destination buffer
 */
void sinxos_draw_sw_transform(sinxos_draw_unit_t * draw_unit, const sinxos_area_t * dest_area, const void * src_buf,
                        int32_t src_w, int32_t src_h, int32_t src_stride,
                        const sinxos_draw_image_dsc_t * draw_dsc, const sinxos_draw_image_sup_t * sup, sinxos_color_format_t cf, void * dest_buf);

/**
 * Swap the upper and lower byte of an RGB565 buffer.
 * Might be required if a 8bit parallel port or an SPI port send the bytes in the wrong order.
 * The bytes will be swapped in place.
 * @param buf_size_px   number of pixels in the buffer
 */
void sinxos_draw_sw_rgb565_swap(void * buf, uint32_t buf_size_px);

/**
 * Rotate a buffer into an other buffer
 * @param src           the source buffer
 * @param dest          the destination buffer
 * @param src_width     source width in pixels
 * @param src_height    source height in pixels
 * @param src_sride     source stride in bytes (number of bytes in a row)
 * @param dest_stride   destination stride in bytes (number of bytes in a row)
 * @param rotation      SINXOS_DISPLAY_ROTATION_0/90/180/270
 * @param color_format  SINXOS_COLOR_FORMAT_RGB565/RGB888/XRGB8888/ARGB8888
 */
void sinxos_draw_sw_rotate(const void * src, void * dest, int32_t src_width, int32_t src_height, int32_t src_sride,
                    int32_t dest_stride, sinxos_display_rotation_t rotation, sinxos_color_format_t color_format);


#include "sinxos-draw-sw-blend.h"

#endif /*CONFIG_USE_SW*/

#ifdef __cplusplus
} /*extern "C"*/
#endif
