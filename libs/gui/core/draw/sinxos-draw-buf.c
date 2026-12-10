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

#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/draw/sinxos-draw-buf.h"
#include "sinxos/gui/core/misc/sinxos-gui-types.h"
#include "sinxos/gui/sinxos-gui-global.h"


#define handlers SINXOS_GLOBAL_DEFAULT()->draw_buf_handlers


static void * buf_malloc(size_t size, sinxos_color_format_t color_format);
static void buf_free(void * buf);
static void * buf_align(void * buf, sinxos_color_format_t color_format);
static void * draw_buf_malloc(size_t size_bytes, sinxos_color_format_t color_format);
static void draw_buf_free(void * buf);
static uint32_t width_to_stride(uint32_t w, sinxos_color_format_t color_format);
static uint32_t _calculate_draw_buf_size(uint32_t w, uint32_t h, sinxos_color_format_t cf, uint32_t stride);


void _sinxos_draw_buf_init_handlers(void)
{
    memset(&handlers, 0, sizeof(sinxos_draw_buf_handlers_t));
    handlers.buf_malloc_cb = buf_malloc;
    handlers.buf_free_cb = buf_free;
    handlers.align_pointer_cb = buf_align;
    handlers.invalidate_cache_cb = NULL;
    handlers.width_to_stride_cb = width_to_stride;
}

sinxos_draw_buf_handlers_t * sinxos_draw_buf_get_handlers(void)
{
    return &handlers;
}

uint32_t sinxos_draw_buf_width_to_stride(uint32_t w, sinxos_color_format_t color_format)
{
    if(handlers.width_to_stride_cb) return handlers.width_to_stride_cb(w, color_format);
    else return 0;
}

void * sinxos_draw_buf_align(void * data, sinxos_color_format_t color_format)
{
    if(handlers.align_pointer_cb) return handlers.align_pointer_cb(data, color_format);
    else return NULL;
}

void sinxos_draw_buf_invalidate_cache(void * buf, uint32_t stride, sinxos_color_format_t color_format, const sinxos_area_t * area)
{
    if(handlers.invalidate_cache_cb) handlers.invalidate_cache_cb(buf, stride, color_format, area);
}

void sinxos_draw_buf_clear(sinxos_draw_buf_t * draw_buf, const sinxos_area_t * a)
{
    assert(draw_buf);
    if(a && sinxos_area_get_width(a) < 0) return;
    if(a && sinxos_area_get_height(a) < 0) return;

    const sinxos_image_header_t * header = &draw_buf->header;
    uint32_t stride = header->stride;

    if(a == NULL) {
        memset(draw_buf->data, 0, header->h * stride);
    }
    else {
        uint8_t * bufc;
        uint32_t line_length;
        int32_t start_y, end_y;
        uint8_t px_size = sinxos_color_format_get_size(header->cf);
        bufc = sinxos_draw_buf_goto_xy(draw_buf, a->x1, a->y1);
        line_length = sinxos_area_get_width(a) * px_size;
        start_y = a->y1;
        end_y = a->y2;
        for(; start_y <= end_y; start_y++) {
            memset(bufc, 0, line_length);
            bufc += stride;
        }
    }
}

void sinxos_draw_buf_copy(sinxos_draw_buf_t * dest, const sinxos_area_t * dest_area,
                      const sinxos_draw_buf_t * src, const sinxos_area_t * src_area)
{
    uint8_t * dest_bufc;
    uint8_t * src_bufc;
    int32_t line_width;

    if(dest_area == NULL) line_width = dest->header.w;
    else line_width = sinxos_area_get_width(dest_area);

    /*Check source and dest area have same width*/
    if((src_area == NULL && line_width != src->header.w) || \
       (src_area != NULL && line_width != sinxos_area_get_width(src_area))) {
        printf("Source and destination areas have different width");
        return;
    }

    if(src_area) src_bufc = sinxos_draw_buf_goto_xy(src, src_area->x1, src_area->y1);
    else src_bufc = src->data;

    if(dest_area) dest_bufc = sinxos_draw_buf_goto_xy(dest, dest_area->x1, dest_area->y1);
    else dest_bufc = dest->data;

    int32_t start_y, end_y;
    if(dest_area) {
        start_y = dest_area->y1;
        end_y = dest_area->y2;
    }
    else {
        start_y = 0;
        end_y = dest->header.h - 1;
    }

    uint32_t dest_stride = dest->header.stride;
    uint32_t src_stride = src->header.stride;
    line_width *= sinxos_color_format_get_size(dest->header.cf); /*Pixel to bytes*/

    for(; start_y <= end_y; start_y++) {
        memcpy(dest_bufc, src_bufc, line_width);
        dest_bufc += dest_stride;
        src_bufc += src_stride;
    }
}

bool sinxos_draw_buf_init(sinxos_draw_buf_t * draw_buf, uint32_t w, uint32_t h, sinxos_color_format_t cf, uint32_t stride,
                             void * data, uint32_t data_size)
{
    assert(draw_buf);
    if(draw_buf == NULL) return false;

    memset(draw_buf, 0, sizeof(sinxos_draw_buf_t));
    if(stride == 0) stride = sinxos_draw_buf_width_to_stride(w, cf);
    if(stride * h > data_size) {
        SINXOS_LOG_WARN("Data size too small, required: %" PRIu32 ", provided: %" PRIu32, stride * h,
                    data_size);
        return false;
    }

    sinxos_image_header_init(&draw_buf->header, w, h, cf, stride, 0);
    draw_buf->data = sinxos_draw_buf_align(data, cf);
    draw_buf->unaligned_data = data;
    draw_buf->data_size = data_size;
    if(draw_buf->data != draw_buf->unaligned_data) {
        SINXOS_LOG_WARN("Data is not aligned, ignored");
    }
    return true;
}

sinxos_draw_buf_t * sinxos_draw_buf_create(uint32_t w, uint32_t h, sinxos_color_format_t cf, uint32_t stride)
{
    sinxos_draw_buf_t * draw_buf = calloc(1, sizeof(sinxos_draw_buf_t));
    assert(draw_buf);
    if(draw_buf == NULL) return NULL;
    if(stride == 0) stride = sinxos_draw_buf_width_to_stride(w, cf);

    uint32_t size = _calculate_draw_buf_size(w, h, cf, stride);

    void * buf = draw_buf_malloc(size, cf);
    /*Do not assert here as sinxos or the app might just want to try creating a draw_buf*/
    if(buf == NULL) {
        SINXOS_LOG_WARN("No memory: %"PRIu32"x%"PRIu32", cf: %d, stride: %"PRIu32", %"PRIu32"Byte, ",
                    w, h, cf, stride, size);
        free(draw_buf);
        return NULL;
    }

    draw_buf->header.w = w;
    draw_buf->header.h = h;
    draw_buf->header.cf = cf;
    draw_buf->header.flags = SINXOS_IMAGE_FLAGS_MODIFIABLE | SINXOS_IMAGE_FLAGS_ALLOCATED;
    draw_buf->header.stride = stride;
    draw_buf->header.magic = SINXOS_IMAGE_HEADER_MAGIC;
    draw_buf->data = sinxos_draw_buf_align(buf, cf);
    draw_buf->unaligned_data = buf;
    draw_buf->data_size = size;
    return draw_buf;
}

sinxos_draw_buf_t * sinxos_draw_buf_dup(const sinxos_draw_buf_t * draw_buf)
{
    const sinxos_image_header_t * header = &draw_buf->header;
    sinxos_draw_buf_t * new_buf = sinxos_draw_buf_create(header->w, header->h, header->cf, header->stride);
    if(new_buf == NULL) return NULL;

    new_buf->header.flags = draw_buf->header.flags;
    new_buf->header.flags |= SINXOS_IMAGE_FLAGS_MODIFIABLE | SINXOS_IMAGE_FLAGS_ALLOCATED;

    /*Choose the smaller size to copy*/
    uint32_t size = MIN2(draw_buf->data_size, new_buf->data_size);

    /*Copy image data*/
    memcpy(new_buf->data, draw_buf->data, size);
    return new_buf;
}

sinxos_draw_buf_t * sinxos_draw_buf_reshape(sinxos_draw_buf_t * draw_buf, sinxos_color_format_t cf, uint32_t w, uint32_t h,
                                    uint32_t stride)
{
    if(draw_buf == NULL) return NULL;

    /*If color format is unknown, keep using the original color format.*/
    if(cf == SINXOS_COLOR_FORMAT_UNKNOWN) cf = draw_buf->header.cf;
    if(stride == 0) stride = sinxos_draw_buf_width_to_stride(w, cf);

    uint32_t size = _calculate_draw_buf_size(w, h, cf, stride);

    if(size > draw_buf->data_size) {
        SINXOS_LOG_INFO("Draw buf too small for new shape");
        return NULL;
    }

    draw_buf->header.cf = cf;
    draw_buf->header.w = w;
    draw_buf->header.h = h;
    draw_buf->header.stride = stride;

    return draw_buf;
}

void sinxos_draw_buf_destroy(sinxos_draw_buf_t * buf)
{
    assert(buf);
    if(buf == NULL) return;

    if(buf->header.flags & SINXOS_IMAGE_FLAGS_ALLOCATED) {
        draw_buf_free(buf->unaligned_data);
        free(buf);
    }
    else {
        SINXOS_LOG_ERROR("draw buffer is not allocated, ignored");
    }
}

void * sinxos_draw_buf_goto_xy(const sinxos_draw_buf_t * buf, uint32_t x, uint32_t y)
{
    assert(buf);
    if(buf == NULL) return NULL;

    uint8_t * data = buf->data;
    data += buf->header.stride * y;

    if(x == 0)
        return data;

    return data + x * sinxos_color_format_get_size(buf->header.cf);
}

sinxos_draw_buf_t * sinxos_draw_buf_adjust_stride(const sinxos_draw_buf_t * src, uint32_t stride)
{
    assert(src);
    assert(src->data);
    if(src == NULL) return NULL;
    if(src->data == NULL) return NULL;

    const sinxos_image_header_t * header = &src->header;

    /*Use global stride*/
    if(stride == 0) stride = sinxos_draw_buf_width_to_stride(header->w, header->cf);

    /*Check if stride already match*/
    if(header->stride == stride) return NULL;

    /*Calculate the minimal stride allowed from bpp*/
    uint32_t bpp = sinxos_color_format_get_bpp(header->cf);
    uint32_t min_stride = (header->w * bpp + 7) >> 3;
    if(stride < min_stride) {
        SINXOS_LOG_WARN("New stride is too small. min: %" PRIu32, min_stride);
        return NULL;
    }

    sinxos_draw_buf_t * dst = sinxos_draw_buf_create(header->w, header->h, header->cf, stride);
    if(dst == NULL) return NULL;

    uint8_t * dst_data = dst->data;
    const uint8_t * src_data = src->data;
    for(int32_t y = 0; y < src->header.h; y++) {
        memcpy(dst_data, src_data, min_stride);
        src_data += src->header.stride;
        dst_data += dst->header.stride;
    }

    return dst;
}

bool sinxos_draw_buf_premultiply(sinxos_draw_buf_t * draw_buf)
{
    assert(draw_buf);
    if(draw_buf == NULL) return false;

    if(draw_buf->header.flags & SINXOS_IMAGE_FLAGS_PREMULTIPLIED) return false;
    if((draw_buf->header.flags & SINXOS_IMAGE_FLAGS_MODIFIABLE) == 0) {
        SINXOS_LOG_WARN("draw buf is not modifiable: 0x%04x", draw_buf->header.flags);
        return false;
    }

    /*Premultiply color with alpha, do case by case by judging color format*/
    sinxos_color_format_t cf = draw_buf->header.cf;
    if(SINXOS_COLOR_FORMAT_IS_INDEXED(cf)) {
        int size = SINXOS_COLOR_INDEXED_PALETTE_SIZE(cf);
        sinxos_color32_t * palette = (sinxos_color32_t *)draw_buf->data;
        for(int i = 0; i < size; i++) {
            sinxos_color_premultiply(&palette[i]);
        }
    }
    else if(cf == SINXOS_COLOR_FORMAT_ARGB8888) {
        uint32_t h = draw_buf->header.h;
        uint32_t w = draw_buf->header.w;
        uint32_t stride = draw_buf->header.stride;
        uint8_t * line = (uint8_t *)draw_buf->data;
        for(uint32_t y = 0; y < h; y++) {
            sinxos_color32_t * pixel = (sinxos_color32_t *)line;
            for(uint32_t x = 0; x < w; x++) {
                sinxos_color_premultiply(pixel);
                pixel++;
            }
            line += stride;
        }
    }
    else if(cf == SINXOS_COLOR_FORMAT_RGB565A8) {
        uint32_t h = draw_buf->header.h;
        uint32_t w = draw_buf->header.w;
        uint32_t stride = draw_buf->header.stride;
        uint32_t alpha_stride = stride / 2;
        uint8_t * line = (uint8_t *)draw_buf->data;
        sinxos_opa_t * alpha = (sinxos_opa_t *)(line + stride * h);
        for(uint32_t y = 0; y < h; y++) {
            sinxos_color16_t * pixel = (sinxos_color16_t *)line;
            for(uint32_t x = 0; x < w; x++) {
                sinxos_color16_premultiply(pixel, alpha[x]);
                pixel++;
            }
            line += stride;
            alpha += alpha_stride;
        }
    }
    else if(SINXOS_COLOR_FORMAT_IS_ALPHA_ONLY(cf)) {
        /*Pass*/
    }
    else {
        SINXOS_LOG_WARN("draw buf has no alpha, cf: %d", cf);
    }

    draw_buf->header.flags |= SINXOS_IMAGE_FLAGS_PREMULTIPLIED;

    return true;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void * buf_malloc(size_t size_bytes, sinxos_color_format_t color_format)
{
    /*Allocate larger memory to be sure it can be aligned as needed*/
    size_bytes += CONFIG_DRAW_BUF_ALIGN - 1;
    return malloc(size_bytes);
}

static void buf_free(void * buf)
{
    free(buf);
}

static void * buf_align(void * buf, sinxos_color_format_t color_format)
{
    uint8_t * buf_u8 = buf;
    if(buf_u8) {
        buf_u8 += CONFIG_DRAW_BUF_ALIGN - 1;
        buf_u8 = (uint8_t *)((uintptr_t) buf_u8 & ~(CONFIG_DRAW_BUF_ALIGN - 1));
    }
    return buf_u8;
}

static uint32_t width_to_stride(uint32_t w, sinxos_color_format_t color_format)
{
    uint32_t width_byte;
    width_byte = w * sinxos_color_format_get_bpp(color_format);
    width_byte = (width_byte + 7) >> 3; /*Round up*/
    return (width_byte + CONFIG_DRAW_BUF_STRIDE_ALIGN - 1) & ~(CONFIG_DRAW_BUF_STRIDE_ALIGN - 1);
}

static void * draw_buf_malloc(size_t size_bytes, sinxos_color_format_t color_format)
{
    if(handlers.buf_malloc_cb) return handlers.buf_malloc_cb(size_bytes, color_format);
    else return NULL;
}

static void draw_buf_free(void * buf)
{
    if(handlers.buf_free_cb) handlers.buf_free_cb(buf);
}

/**
 * For given width, height, color format, and stride, calculate the size needed for a new draw buffer.
 */
static uint32_t _calculate_draw_buf_size(uint32_t w, uint32_t h, sinxos_color_format_t cf, uint32_t stride)
{
    uint32_t size;

    if(stride == 0) stride = sinxos_draw_buf_width_to_stride(w, cf);

    size = stride * h;
    if(cf == SINXOS_COLOR_FORMAT_RGB565A8) {
        size += (stride / 2) * h; /*A8 mask*/
    }
    else if(SINXOS_COLOR_FORMAT_IS_INDEXED(cf)) {
        /*@todo we have to include palette right before image data*/
        size += SINXOS_COLOR_INDEXED_PALETTE_SIZE(cf) * 4;
    }

    return size;
}
