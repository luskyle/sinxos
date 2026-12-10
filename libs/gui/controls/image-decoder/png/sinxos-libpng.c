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

#include "sinxos/gui/controls/image-decoder/sinxos-png-decoder.h"
#include "sinxos/fs/fs.h"
#include "sinxos/fcntl.h"
#include "sinxos/gui/core/draw/sinxos-image-decoder.h"
#include "sinxos/png/png.h"
#include "sinxos/gui/core/draw/sinxos-draw-buf.h"
#include "sinxos/gui/core/draw/sinxos-draw-image.h"

#if defined CONFIG_USE_LIBPNG

static bool decoder_info(sinxos_image_decoder_t * decoder, const void * src, sinxos_image_header_t * header);
static bool decoder_open(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc);
static void decoder_close(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc);
static sinxos_draw_buf_t * decode_png_file(const char * filename);

static void png_decoder_cache_free_cb(sinxos_image_cache_data_t * cached_data, void * user_data);


/**
 * Register the PNG decoder functions in sinxos
 */
void sinxos_libpng_init(void)
{
    sinxos_image_decoder_t * dec = sinxos_image_decoder_create();
    sinxos_image_decoder_set_info_cb(dec, decoder_info);
    sinxos_image_decoder_set_open_cb(dec, decoder_open);
    sinxos_image_decoder_set_close_cb(dec, decoder_close);
    sinxos_image_decoder_set_cache_free_cb(dec, (sinxos_cache_free_cb_t)png_decoder_cache_free_cb);
}

void sinxos_libpng_deinit(void)
{
    sinxos_image_decoder_t * dec = NULL;
    while((dec = sinxos_image_decoder_get_next(dec)) != NULL) {
        if(dec->info_cb == decoder_info) {
            sinxos_image_decoder_delete(dec);
            break;
        }
    }
}

/**
 * Get info about a PNG image
 * @param src can be file name or pointer to a C array
 * @param header store the info here
 * @return true: no error; false: can't get the info
 */
static bool decoder_info(sinxos_image_decoder_t * decoder, const void * src, sinxos_image_header_t * header)
{
    sinxos_image_src_t src_type = sinxos_image_src_get_type(src);          /*Get the source type*/

    /*If it's a PNG file...*/
    if(src_type == SINXOS_IMAGE_SRC_FILE) {
        const char * fn = src;

        struct file f;
        int res = file_open(&f, fn, O_RDONLY);
        if(res != 0) return false;

        /* Read the width and height from the file. They have a constant location:
         * [16..19]: width
         * [20..23]: height
         */
        uint8_t buf[24];
        // uint32_t rn;
        file_read(&f, buf, sizeof(buf));
        file_close(&f);

        // if(rn != sizeof(buf)) return false;

        const uint8_t magic[] = {0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a};
        if(memcmp(buf, magic, sizeof(magic)) != 0) return false;

        uint32_t * size = (uint32_t *)&buf[16];
        /*Save the data in the header*/
        header->cf = SINXOS_COLOR_FORMAT_ARGB8888;
        /*The width and height are stored in Big endian format so convert them to little endian*/
        header->w = (int32_t)((size[0] & 0xff000000) >> 24) + ((size[0] & 0x00ff0000) >> 8);
        header->h = (int32_t)((size[1] & 0xff000000) >> 24) + ((size[1] & 0x00ff0000) >> 8);

        return true;
    }

    return false;         /*If didn't succeeded earlier then it's an error*/
}

/**
 * Open a PNG image and return the decided image
 * @param decoder pointer to the decoder
 * @param dsc     pointer to the decoder descriptor
 * @return true: no error; false: can't open the image
 */
static bool decoder_open(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc)
{
    /*If it's a PNG file...*/
    if(dsc->src_type == SINXOS_IMAGE_SRC_FILE) {
        const char * fn = dsc->src;
        sinxos_draw_buf_t * decoded = decode_png_file(fn);
        if(decoded == NULL) {
            return false;
        }

        sinxos_draw_buf_t * adjusted = sinxos_image_decoder_post_process(dsc, decoded);
        if(adjusted == NULL) {
            sinxos_draw_buf_destroy(decoded);
            return false;
        }

        /*The adjusted draw buffer is newly allocated.*/
        if(adjusted != decoded) {
            sinxos_draw_buf_destroy(decoded);
            decoded = adjusted;
        }

        dsc->decoded = decoded;

        if(dsc->args.no_cache) return true;

#if CONFIG_DEFAULT_CACHE_SIZE > 0
        sinxos_image_cache_data_t search_key;
        search_key.src_type = dsc->src_type;
        search_key.src = dsc->src;
        search_key.slot.size = decoded->data_size;

        sinxos_cache_entry_t * entry = sinxos_image_decoder_add_to_cache(decoder, &search_key, decoded, NULL);

        if(entry == NULL) {
            sinxos_draw_buf_destroy(decoded);
            return false;
        }
        dsc->cache_entry = entry;
#endif
        return true;     /*The image is fully decoded. Return with its pointer*/
    }

    return false;    /*If not returned earlier then it failed*/
}

/**
 * Free the allocated resources
 */
static void decoder_close(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc)
{
    if(dsc->args.no_cache || CONFIG_DEFAULT_CACHE_SIZE == 0)
        sinxos_draw_buf_destroy((sinxos_draw_buf_t *)dsc->decoded);
    else
        sinxos_cache_release(dsc->cache, dsc->cache_entry, NULL);
}

static uint8_t * alloc_file(const char * filename, uint32_t * size)
{
    uint8_t * data = NULL;
    struct file f;
    int data_size;
    int res;

    *size = 0;

    res = file_open(&f, filename, O_RDONLY);
    if(res != 0) {
        SINXOS_LOG_WARN("can't open %s", filename);
        return NULL;
    }

    res = file_seek(&f, 0, SEEK_END);
    if(res != 0) {
        goto failed;
    }

    res = file_get_length(&f, &data_size);
    if(res != 0) {
        goto failed;
    }

    res = file_seek(&f, 0, SEEK_SET);
    if(res != 0) {
        goto failed;
    }

    /*Read file to buffer*/
    data = malloc(data_size);
    if(data == NULL) {
        SINXOS_LOG_WARN("malloc failed for data");
        goto failed;
    }

    res = file_read(&f, data, data_size);

    if(res == 0) {
        SINXOS_LOG_WARN("read file failed");
        free(data);
        data = NULL;
    }

    *size = data_size;

failed:
    file_close(&f);

    return data;
}

static sinxos_draw_buf_t * decode_png_file(const char * filename)
{
    int ret;

    /*Prepare png_image*/
    png_image image;
    memset(&image, 0, sizeof(image));
    image.version = PNG_IMAGE_VERSION;

    uint32_t data_size;
    uint8_t * data = alloc_file(filename, &data_size);
    if(data == NULL) {
        SINXOS_LOG_WARN("can't load file: %s", filename);
        return NULL;
    }

    /*Ready to read file*/
    ret = png_image_begin_read_from_memory(&image, data, data_size);
    if(!ret) {
        SINXOS_LOG_ERROR("png file: %s read failed: %d", filename, ret);
        free(data);
        return NULL;
    }

    /*Set color format*/
    image.format = PNG_FORMAT_BGRA;

    /*Alloc image buffer*/
    sinxos_draw_buf_t * decoded;
    decoded = sinxos_draw_buf_create(image.width, image.height, SINXOS_COLOR_FORMAT_ARGB8888, PNG_IMAGE_ROW_STRIDE(image));
    if(decoded == NULL) {
        SINXOS_LOG_ERROR("png draw buff alloc %" PRIu32 " failed: %s", PNG_IMAGE_SIZE(image), filename);
        free(data);
        return NULL;
    }

    /*Start decoding*/
    ret = png_image_finish_read(&image, NULL, decoded->data, 0, NULL);
    png_image_free(&image);
    free(data);
    if(!ret) {
        SINXOS_LOG_ERROR("png decode failed: %d", ret);
        sinxos_draw_buf_destroy(decoded);
        return NULL;
    }

    return decoded;
}

static void png_decoder_cache_free_cb(sinxos_image_cache_data_t * cached_data, void * user_data)
{
    if(cached_data->src_type == SINXOS_IMAGE_SRC_FILE) free((void *)cached_data->src);
    sinxos_draw_buf_destroy((sinxos_draw_buf_t *)cached_data->decoded);
}

#endif /*CONFIG_USE_LIBPNG*/
