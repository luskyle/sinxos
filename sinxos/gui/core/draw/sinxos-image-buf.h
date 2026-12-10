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
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/misc/sinxos-color.h"
#include "sinxos/gui/core/misc/sinxos-area.h"
#include "sinxos/string.h"


#define _SINXOS_ZOOM_INV_UPSCALE 5

/** Magic number for lvgl image, 9 means lvgl version 9
 *  It must not be a valid ASCII character nor larger than 0x80. See `sinxos_image_src_get_type`.
 */
#define SINXOS_IMAGE_HEADER_MAGIC (0x19)

/**********************
 *      TYPEDEFS
 **********************/

typedef enum _sinxos_image_flags_t {
    /**
     * For RGB map of the image data, mark if it's pre-multiplied with alpha.
     * For indexed image, this bit indicated palette data is pre-multiplied with alpha.
     */
    SINXOS_IMAGE_FLAGS_PREMULTIPLIED    = (1 << 0),

    /**
     * If the image data is malloced and can be processed in place.
     * In image decoder post processing, this flag means we modify it in-place.
     */
    SINXOS_IMAGE_FLAGS_MODIFIABLE       = (1 << 1),

    /**
     * Indicating it's a vector image instead of default raster image.
     * Some of the flags are not usable for vector image, like PREMULTIPLIED.
     */
    SINXOS_IMAGE_FLAGS_VECTORS          = (1 << 2),

    /**
     * The image data is compressed, so decoder needs to decode image firstly.
     * If this flag is set, the whole image will be decompressed upon decode, and
     * `get_area_cb` won't be necessary.
     */
    SINXOS_IMAGE_FLAGS_COMPRESSED       = (1 << 3),

    /**
     * The image is allocated from heap, thus should be freed after use.
     */
    SINXOS_IMAGE_FLAGS_ALLOCATED        = (1 << 4),

    /**
     * Flags reserved for user, lvgl won't use these bits.
     */
    SINXOS_IMAGE_FLAGS_USER1            = 0x1000,
    SINXOS_IMAGE_FLAGS_USER2            = 0x2000,
    SINXOS_IMAGE_FLAGS_USER3            = 0x4000,
    SINXOS_IMAGE_FLAGS_USER4            = 0x8000,
    SINXOS_IMAGE_FLAGS_USER5            = 0x0100,
    SINXOS_IMAGE_FLAGS_USER6            = 0x0200,
    SINXOS_IMAGE_FLAGS_USER7            = 0x0400,
    SINXOS_IMAGE_FLAGS_USER8            = 0x0800,
} sinxos_image_flags_t;

typedef enum {
    SINXOS_IMAGE_COMPRESS_NONE = 0,
    SINXOS_IMAGE_COMPRESS_LZ4,
} sinxos_image_compress_t;

#ifdef CONFIG_ENDIAN_BIG
typedef struct {
    uint32_t reserved_2: 16;    /*Reserved to be used later*/
    uint32_t stride: 16;        /*Number of bytes in a row*/
    uint32_t h: 16;
    uint32_t w: 16;
    uint32_t flags: 16;         /*Image flags, see `sinxos_image_flags_t`*/
    uint32_t cf : 8;            /*Color format: See `sinxos_color_format_t`*/
    uint32_t magic: 8;          /*Magic number. Must be SINXOS_IMAGE_HEADER_MAGIC*/
} sinxos_image_header_t;
#else
typedef struct {
    uint32_t magic: 8;          /*Magic number. Must be SINXOS_IMAGE_HEADER_MAGIC*/
    uint32_t cf : 8;            /*Color format: See `sinxos_color_format_t`*/
    uint32_t flags: 16;         /*Image flags, see `sinxos_image_flags_t`*/

    uint32_t w: 16;
    uint32_t h: 16;
    uint32_t stride: 16;        /*Number of bytes in a row*/
    uint32_t reserved_2: 16;    /*Reserved to be used later*/
} sinxos_image_header_t;
#endif

typedef struct {
    void * buf;
    uint32_t stride;            /*Number of bytes in a row*/
} sinxos_yuv_plane_t;

typedef union {
    sinxos_yuv_plane_t yuv;         /*packed format*/
    struct {
        sinxos_yuv_plane_t y;
        sinxos_yuv_plane_t u;
        sinxos_yuv_plane_t v;
    } planar;                   /*planar format with 3 plane*/
    struct {
        sinxos_yuv_plane_t y;
        sinxos_yuv_plane_t uv;
    } semi_planar;              /*planar format with 2 plane*/
} sinxos_yuv_buf_t;

/**
 * Struct to describe an image. Both decoded and raw image can share
 * the same struct.
 *
 * Image is also identical to sinxos_draw_buf_t for now.
 * Ideally, decoded image should be sinxos_draw_buf_t.
 */
typedef struct {
    sinxos_image_header_t header; /**< A header describing the basics of the image*/
    uint32_t data_size;     /**< Size of the image in bytes*/
    const uint8_t * data;   /**< Pointer to the data of the image*/
} sinxos_image_dsc_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Set the palette color of an indexed image. Valid only for `SINXOS_COLOR_FORMAT_I1/2/4/8`
 * @param dsc pointer to an image descriptor
 * @param id the palette color to set:
 *   - for `SINXOS_COLOR_FORMAT_I1`: 0..1
 *   - for `SINXOS_COLOR_FORMAT_I2`: 0..3
 *   - for `SINXOS_COLOR_FORMAT_I4`: 0..15
 *   - for `SINXOS_COLOR_FORMAT_I8`: 0..255
 * @param c the color to set in sinxos_color32_t format
 */
void sinxos_image_buf_set_palette(sinxos_image_dsc_t * dsc, uint8_t id, sinxos_color32_t c);

/**
 * Free an allocated image buffer
 * @param dsc image buffer to free
 */
void sinxos_image_buf_free(sinxos_image_dsc_t * dsc);

/**
 * Get the area of a rectangle if its rotated and scaled
 * @param res store the coordinates here
 * @param w width of the rectangle to transform
 * @param h height of the rectangle to transform
 * @param angle angle of rotation
 * @param scale_x zoom in x direction, (256 no zoom)
 * @param scale_y zoom in y direction, (256 no zoom)
 * @param pivot x,y pivot coordinates of rotation
 */
void _sinxos_image_buf_get_transformed_area(sinxos_area_t * res, int32_t w, int32_t h, int32_t angle, uint16_t scale_x, uint16_t scale_y, const sinxos_point_t * pivot);

static inline void sinxos_image_header_init(sinxos_image_header_t * header, uint32_t w, uint32_t h, sinxos_color_format_t cf, uint32_t stride, sinxos_image_flags_t flags)
{
    assert(header);
    memset(header, 0, sizeof(*header));
    header->w = w;
    header->h = h;
    header->cf = cf;
    header->stride = stride;
    header->flags = flags;
}


#ifdef __cplusplus
} /*extern "C"*/
#endif
