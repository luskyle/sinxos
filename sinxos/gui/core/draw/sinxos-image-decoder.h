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
#include "sinxos/stdint.h"
#include "sinxos/fs/fs.h"
#include "sinxos/gui/core/misc/sinxos-area.h"
#include "sinxos/gui/core/misc/sinxos-gui-types.h"
#include "sinxos/gui/core/draw/sinxos-draw-buf.h"
#include "sinxos/gui/core/misc/cache/sinxos-cache.h"


/**
 * Source of image.*/
enum _sinxos_image_src_t {
    SINXOS_IMAGE_SRC_VARIABLE, /** Binary/C variable*/
    SINXOS_IMAGE_SRC_FILE, /** File in filesystem*/
    SINXOS_IMAGE_SRC_SYMBOL, /** Symbol (@ref lv_symbol_def.h)*/
    SINXOS_IMAGE_SRC_UNKNOWN, /** Unknown source*/
};

typedef uint8_t sinxos_image_src_t;

/*Decoder function definitions*/
struct _sinxos_image_decoder_dsc_t;
typedef struct _sinxos_image_decoder_dsc_t sinxos_image_decoder_dsc_t;

/**
 * Image decoder args.
 * It determines how to decoder an image, e.g. whether to premultiply the alpha or not.
 * It should be passed to lv_img_decoder_open() function. If NULL is provided, default
 * args are used.
 *
 * Default args:
 * all field are zero or false.
 */
typedef struct _sinxos_image_decoder_args_t {
    bool stride_align;      /*Whether stride should be aligned*/
    bool premultiply;       /*Whether image should be premultiplied or not after decoding*/
    bool no_cache;          /*Whether this image should be kept out of cache*/
    bool use_indexed;       /*Decoded indexed image as is. Convert to ARGB8888 if false.*/
} sinxos_image_decoder_args_t;

/**
 * Get info from an image and store in the `header`
 * @param src the image source. Can be a pointer to a C array or a file name (Use
 * `sinxos_image_src_get_type` to determine the type)
 * @param header store the info here
 * @return true: info written correctly; false: failed
 */
typedef bool (*sinxos_image_decoder_info_f_t)(sinxos_image_decoder_t * decoder, const void * src, sinxos_image_header_t * header);

/**
 * Open an image for decoding. Prepare it as it is required to read it later
 * @param decoder pointer to the decoder the function associated with
 * @param dsc pointer to decoder descriptor. `src`, `color` are already initialized in it.
 */
typedef bool (*sinxos_image_decoder_open_f_t)(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc);

/**
 * Decode `len` pixels starting from the given `x`, `y` coordinates and store them in `buf`.
 * Required only if the "open" function can't return with the whole decoded pixel array.
 * @param decoder pointer to the decoder the function associated with
 * @param dsc pointer to decoder descriptor
 * @param x start x coordinate
 * @param y start y coordinate
 * @param len number of pixels to decode
 * @param buf a buffer to store the decoded pixels
 * @return true: ok; false: failed
 */
typedef bool (*sinxos_image_decoder_get_area_cb_t)(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc, const sinxos_area_t * full_area, sinxos_area_t * decoded_area);

/**
 * Close the pending decoding. Free resources etc.
 * @param decoder pointer to the decoder the function associated with
 * @param dsc pointer to decoder descriptor
 */
typedef void (*sinxos_image_decoder_close_f_t)(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc);

struct _sinxos_image_decoder_t {
    sinxos_image_decoder_info_f_t info_cb;
    sinxos_image_decoder_open_f_t open_cb;
    sinxos_image_decoder_get_area_cb_t get_area_cb;
    sinxos_image_decoder_close_f_t close_cb;

    sinxos_cache_free_cb_t cache_free_cb;
    void * user_data;
};

typedef struct _sinxos_image_decoder_cache_data_t {
    sinxos_cache_slot_size_t slot;

    const void * src;
    sinxos_image_src_t src_type;

    const sinxos_draw_buf_t * decoded;
    const sinxos_image_decoder_t * decoder;
    void * user_data;
} sinxos_image_cache_data_t;

typedef struct _sinxos_image_decoder_header_cache_data_t {
    const void * src;
    sinxos_image_src_t src_type;

    sinxos_image_header_t header;
    sinxos_image_decoder_t * decoder;
} sinxos_image_header_cache_data_t;

/**Describe an image decoding session. Stores data about the decoding*/
struct _sinxos_image_decoder_dsc_t {
    /**The decoder which was able to open the image source*/
    sinxos_image_decoder_t * decoder;

    /*A copy of parameters of how this image is decoded*/
    sinxos_image_decoder_args_t args;

    /**The image source. A file path like "S:my_img.png" or pointer to an `sinxos_image_dsc_t` variable*/
    const void * src;

    /**Type of the source: file or variable. Can be set in `open` function if required*/
    sinxos_image_src_t src_type;

    /**Info about the opened image: color format, size, etc. MUST be set in `open` function*/
    sinxos_image_header_t header;

    /** Pointer to a draw buffer where the image's data (pixels) are stored in a decoded, plain format.
     *  MUST be set in `open` or `get_area_cb`function*/
    const sinxos_draw_buf_t * decoded;    /*A draw buffer to described decoded image.*/

    const sinxos_color32_t * palette;
    uint32_t palette_size;

    /** How much time did it take to open the image. [ms]
     *  If not set `lv_image_cache` will measure and set the time to open*/
    uint32_t time_to_open;

    /**A text to display instead of the image when the image can't be opened.
     * Can be set in `open` function or set NULL.*/
    const char * error_msg;

    sinxos_cache_t * cache;

    /**Point to cache entry information*/
    sinxos_cache_entry_t * cache_entry;

    /**Store any custom data here is required*/
    void * user_data;
};

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Initialize the image decoder module
 */
void _sinxos_image_decoder_init(void);

/**
 * Deinitialize the image decoder module
 */
void _sinxos_image_decoder_deinit(void);

/**
 * Get information about an image.
 * Try the created image decoder one by one. Once one is able to get info that info will be used.
 * @param src the image source. Can be
 *  1) File name: E.g. "S:folder/img1.png" (The drivers needs to registered via `lv_fs_drv_register()`)
 *  2) Variable: Pointer to an `sinxos_image_dsc_t` variable
 *  3) Symbol: E.g. `SINXOS_SYMBOL_OK`
 * @param header the image info will be stored here
 * @return true: success; false: wasn't able to get info about the image
 */
bool sinxos_image_decoder_get_info(const void * src, sinxos_image_header_t * header);

/**
 * Open an image.
 * Try the created image decoders one by one. Once one is able to open the image that decoder is saved in `dsc`
 * @param dsc describes a decoding session. Simply a pointer to an `sinxos_image_decoder_dsc_t` variable.
 * @param src the image source. Can be
 *  1) File name: E.g. "S:folder/img1.png" (The drivers needs to registered via `lv_fs_drv_register())`)
 *  2) Variable: Pointer to an `sinxos_image_dsc_t` variable
 *  3) Symbol: E.g. `SINXOS_SYMBOL_OK`
 * @param color The color of the image with `LV_COLOR_FORMAT_ALPHA_...`
 * @param args args about how the image should be opened.
 * @return true: opened the image. `dsc->decoded` and `dsc->header` are set.
 *         false: none of the registered image decoders were able to open the image.
 */
bool sinxos_image_decoder_open(sinxos_image_decoder_dsc_t * dsc, const void * src, const sinxos_image_decoder_args_t * args);

/**
 * Decode an area of the opened image
 * @param dsc           image decoder descriptor
 * @param full_area     start X coordinate (from left)
 * @param decoded_area  start Y coordinate (from top)
 * @return              true: success; false: an error occurred
 */
bool sinxos_image_decoder_get_area(sinxos_image_decoder_dsc_t * dsc, const sinxos_area_t * full_area, sinxos_area_t * decoded_area);

/**
 * Close a decoding session
 * @param dsc pointer to `sinxos_image_decoder_dsc_t` used in `sinxos_image_decoder_open`
 */
void sinxos_image_decoder_close(sinxos_image_decoder_dsc_t * dsc);

/**
 * Create a new image decoder
 * @return pointer to the new image decoder
 */
sinxos_image_decoder_t * sinxos_image_decoder_create(void);

/**
 * Delete an image decoder
 * @param decoder pointer to an image decoder
 */
void sinxos_image_decoder_delete(sinxos_image_decoder_t * decoder);

/**
 * Get the next image decoder in the linked list of image decoders
 * @param decoder pointer to an image decoder or NULL to get the first one
 * @return the next image decoder or NULL if no more image decoder exists
 */
sinxos_image_decoder_t * sinxos_image_decoder_get_next(sinxos_image_decoder_t * decoder);

/**
 * Set a callback to get information about the image
 * @param decoder pointer to an image decoder
 * @param info_cb a function to collect info about an image (fill an `sinxos_image_header_t` struct)
 */
void sinxos_image_decoder_set_info_cb(sinxos_image_decoder_t * decoder, sinxos_image_decoder_info_f_t info_cb);

/**
 * Set a callback to open an image
 * @param decoder pointer to an image decoder
 * @param open_cb a function to open an image
 */
void sinxos_image_decoder_set_open_cb(sinxos_image_decoder_t * decoder, sinxos_image_decoder_open_f_t open_cb);

/**
 * Set a callback to a decoded line of an image
 * @param decoder pointer to an image decoder
 * @param read_line_cb a function to read a line of an image
 */
void sinxos_image_decoder_set_get_area_cb(sinxos_image_decoder_t * decoder, sinxos_image_decoder_get_area_cb_t read_line_cb);

/**
 * Set a callback to close a decoding session. E.g. close files and free other resources.
 * @param decoder pointer to an image decoder
 * @param close_cb a function to close a decoding session
 */
void sinxos_image_decoder_set_close_cb(sinxos_image_decoder_t * decoder, sinxos_image_decoder_close_f_t close_cb);

void sinxos_image_decoder_set_cache_free_cb(sinxos_image_decoder_t * decoder, sinxos_cache_free_cb_t cache_free_cb);

#if CONFIG_DEFAULT_CACHE_SIZE > 0
sinxos_cache_entry_t * sinxos_image_decoder_add_to_cache(sinxos_image_decoder_t * decoder, sinxos_image_cache_data_t * search_key, const sinxos_draw_buf_t * decoded, void * user_data);
#endif

/**
 * Check the decoded image, make any modification if decoder `args` requires.
 * @note A new draw buf will be allocated if provided `decoded` is not modifiable or stride mismatch etc.
 * @param dsc       pointer to a decoder descriptor
 * @param decoded   pointer to a decoded image to post process to meet dsc->args requirement.
 * @return          post processed draw buffer, when it differs with `decoded`, it's newly allocated.
 */
sinxos_draw_buf_t * sinxos_image_decoder_post_process(sinxos_image_decoder_dsc_t * dsc, sinxos_draw_buf_t * decoded);

/**********************
 *      MACROS
 **********************/

#ifdef __cplusplus
} /*extern "C"*/
#endif
