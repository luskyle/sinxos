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
#include "sinxos/gui/core/misc/sinxos-color.h"
#include "sinxos/gui/core/misc/sinxos-area.h"
#include "sinxos/gui/core/draw/sinxos-image-buf.h"


/*Use this value to let LVGL calculate stride automatically*/
#define CONFIG_STRIDE_AUTO 0
SINXOS_EXPORT_CONST_INT(CONFIG_STRIDE_AUTO);


typedef struct {
    sinxos_image_header_t header;
    uint32_t data_size;     /*Total buf size in bytes*/
    void * data;
    void * unaligned_data;  /*Unaligned address of `data`, used internally by lvgl*/
} sinxos_draw_buf_t;

/**
 * Stride alignment for draw buffers.
 * It may vary between different color formats and hardware.
 * Refine it to suit your needs.
 */

#define _SINXOS_DRAW_BUF_STRIDE(w, cf) \
    ((((w) * SINXOS_COLOR_FORMAT_GET_BPP(cf) + 7) / 8 + (CONFIG_DRAW_BUF_STRIDE_ALIGN) - 1) & ~((CONFIG_DRAW_BUF_STRIDE_ALIGN) - 1))

#define _SINXOS_DRAW_BUF_SIZE(w, h, cf) (_SINXOS_DRAW_BUF_STRIDE(w, cf) * (h))

/**
 * Define a static draw buffer with the given width, height, and color format.
 * Stride alignment is set to CONFIG_DRAW_BUF_STRIDE_ALIGN.
 */
#define SINXOS_DRAW_BUF_DEFINE(name, _w, _h, _cf) \
    static uint8_t buf_##name[_SINXOS_DRAW_BUF_SIZE(_w, _h, _cf)]; \
    static sinxos_draw_buf_t name = { \
                                  .header = { \
                                              .w = (_w), \
                                              .h = (_h), \
                                              .cf = (_cf), \
                                              .flags = SINXOS_IMAGE_FLAGS_MODIFIABLE, \
                                              .stride = _SINXOS_DRAW_BUF_STRIDE(_w, _cf), \
                                            }, \
                                  .data_size = sizeof(buf_##name), \
                                  .data = buf_##name, \
                                  .unaligned_data = buf_##name, \
                                }

typedef void * (*sinxos_draw_buf_malloc_cb)(size_t size, sinxos_color_format_t color_format);

typedef void (*sinxos_draw_buf_free_cb)(void * draw_buf);

typedef void * (*sinxos_draw_buf_align_cb)(void * buf, sinxos_color_format_t color_format);

typedef void (*sinxos_draw_buf_invalidate_cache_cb)(void * buf, uint32_t stride, sinxos_color_format_t color_format, const sinxos_area_t * area);

typedef uint32_t (*sinxos_draw_buf_width_to_stride_cb)(uint32_t w, sinxos_color_format_t color_format);

typedef struct {
    sinxos_draw_buf_malloc_cb buf_malloc_cb;
    sinxos_draw_buf_free_cb buf_free_cb;
    sinxos_draw_buf_align_cb align_pointer_cb;
    sinxos_draw_buf_invalidate_cache_cb invalidate_cache_cb;
    sinxos_draw_buf_width_to_stride_cb width_to_stride_cb;
} sinxos_draw_buf_handlers_t;


/**
 * Called internally to initialize the draw_buf_handlers in sinxos_gui_global
 */
void _sinxos_draw_buf_init_handlers(void);

/**
 * Get the struct which holds the callbacks for draw buf management.
 * Custom callback can be set on the returned value
 * @return                  pointer to the struct of handlers
 */
sinxos_draw_buf_handlers_t * sinxos_draw_buf_get_handlers(void);

/**
 * Align the address of a buffer. The buffer needs to be large enough for the real data after alignment
 * @param buf           the data to align
 * @param color_format  the color format of the buffer
 * @return              the aligned buffer
 */
void * sinxos_draw_buf_align(void * buf, sinxos_color_format_t color_format);

/**
 * Invalidate the cache of the buffer
 * @param buf          a memory address to invalidate
 * @param stride       stride of the buffer
 * @param color_format color format of the buffer
 * @param area         the area to invalidate in the buffer
 */
void sinxos_draw_buf_invalidate_cache(void * buf, uint32_t stride, sinxos_color_format_t color_format, const sinxos_area_t * area);

/**
 * Calculate the stride in bytes based on a width and color format
 * @param w                 the width in pixels
 * @param color_format      the color format
 * @return                  the stride in bytes
 */
uint32_t sinxos_draw_buf_width_to_stride(uint32_t w, sinxos_color_format_t color_format);

/**
 * Clear an area on the buffer
 * @param draw_buf          pointer to draw buffer
 * @param a                 the area to clear, or NULL to clear the whole buffer
 */
void sinxos_draw_buf_clear(sinxos_draw_buf_t * draw_buf, const sinxos_area_t * a);

/**
 * Copy an area from a buffer to an other
 * @param dest      pointer to the destination draw buffer
 * @param dest_area the area to copy from the destination buffer, if NULL, use the whole buffer
 * @param src       pointer to the source draw buffer
 * @param src_area  the area to copy from the destination buffer, if NULL, use the whole buffer
 * @note `dest_area` and `src_area` should have the same width and height
 * @note  `dest` and `src` should have same color format. Color converting is not supported fow now.
 */
void sinxos_draw_buf_copy(sinxos_draw_buf_t * dest, const sinxos_area_t * dest_area, const sinxos_draw_buf_t * src, const sinxos_area_t * src_area);

/**
 * Note: Eventually, lv_draw_buf_malloc/free will be kept as private.
 *       For now, we use `create` to distinguish with malloc.
 *
 * Create an draw buf by allocating struct for `sinxos_draw_buf_t` and allocating a buffer for it
 * that meets specified requirements.
 *
 * @param w         the buffer width in pixels
 * @param h         the buffer height in pixels
 * @param cf        the color format for image
 * @param stride    the stride in bytes for image. Use 0 for automatic calculation based on
 *                  w, cf, and global stride alignment configuration.
 */
sinxos_draw_buf_t * sinxos_draw_buf_create(uint32_t w, uint32_t h, sinxos_color_format_t cf, uint32_t stride);

/**
 * Initialize a draw buf with the given buffer and parameters.
 * @param draw_buf  the draw buf to initialize
 * @param w         the buffer width in pixels
 * @param h         the buffer height in pixels
 * @param cf        the color format
 * @param stride    the stride in bytes. Use 0 for automatic calculation
 * @param data      the buffer used for drawing. Unaligned `data` will be aligned internally
 * @param data_size the size of the buffer in bytes
 * @return          return true on success, false otherwise
 */
bool sinxos_draw_buf_init(sinxos_draw_buf_t * draw_buf, uint32_t w, uint32_t h, sinxos_color_format_t cf, uint32_t stride, void * data, uint32_t data_size);

/**
 * Duplicate a draw buf with same image size, stride and color format. Copy the image data too.
 * @param draw_buf  the draw buf to duplicate
 * @return          the duplicated draw buf on success, NULL if failed
 */
sinxos_draw_buf_t * sinxos_draw_buf_dup(const sinxos_draw_buf_t * draw_buf);

/**
 * Keep using the existing memory, reshape the draw buffer to the given width and height.
 * Return NULL if data_size is smaller than the required size.
 * @param draw_buf  pointer to a draw buffer
 * @param cf        the new color format, use 0 or SINXOS_COLOR_FORMAT_UNKNOWN to keep using the original color format.
 * @param w         the new width in pixels
 * @param h         the new height in pixels
 * @param stride    the stride in bytes for image. Use 0 for automatic calculation.
 */
sinxos_draw_buf_t * sinxos_draw_buf_reshape(sinxos_draw_buf_t * draw_buf, sinxos_color_format_t cf, uint32_t w, uint32_t h, uint32_t stride);

/**
 * Destroy a draw buf by free the actual buffer if it's marked as SINXOS_IMAGE_FLAGS_MODIFIABLE in header.
 * Then free the sinxos_draw_buf_t struct.
 */
void sinxos_draw_buf_destroy(sinxos_draw_buf_t * buf);

/**
 * Return pointer to the buffer at the given coordinates
 */
void * sinxos_draw_buf_goto_xy(const sinxos_draw_buf_t * buf, uint32_t x, uint32_t y);

/**
 * Adjust the stride of a draw buf.
 */
sinxos_draw_buf_t * sinxos_draw_buf_adjust_stride(const sinxos_draw_buf_t * src, uint32_t stride);

/**
 * Premultiply draw buffer color with alpha channel.
 * If it's already premultiplied, return directly.
 * Only color formats with alpha channel will be processed.
 *
 * @return true: premultiply success
 */
bool sinxos_draw_buf_premultiply(sinxos_draw_buf_t * draw_buf);

static inline bool sinxos_draw_buf_has_flag(sinxos_draw_buf_t * draw_buf, sinxos_image_flags_t flag)
{
    return draw_buf->header.flags & flag;
}

/**
 * As of now, draw buf share same definition as `sinxos_image_dsc_t`.
 * And is interchangeable with `sinxos_image_dsc_t`.
 */

static inline void sinxos_draw_buf_from_image(sinxos_draw_buf_t * buf, const sinxos_image_dsc_t * img)
{
    memcpy(buf, img, sizeof(sinxos_image_dsc_t));
    buf->unaligned_data = buf->data;
}

static inline void sinxos_draw_buf_to_image(const sinxos_draw_buf_t * buf, sinxos_image_dsc_t * img)
{
    memcpy(img, buf, sizeof(sinxos_image_dsc_t));
}


#ifdef __cplusplus
} /*extern "C"*/
#endif
