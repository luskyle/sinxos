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
#include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/gui/controls/sinxos-image.h"


extern const sinxos_obj_class_t sinxos_canvas_class;

/*Data of canvas*/
typedef struct {
    sinxos_image_t img;
    sinxos_draw_buf_t * draw_buf;
    sinxos_draw_buf_t static_buf;
} sinxos_canvas_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create a canvas object
 * @param parent     pointer to an object, it will be the parent of the new canvas
 * @return           pointer to the created canvas
 */
sinxos_obj_t * sinxos_canvas_create(sinxos_obj_t * parent);

/*=====================
 * Setter functions
 *====================*/

/**
 * Set a buffer for the canvas.
 * Use `sinxos_canvas_set_draw_buf` instead if you need to set a buffer with alignment requirement.
 * @param buf a buffer where the content of the canvas will be.
 * The required size is (lv_image_color_format_get_px_size(cf) * w) / 8 * h)
 * It can be allocated with `malloc()` or
 * it can be statically allocated array (e.g. static sinxos_color_t buf[100*50]) or
 * it can be an address in RAM or external SRAM
 * @param canvas pointer to a canvas object
 * @param w width of the canvas
 * @param h height of the canvas
 * @param cf color format. `LV_COLOR_FORMAT...`
 */
void sinxos_canvas_set_buffer(sinxos_obj_t * obj, void * buf, int32_t w, int32_t h, sinxos_color_format_t cf);

/**
 * Set a draw buffer for the canvas. A draw buffer either can be allocated by `sinxos_draw_buf_create()`
 * or defined statically by `SINXOS_DRAW_BUF_DEFINE`. When buffer start address and stride has alignment
 * requirement, it's recommended to use `sinxos_draw_buf_create`.
 * @param obj       pointer to a canvas object
 * @param draw_buf  pointer to a draw buffer
 */
void sinxos_canvas_set_draw_buf(sinxos_obj_t * obj, sinxos_draw_buf_t * draw_buf);

/**
 * Set a pixel's color and opacity
 * @param obj   pointer to a canvas
 * @param x     X coordinate of the pixel
 * @param y     Y coordinate of the pixel
 * @param color the color
 * @param opa   the opacity
 * @note        The following color formats are supported
 *              SINXOS_COLOR_FORMAT_I1/2/4/8, SINXOS_COLOR_FORMAT_A8,
 *              SINXOS_COLOR_FORMAT_RGB565, SINXOS_COLOR_FORMAT_RGB888,
 *              SINXOS_COLOR_FORMAT_XRGB8888, SINXOS_COLOR_FORMAT_ARGB8888
 */
void sinxos_canvas_set_px(sinxos_obj_t * obj, int32_t x, int32_t y, sinxos_color_t color, sinxos_opa_t opa);

/**
 * Set the palette color of a canvas for index format. Valid only for `SINXOS_COLOR_FORMAT_I1/2/4/8`
 * @param canvas    pointer to canvas object
 * @param id        the palette color to set:
 *                  - for `SINXOS_COLOR_FORMAT_I1`: 0..1
 *                  - for `SINXOS_COLOR_FORMAT_I2`: 0..3
 *                  - for `SINXOS_COLOR_FORMAT_I4`: 0..15
 *                  - for `SINXOS_COLOR_FORMAT_I8`: 0..255
 * @param c         the color to set
 */
void sinxos_canvas_set_palette(sinxos_obj_t * canvas, uint8_t id, sinxos_color32_t c);

/*=====================
 * Getter functions
 *====================*/

sinxos_draw_buf_t * sinxos_canvas_get_draw_buf(sinxos_obj_t * obj);

/**
 * Get a pixel's color and opacity
 * @param obj   pointer to a canvas
 * @param x     X coordinate of the pixel
 * @param y     Y coordinate of the pixel
 * @return      ARGB8888 color of the pixel
 */
sinxos_color32_t sinxos_canvas_get_px(sinxos_obj_t * obj, int32_t x, int32_t y);

/**
 * Get the image of the canvas as a pointer to an `sinxos_image_dsc_t` variable.
 * @param canvas    pointer to a canvas object
 * @return          pointer to the image descriptor.
 */
sinxos_image_dsc_t * sinxos_canvas_get_image(sinxos_obj_t * canvas);

/**
 * Return the pointer for the buffer.
 * It's recommended to use this function instead of the buffer form the
 * return value of sinxos_canvas_get_image() as is can be aligned
 * @param canvas    pointer to a canvas object
 * @return          pointer to the buffer
 */
const void * sinxos_canvas_get_buf(sinxos_obj_t * canvas);

/*=====================
 * Other functions
 *====================*/

/**
 * Copy a buffer to the canvas
 * @param canvas        pointer to a canvas object
 * @param canvas_area   the area of the canvas to copy
 * @param dest_buf      pointer to a buffer to store the copied data
 * @param dest_area     the area of the destination buffer to copy to. If omitted NULL, copy to the whole `dest_buf`
 */
void sinxos_canvas_copy_buf(sinxos_obj_t * obj, const sinxos_area_t * canvas_area, sinxos_draw_buf_t * dest_buf, const sinxos_area_t * dest_area);

/**
 * Fill the canvas with color
 * @param canvas    pointer to a canvas
 * @param color     the background color
 * @param opa       the desired opacity
 */
void sinxos_canvas_fill_bg(sinxos_obj_t * obj, sinxos_color_t color, sinxos_opa_t opa);

/**
 * Initialize a layer to use LVGL's generic draw functions (sinxos_draw_rect/label/...) on the canvas.
 * Needs to be usd in pair with `sinxos_canvas_finish_layer`.
 * @param canvas    pointer to a canvas
 * @param layer     pointer to a layer variable to initialize
 */
void sinxos_canvas_init_layer(sinxos_obj_t * canvas, sinxos_layer_t * layer);

/**
 * Wait until all the drawings are finished on layer.
 * Needs to be usd in pair with `sinxos_canvas_init_layer`.
 * @param canvas    pointer to a canvas
 * @param layer     pointer to a layer to finalize
 */
void sinxos_canvas_finish_layer(sinxos_obj_t * canvas, sinxos_layer_t * layer);

/**********************
 *      MACROS
 **********************/

#define SINXOS_CANVAS_BUF_SIZE(w, h, bpp, stride) (((((w * bpp + 7) >> 3) + stride - 1) & ~(stride - 1)) * h + CONFIG_DRAW_BUF_ALIGN)

/**
 * Just a wrapper to `SINXOS_CANVAS_BUF_SIZE` for bindings.
 */
static inline uint32_t sinxos_canvas_buf_size(int32_t w, int32_t h, uint8_t bpp, uint8_t stride)
{
    return (uint32_t)SINXOS_CANVAS_BUF_SIZE(w, h, bpp, stride);
}

#ifdef __cplusplus
} /*extern "C"*/
#endif
