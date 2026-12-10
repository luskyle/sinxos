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

#include "sinxos/gui/core/draw/sinxos-image-decoder.h"
#include "sinxos/fs/fs.h"
#include "sinxos/fcntl.h"

#if defined CONFIG_USE_LODEPNG

#include "sinxos/gui/controls/image-decoder/png/lodepng.h"
#include "sinxos/stdlib.h"

static bool decoder_info(sinxos_image_decoder_t * decoder, const void * src, sinxos_image_header_t * header);
static bool decoder_open(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc);
static void decoder_close(sinxos_image_decoder_t * dec, sinxos_image_decoder_dsc_t * dsc);
static void convert_color_depth(uint8_t * img_p, uint32_t px_cnt);
static sinxos_draw_buf_t * decode_png_data(const void * png_data, size_t png_data_size);
static void lodepng_decoder_cache_free_cb(sinxos_image_cache_data_t * cached_data, void * user_data);


/**
 * Register the PNG decoder functions in sinxos
 */
void sinxos_lodepng_init(void)
{
    sinxos_image_decoder_t * dec = sinxos_image_decoder_create();
    sinxos_image_decoder_set_info_cb(dec, decoder_info);
    sinxos_image_decoder_set_open_cb(dec, decoder_open);
    sinxos_image_decoder_set_close_cb(dec, decoder_close);
    sinxos_image_decoder_set_cache_free_cb(dec, (sinxos_cache_free_cb_t)lodepng_decoder_cache_free_cb);
}

void sinxos_lodepng_deinit(void)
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
 * @param decoder   pointer to the decoder where this function belongs
 * @param src       can be file name or pointer to a C array
 * @param header    image information is set in header parameter
 * @return          true: no error; false: can't get the info
 */
static bool decoder_info(sinxos_image_decoder_t * decoder, const void * src, sinxos_image_header_t * header)
{
    (void) decoder; /*Unused*/
    sinxos_image_src_t src_type = sinxos_image_src_get_type(src);          /*Get the source type*/

    /*If it's a PNG file...*/
    if(src_type == SINXOS_IMAGE_SRC_FILE) {
        const char * fn = src;
        if(strcmp(file_get_ext(fn), "png") == 0) {              /*Check the extension*/

            /* Read the width and height from the file. They have a constant location:
             * [16..23]: width
             * [24..27]: height
             */
            uint32_t size[2];
            struct file f;
            int res = file_open(&f, fn, O_RDONLY);
            if(res != 0) return false;

            file_seek(&f, 16, SEEK_SET);

            file_read(&f, &size, 8);
            file_close(&f);

            // if(rn != 8) return false;

            /*Save the data in the header*/
            header->cf = SINXOS_COLOR_FORMAT_ARGB8888;
            /*The width and height are stored in Big endian format so convert them to little endian*/
            header->w = (int32_t)((size[0] & 0xff000000) >> 24) + ((size[0] & 0x00ff0000) >> 8);
            header->h = (int32_t)((size[1] & 0xff000000) >> 24) + ((size[1] & 0x00ff0000) >> 8);

            return true;
        }
    }
    /*If it's a PNG file in a  C array...*/
    else if(src_type == SINXOS_IMAGE_SRC_VARIABLE) {
        const sinxos_image_dsc_t * img_dsc = src;
        const uint32_t data_size = img_dsc->data_size;
        const uint32_t * size = ((uint32_t *)img_dsc->data) + 4;
        const uint8_t magic[] = {0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a};
        if(data_size < sizeof(magic)) return false;
        if(memcmp(magic, img_dsc->data, sizeof(magic))) return false;

        header->cf = SINXOS_COLOR_FORMAT_ARGB8888;

        if(img_dsc->header.w) {
            header->w = img_dsc->header.w;         /*Save the image width*/
        }
        else {
            header->w = (int32_t)((size[0] & 0xff000000) >> 24) + ((size[0] & 0x00ff0000) >> 8);
        }

        if(img_dsc->header.h) {
            header->h = img_dsc->header.h;         /*Save the color height*/
        }
        else {
            header->h = (int32_t)((size[1] & 0xff000000) >> 24) + ((size[1] & 0x00ff0000) >> 8);
        }

        return true;
    }

    return false;         /*If didn't succeeded earlier then it's an error*/
}

/**
 * Open a PNG image and decode it into dsc.decoded
 * @param decoder   pointer to the decoder where this function belongs
 * @param dsc       decoded image descriptor
 * @return          true: no error; false: can't open the image
 */
static bool decoder_open(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc)
{
    const uint8_t * png_data = NULL;
    size_t png_data_size = 0;
    if(dsc->src_type == SINXOS_IMAGE_SRC_FILE) {
        const char * fn = dsc->src;
        if(strcmp(file_get_ext(fn), "png") == 0) {              /*Check the extension*/
            unsigned error;
            error = lodepng_load_file((void *)&png_data, &png_data_size, fn);  /*Load the file*/
            if(error) {
                if(png_data != NULL) {
                    free((void *)png_data);
                }
                SINXOS_LOG_WARN("error %u: %s\n", error, lodepng_error_text(error));
                return false;
            }
        }
    }
    else if(dsc->src_type == SINXOS_IMAGE_SRC_VARIABLE) {
        const sinxos_image_dsc_t * img_dsc = dsc->src;
        png_data = img_dsc->data;
        png_data_size = img_dsc->data_size;
    }
    else {
        return false;
    }

    sinxos_draw_buf_t * decoded = decode_png_data(png_data, png_data_size);

    if(dsc->src_type == SINXOS_IMAGE_SRC_FILE) free((void *)png_data);

    if(!decoded) {
        SINXOS_LOG_WARN("Error decoding PNG\n");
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
        return false;
    }
    dsc->cache_entry = entry;
#endif

    return true;    /*If not returned earlier then it failed*/
}

/**
 * Close PNG image and free data
 * @param decoder   pointer to the decoder where this function belongs
 * @param dsc       decoded image descriptor
 * @return          true: no error; false: can't open the image
 */
static void decoder_close(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc)
{
    if(dsc->args.no_cache || CONFIG_DEFAULT_CACHE_SIZE == 0)
        sinxos_draw_buf_destroy((sinxos_draw_buf_t *)dsc->decoded);
    else
        sinxos_cache_release(dsc->cache, dsc->cache_entry, NULL);
}

static sinxos_draw_buf_t * decode_png_data(const void * png_data, size_t png_data_size)
{
    unsigned png_width;             /*Not used, just required by the decoder*/
    unsigned png_height;            /*Not used, just required by the decoder*/
    sinxos_draw_buf_t * decoded = NULL;

    /*Decode the image in ARGB8888 */
    unsigned error = lodepng_decode32((unsigned char **)&decoded, &png_width, &png_height, png_data, png_data_size);
    if(error) {
        if(decoded != NULL)  sinxos_draw_buf_destroy(decoded);
        return NULL;
    }

    /*Convert the image to the system's color depth*/
    convert_color_depth(decoded->data,  png_width * png_height);

    return decoded;
}

/**
 * If the display is not in 32 bit format (ARGB888) then convert the image to the current color depth
 * @param img the ARGB888 image
 * @param px_cnt number of pixels in `img`
 */
static void convert_color_depth(uint8_t * img_p, uint32_t px_cnt)
{
    sinxos_color32_t * img_argb = (sinxos_color32_t *)img_p;
    uint32_t i;
    for(i = 0; i < px_cnt; i++) {
        uint8_t blue = img_argb[i].blue;
        img_argb[i].blue = img_argb[i].red;
        img_argb[i].red = blue;
    }
}

static void lodepng_decoder_cache_free_cb(sinxos_image_cache_data_t * cached_data, void * user_data)
{
    if(cached_data->src_type == SINXOS_IMAGE_SRC_FILE) free((void *)cached_data->src);
    sinxos_draw_buf_destroy((sinxos_draw_buf_t *)cached_data->decoded);
}

#endif /*CONFIG_USE_LODEPNG*/
