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

#include "sinxos/gui/controls/image-decoder/sinxos-bin-decoder.h"
#include "sinxos/gui/core/draw/sinxos-draw-buf.h"
#include "sinxos/string.h"
#include "sinxos/lz4/lz4.h"
#include "sinxos/arch/inttypes.h"
#include "sinxos/fs/fs.h"
#include "sinxos/fcntl.h"


#ifdef CONFIG_USE_LIBPNG

/**
 * Data format for compressed image data.
 */

typedef struct _sinxos_image_compressed_t {
    uint32_t method: 4; /*Compression method, see `sinxos_image_compress_t`*/
    uint32_t reserved : 28;  /*Reserved to be used later*/
    uint32_t compressed_size;  /*Compressed data size in byte*/
    uint32_t decompressed_size;  /*Decompressed data size in byte*/
    const uint8_t * data; /*Compressed data*/
} sinxos_image_compressed_t;

typedef struct {
    struct file* f;
    sinxos_color32_t * palette;
    sinxos_opa_t * opa;
    sinxos_image_compressed_t compressed;
    sinxos_draw_buf_t * decoded;            /*A draw buf to store decoded image*/
    sinxos_draw_buf_t * decompressed;       /*Decompressed data could be used directly, thus must also be draw buf*/
    sinxos_draw_buf_t c_array;              /*An C-array image that need to be converted to a draw buf*/
    sinxos_draw_buf_t * decoded_partial;    /*A draw buf for decoded image via get_area_cb*/
} decoder_data_t;


static decoder_data_t * get_decoder_data(sinxos_image_decoder_dsc_t * dsc);

static void free_decoder_data(sinxos_image_decoder_dsc_t * dsc);

static bool decode_indexed(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc);

static bool load_indexed(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc);

#ifdef CONFIG_USE_BIN_DECODER
    static bool decode_rgb(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc);
#endif

static bool decode_alpha_only(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc);

static bool decode_indexed_line(sinxos_color_format_t color_format, const sinxos_color32_t * palette, int32_t x, int32_t w_px, const uint8_t * in, sinxos_color32_t * out);

static bool decode_compressed(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc);

static int fs_read_file_at(struct file * f, uint32_t pos, void * buff, uint32_t btr);

static bool decompress_image(sinxos_image_decoder_dsc_t * dsc, const sinxos_image_compressed_t * compressed);

static void bin_decoder_cache_free_cb(sinxos_image_cache_data_t * cached_data, void * user_data);

/**
 * Initialize the sinxos binary image decoder module
 */
void sinxos_bin_decoder_init(void)
{
    sinxos_image_decoder_t * decoder;

    decoder = sinxos_image_decoder_create();
    assert(decoder);
    if(decoder == NULL) {
        SINXOS_LOG_WARN("Out of memory");
        return;
    }

    sinxos_image_decoder_set_info_cb(decoder, sinxos_bin_decoder_info);
    sinxos_image_decoder_set_open_cb(decoder, sinxos_bin_decoder_open);
    sinxos_image_decoder_set_get_area_cb(decoder, sinxos_bin_decoder_get_area);
    sinxos_image_decoder_set_close_cb(decoder, sinxos_bin_decoder_close);
    sinxos_image_decoder_set_cache_free_cb(decoder, (sinxos_cache_free_cb_t)bin_decoder_cache_free_cb);
}

bool sinxos_bin_decoder_info(sinxos_image_decoder_t * decoder, const void * src, sinxos_image_header_t * header)
{
    sinxos_image_src_t src_type = sinxos_image_src_get_type(src);
    if(src_type == SINXOS_IMAGE_SRC_VARIABLE) {
        sinxos_image_dsc_t * image = (sinxos_image_dsc_t *)src;
        memcpy(header, &image->header, sizeof(sinxos_image_header_t));
    }
    else if(src_type == SINXOS_IMAGE_SRC_FILE) {
        /*Support only "*.bin" files*/
        if(strcmp(file_get_ext(src), "bin")) return false;

        struct file f;
        int res = file_open(&f, src, O_RDONLY);
        if(res == 0) {
            res = file_read(&f, header, sizeof(sinxos_image_header_t));
            file_close(&f);

            if(res != 0) {
                SINXOS_LOG_WARN("Read file header failed: %d", res);
                return false;
            }

            /**
             * @todo
             * This is a temp backward compatibility solution after adding
             * magic in image header.
             */
            if(header->magic != SINXOS_IMAGE_HEADER_MAGIC) {
                SINXOS_LOG_WARN("Legacy bin image detected: %s", (char *)src);
                header->cf = header->magic;
                header->magic = SINXOS_IMAGE_HEADER_MAGIC;
            }

            /*File is always read to buf, thus data can be modified.*/
            header->flags |= SINXOS_IMAGE_FLAGS_MODIFIABLE;
        }
    }
    else if(src_type == SINXOS_IMAGE_SRC_SYMBOL) {
        /*The size depend on the font but it is unknown here. It should be handled outside of the
         *function*/
        header->w = 1;
        header->h = 1;
        /*Symbols always have transparent parts. Important because of cover check in the draw
         *function. The actual value doesn't matter because sinxos_draw_label will draw it*/
        header->cf = SINXOS_COLOR_FORMAT_A8;
    }
    else {
        SINXOS_LOG_WARN("Image get info found unknown src type");
        return false;
    }

    /*For backward compatibility, all images are not premultiplied for now.*/
    if(header->magic != SINXOS_IMAGE_HEADER_MAGIC) {
        header->flags &= ~SINXOS_IMAGE_FLAGS_PREMULTIPLIED;
    }

    return true;
}

/**
 * Decode an image from a binary file
 * @param decoder pointer to the decoder
 * @param dsc     pointer to the decoder descriptor
 * @return true: no error; false: can't open the image
 */
bool sinxos_bin_decoder_open(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc)
{
    int res = -1;
    bool use_directly = false; /*If the image is already decoded and can be used directly*/

    /*Open the file if it's a file*/
    if(dsc->src_type == SINXOS_IMAGE_SRC_FILE) {
        /*Support only "*.bin" files*/
        if(strcmp(file_get_ext(dsc->src), "bin")) return false;

        /*If the file was open successfully save the file descriptor*/
        decoder_data_t * decoder_data = get_decoder_data(dsc);
        if(decoder_data == NULL) {
            return false;
        }

        dsc->user_data = decoder_data;

        struct file f;
        res = file_open(&f, dsc->src, O_RDONLY);
        if(res != 0) {
            SINXOS_LOG_WARN("Open file failed: %d", res);
            free(&f);
            free_decoder_data(dsc);
            return false;
        }

        decoder_data->f = &f;    /*Now free_decoder_data will take care of the file*/

        sinxos_color_format_t cf = dsc->header.cf;

        if(dsc->header.flags & SINXOS_IMAGE_FLAGS_COMPRESSED) {
            res = decode_compressed(decoder, dsc);
        }
        else if(SINXOS_COLOR_FORMAT_IS_INDEXED(cf)) {
            if(dsc->args.use_indexed) {
                /*Palette for indexed image and whole image of A8 image are always loaded to RAM for simplicity*/
                res = load_indexed(decoder, dsc);
            }
            else {
                res = decode_indexed(decoder, dsc);
            }
        }
        else if(SINXOS_COLOR_FORMAT_IS_ALPHA_ONLY(cf)) {
            res = decode_alpha_only(decoder, dsc);
        }
#ifdef CONFIG_USE_BIN_DECODER
        else if(cf == SINXOS_COLOR_FORMAT_ARGB8888      \
                || cf == SINXOS_COLOR_FORMAT_XRGB8888   \
                || cf == SINXOS_COLOR_FORMAT_RGB888     \
                || cf == SINXOS_COLOR_FORMAT_RGB565     \
                || cf == SINXOS_COLOR_FORMAT_RGB565A8) {
            res = decode_rgb(decoder, dsc);
        }
#else
        else {
            /* decode them in get_area_cb */
            res = true;
        }
#endif
    }

    else if(dsc->src_type == SINXOS_IMAGE_SRC_VARIABLE) {
        /*The variables should have valid data*/
        sinxos_image_dsc_t * image = (sinxos_image_dsc_t *)dsc->src;
        if(image->data == NULL) {
            return false;
        }

        sinxos_color_format_t cf = image->header.cf;
        if(dsc->header.flags & SINXOS_IMAGE_FLAGS_COMPRESSED) {
            res = decode_compressed(decoder, dsc);
        }
        else if(SINXOS_COLOR_FORMAT_IS_INDEXED(cf)) {
            /*Need decoder data to store converted image*/
            decoder_data_t * decoder_data = get_decoder_data(dsc);
            if(decoder_data == NULL) {
                return false;
            }

            if(dsc->args.use_indexed) {
                /*Palette for indexed image and whole image of A8 image are always loaded to RAM for simplicity*/
                res = load_indexed(decoder, dsc);
            }
            else {
                res = decode_indexed(decoder, dsc);
            }
        }
        else if(SINXOS_COLOR_FORMAT_IS_ALPHA_ONLY(cf)) {
            /*Alpha only image will need decoder data to store pointer to decoded image, to free it when decoder closes*/
            decoder_data_t * decoder_data = get_decoder_data(dsc);
            if(decoder_data == NULL) {
                return false;
            }

            res = decode_alpha_only(decoder, dsc);
        }
        else {
            /*In case of uncompressed formats the image stored in the ROM/RAM.
             *So simply give its pointer*/

            decoder_data_t * decoder_data = get_decoder_data(dsc);
            sinxos_draw_buf_t * decoded = &decoder_data->c_array;
            dsc->decoded = decoded;
            sinxos_draw_buf_from_image(decoded, image);

            if(decoded->header.stride == 0) {
                /*Use the auto calculated value from decoder_info callback*/
                decoded->header.stride = dsc->header.stride;
            }

            res = true;
            use_directly = true; /*A variable image that can be used directly.*/
        }
    }

    if(res != true) {
        free_decoder_data(dsc);
        return res;
    }

    if(dsc->decoded == NULL) return true; /*Need to read via get_area_cb*/

    sinxos_draw_buf_t * decoded = (sinxos_draw_buf_t *)dsc->decoded;
    sinxos_draw_buf_t * adjusted = sinxos_image_decoder_post_process(dsc, decoded);
    if(adjusted == NULL) {
        free_decoder_data(dsc);
        return false;
    }

    /*The adjusted draw buffer is newly allocated.*/
    if(adjusted != decoded) {
        use_directly = false; /*Cannot use original image directly*/
        free_decoder_data(dsc);
        decoder_data_t * decoder_data = get_decoder_data(dsc);
        decoder_data->decoded = adjusted; /*Now this new buffer need to be free'd on decoder close*/
    }
    dsc->decoded = adjusted;

    if(use_directly || dsc->args.no_cache) return true; /*Do not put image to cache if it can be used directly.*/

#if CONFIG_DEFAULT_CACHE_SIZE > 0

    /*Add it to cache*/
    sinxos_image_cache_data_t search_key;
    search_key.src_type = dsc->src_type;
    search_key.src = dsc->src;
    search_key.slot.size = dsc->decoded->data_size;

    sinxos_cache_entry_t * cache_entry = sinxos_image_decoder_add_to_cache(decoder, &search_key, dsc->decoded, dsc->user_data);
    if(cache_entry == NULL) {
        free_decoder_data(dsc);
        return false;
    }
    dsc->cache_entry = cache_entry;
    decoder_data_t * decoder_data = get_decoder_data(dsc);
    decoder_data->decoded = NULL; /*Cache will take care of it*/
#endif

    return true;
}

void sinxos_bin_decoder_close(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc)
{
    decoder_data_t * decoder_data = dsc->user_data;
    if(decoder_data && decoder_data->decoded_partial) {
        sinxos_draw_buf_destroy(decoder_data->decoded_partial);
        decoder_data->decoded_partial = NULL;
    }

    free_decoder_data(dsc);

    if(dsc->cache_entry) {
        /*Decoded data is in cache, release it from cache's callback*/
        sinxos_cache_release(dsc->cache, dsc->cache_entry, NULL);
    }

}

bool sinxos_bin_decoder_get_area(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc,
                                    const sinxos_area_t * full_area, sinxos_area_t * decoded_area)
{
    sinxos_color_format_t cf = dsc->header.cf;
    /*Check if cf is supported*/

    bool supported = SINXOS_COLOR_FORMAT_IS_INDEXED(cf)
                     || cf == SINXOS_COLOR_FORMAT_ARGB8888  \
                     || cf == SINXOS_COLOR_FORMAT_XRGB8888  \
                     || cf == SINXOS_COLOR_FORMAT_RGB888    \
                     || cf == SINXOS_COLOR_FORMAT_RGB565    \
                     || cf == SINXOS_COLOR_FORMAT_RGB565A8;
    if(!supported) {
        SINXOS_LOG_WARN("CF: %d is not supported", cf);
        return false;
    }

    bool res = false;
    decoder_data_t * decoder_data = dsc->user_data;
    if(decoder_data == NULL) {
        SINXOS_LOG_ERROR("Unexpected null decoder data");
        return false;
    }

    struct file* f = decoder_data->f;
    uint32_t bpp = sinxos_color_format_get_bpp(cf);
    int32_t w_px = sinxos_area_get_width(full_area);
    uint8_t * img_data = NULL;
    sinxos_draw_buf_t * decoded = NULL;
    uint32_t offset = 0;

    /*We only support read line by line for now*/
    if(decoded_area->y1 == SINXOS_COORD_MIN) {
        /*Indexed image is converted to ARGB888*/
        uint32_t len = SINXOS_COLOR_FORMAT_IS_INDEXED(cf) ? sizeof(sinxos_color32_t) * 8 : bpp;
        sinxos_color_format_t cf_decoded = SINXOS_COLOR_FORMAT_IS_INDEXED(cf) ? SINXOS_COLOR_FORMAT_ARGB8888 : cf;

        len = (len * w_px) / 8;
        decoded = decoder_data->decoded_partial;
        if(decoded && decoded->header.w == w_px) {
            /*Use existing one directly*/
        }
        else {
            decoded = sinxos_draw_buf_create(w_px, 1, cf_decoded, CONFIG_STRIDE_AUTO);
            if(decoded == NULL)
                return false;
        }

        *decoded_area = *full_area;
        decoded_area->y2 = decoded_area->y1;
        decoder_data->decoded_partial = decoded; /*Free on decoder close*/
    }
    else {
        decoded_area->y1++;
        decoded_area->y2++;
        decoded = decoder_data->decoded_partial; /*Already alloced*/
    }

    img_data = decoded->data; /*Get the buffer to operate on*/

    if(decoded_area->y1 > full_area->y2) {
        return false;
    }

    if(SINXOS_COLOR_FORMAT_IS_INDEXED(cf)) {
        int32_t x_fraction = decoded_area->x1 % (8 / bpp);
        uint32_t len = (w_px * bpp + 7) / 8 + 1; /*10px for 1bpp may across 3bytes*/
        uint8_t * buf = NULL;

        offset += dsc->palette_size * 4; /*Skip palette*/
        offset += decoded_area->y1 * dsc->header.stride;
        offset += decoded_area->x1 * bpp / 8; /*Move to x1*/
        if(dsc->src_type == SINXOS_IMAGE_SRC_FILE) {
            offset += sizeof(sinxos_image_header_t); /*File image starts with image header*/
            buf = malloc(len);
            assert(buf);
            if(buf == NULL)
                return false;

            res = fs_read_file_at(f, offset, buf, len);
            if(res != 0) {
                free(buf);
                return false;
            }
        }
        else {
            const sinxos_image_dsc_t * image = dsc->src;
            buf = (void *)(image->data + offset);
        }

        decode_indexed_line(cf, dsc->palette, x_fraction, w_px, buf, (sinxos_color32_t *)img_data);

        if(dsc->src_type == SINXOS_IMAGE_SRC_FILE) free((void *)buf);

        dsc->decoded = decoded; /*Return decoded image*/
        return true;
    }

    if(cf == SINXOS_COLOR_FORMAT_ARGB8888 || cf == SINXOS_COLOR_FORMAT_XRGB8888 || cf == SINXOS_COLOR_FORMAT_RGB888 || cf == SINXOS_COLOR_FORMAT_RGB565)
    {
        uint32_t len = (w_px * bpp) / 8;
        offset += decoded_area->y1 * dsc->header.stride;
        offset += decoded_area->x1 * bpp / 8; /*Move to x1*/
        res = fs_read_file_at(f, offset, img_data, len);
        if(res != 0) {
            return false;
        }

        dsc->decoded = decoded; /*Return decoded image*/
        return true;
    }

    if(cf == SINXOS_COLOR_FORMAT_RGB565A8) {
        bpp = 16; /* RGB565 + A8 mask*/
        uint32_t len = decoded->header.stride;
        offset += decoded_area->y1 * dsc->header.stride; /*Move to y1*/
        offset += decoded_area->x1 * bpp / 8; /*Move to x1*/
        res = fs_read_file_at(f, offset, img_data, len);
        if(res != 0) {
            return false;
        }

        /*Now the A8 mask*/
        offset = sizeof(sinxos_image_header_t);
        offset += dsc->header.h * dsc->header.stride; /*Move to A8 map*/
        offset += decoded_area->y1 * (dsc->header.stride / 2); /*Move to y1*/
        offset += decoded_area->x1 * 1; /*Move to x1*/
        res = fs_read_file_at(f, offset, img_data + len, w_px * 1);
        if(res != 0) {
            return false;
        }

        dsc->decoded = decoded; /*Return decoded image*/
        return true;
    }

    return false;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static decoder_data_t * get_decoder_data(sinxos_image_decoder_dsc_t * dsc)
{
    decoder_data_t * data = dsc->user_data;
    if(data == NULL) {
        data = calloc(1, sizeof(decoder_data_t));
        assert(data);
        if(data == NULL) {
            SINXOS_LOG_ERROR("Out of memory");
            return NULL;
        }

        dsc->user_data = data;
    }

    return data;
}

static void free_decoder_data(sinxos_image_decoder_dsc_t * dsc)
{
    decoder_data_t * decoder_data = dsc->user_data;
    if(decoder_data == NULL) return;

    if(decoder_data->f) {
        file_close(decoder_data->f);
        free(decoder_data->f);
    }

    if(decoder_data->decoded) sinxos_draw_buf_destroy(decoder_data->decoded);
    if(decoder_data->decompressed) sinxos_draw_buf_destroy(decoder_data->decompressed);
    free(decoder_data->palette);
    free(decoder_data);
    dsc->user_data = NULL;
}

static bool decode_indexed(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc)
{
    bool res;
    uint32_t rn;
    decoder_data_t * decoder_data = dsc->user_data;
    struct file* f = decoder_data->f;
    sinxos_color_format_t cf = dsc->header.cf;
    uint32_t palette_len = sizeof(sinxos_color32_t) * SINXOS_COLOR_INDEXED_PALETTE_SIZE(cf);
    const sinxos_color32_t * palette;
    const uint8_t * indexed_data = NULL;
    sinxos_draw_buf_t * draw_buf_indexed = NULL;
    uint32_t stride = dsc->header.stride;

    bool is_compressed = dsc->header.flags & SINXOS_IMAGE_FLAGS_COMPRESSED;
    if(is_compressed) {
        uint8_t * data = decoder_data->decompressed->data;
        palette = (sinxos_color32_t *)data;
        indexed_data = data + palette_len;
    }
    else if(dsc->src_type == SINXOS_IMAGE_SRC_FILE) {
        /*read palette for indexed image*/
        palette = malloc(palette_len);
        assert(palette);
        if(palette == NULL) {
            SINXOS_LOG_ERROR("Out of memory");
            return false;
        }

        res = fs_read_file_at(f, sizeof(sinxos_image_header_t), (uint8_t *)palette, palette_len);
        if(res != 0) {
            SINXOS_LOG_WARN("Read palette failed: %d", res);
            free((void *)palette);
            return false;
        }

        decoder_data->palette = (void *)palette; /*Need to free when decoder closes*/

#ifdef CONFIG_USE_BIN_DECODER
        draw_buf_indexed = sinxos_draw_buf_create(dsc->header.w, dsc->header.h, cf, dsc->header.stride);
        if(draw_buf_indexed == NULL) {
            SINXOS_LOG_ERROR("Draw buffer alloc failed");
            goto exit_with_buf;
        }

        indexed_data = draw_buf_indexed->data;

        int data_len = 0;
        if(file_seek(f, 0, SEEK_END) != 0 || file_get_length(f, &data_len) != 0) {
            SINXOS_LOG_WARN("Failed to get file to size");
            goto exit_with_buf;
        }

        uint32_t data_offset = sizeof(sinxos_image_header_t) + palette_len;
        data_len -= data_offset;
        res = fs_read_file_at(f, data_offset, (uint8_t *)indexed_data, data_len);
        if(res != 0) {
            SINXOS_LOG_WARN("Read indexed image failed: %d", res);
            goto exit_with_buf;
        }
#endif
    }
    else if(dsc->src_type == SINXOS_IMAGE_SRC_VARIABLE) {
        sinxos_image_dsc_t * image = (sinxos_image_dsc_t *)dsc->src;
        palette = (sinxos_color32_t *)image->data;
        indexed_data = image->data + palette_len;
    }
    else {
        return false;
    }

    dsc->palette = palette;
    dsc->palette_size = SINXOS_COLOR_INDEXED_PALETTE_SIZE(cf);

#ifdef CONFIG_USE_BIN_DECODER
    /*Convert to ARGB8888, since sw renderer cannot render it directly even it's in RAM*/
    sinxos_draw_buf_t * decoded = sinxos_draw_buf_create(dsc->header.w, dsc->header.h, SINXOS_COLOR_FORMAT_ARGB8888, 0);
    if(decoded == NULL) {
        SINXOS_LOG_ERROR("No memory for indexed image");
        goto exit_with_buf;
    }

    stride = decoded->header.stride;
    uint8_t * img_data = decoded->data;

    const uint8_t * in = indexed_data;
    uint8_t * out = img_data;
    for(uint32_t y = 0; y < dsc->header.h; y++) {
        decode_indexed_line(cf, dsc->palette, 0, dsc->header.w, in, (sinxos_color32_t *)out);
        in += dsc->header.stride;
        out += stride;
    }

    dsc->decoded = decoded;
    decoder_data->decoded = decoded; /*Free when decoder closes*/
    if(dsc->src_type == SINXOS_IMAGE_SRC_FILE && !is_compressed) {
        decoder_data->palette = (void *)palette; /*Free decoder data on close*/
        sinxos_draw_buf_destroy(draw_buf_indexed);
    }

    return true;
exit_with_buf:
    if(dsc->src_type == SINXOS_IMAGE_SRC_FILE && !is_compressed) {
        free((void *)palette);
    }

    if(draw_buf_indexed) sinxos_draw_buf_destroy(draw_buf_indexed);
    return false;
#else
    /*It needs to be read by get_area_cb later*/
    return true;
#endif
}

static bool load_indexed(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc)
{
#if !defined(CONFIG_USE_BIN_DECODER)
    SINXOS_LOG_ERROR("CONFIG_USE_BIN_DECODER is disabled");
    return false;
#else

    bool res;
    decoder_data_t * decoder_data = dsc->user_data;

    if(dsc->header.flags & SINXOS_IMAGE_FLAGS_COMPRESSED) {
        /*The decompressed image is already loaded to RAM*/
        dsc->decoded = decoder_data->decompressed;

        /*Transfer ownership to decoded pointer because it's the final data we use.*/
        decoder_data->decoded = decoder_data->decompressed;
        decoder_data->decompressed = NULL;
        return true;
    }

    if(dsc->src_type == SINXOS_IMAGE_SRC_VARIABLE) {
        sinxos_image_dsc_t * image = (sinxos_image_dsc_t *)dsc->src;
        sinxos_draw_buf_t * decoded = &decoder_data->c_array;
        dsc->decoded = decoded;
        sinxos_draw_buf_from_image(decoded, image);

        if(decoded->header.stride == 0) {
            /*Use the auto calculated value from decoder_info callback*/
            decoded->header.stride = dsc->header.stride;
        }

        return true;
    }

    if(dsc->src_type == SINXOS_IMAGE_SRC_FILE) {
        sinxos_color_format_t cf = dsc->header.cf;
        struct file* f = decoder_data->f;
        sinxos_draw_buf_t * decoded = sinxos_draw_buf_create(dsc->header.w, dsc->header.h, cf, dsc->header.stride);
        if(decoded == NULL) {
            SINXOS_LOG_ERROR("Draw buffer alloc failed");
            return false;
        }

        uint8_t * data = decoded->data;
        uint32_t palette_len = sizeof(sinxos_color32_t) * SINXOS_COLOR_INDEXED_PALETTE_SIZE(cf);
        res = fs_read_file_at(f, sizeof(sinxos_image_header_t), data, palette_len);
        if(res != 0) {
            SINXOS_LOG_WARN("Read palette failed: %d", res);
            sinxos_draw_buf_destroy(decoded);
            return false;
        }

        int data_len = 0;
        if(file_seek(f, 0, SEEK_END) != 0 || file_get_length(f, &data_len) != 0) {
            SINXOS_LOG_WARN("Failed to get file to size");
            sinxos_draw_buf_destroy(decoded);
            return false;
        }

        uint32_t data_offset = sizeof(sinxos_image_header_t) + palette_len;
        data_len -= data_offset;
        data += palette_len;
        res = fs_read_file_at(f, data_offset, data, data_len);
        if(res != 0) {
            SINXOS_LOG_WARN("Read indexed image failed: %d", res);
            sinxos_draw_buf_destroy(decoded);
            return false;
        }

        decoder_data->decoded = decoded;
        dsc->decoded = decoded;
        return true;
    }

    SINXOS_LOG_ERROR("Unknown src type: %d", dsc->src_type);
    return false;
#endif
}

#ifdef CONFIG_USE_BIN_DECODER
static bool decode_rgb(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc)
{
    bool res;
    decoder_data_t * decoder_data = dsc->user_data;
    struct file * f = decoder_data->f;
    sinxos_color_format_t cf = dsc->header.cf;

    uint32_t len = dsc->header.stride * dsc->header.h;
    if(cf == SINXOS_COLOR_FORMAT_RGB565A8) {
        len += (dsc->header.stride / 2) * dsc->header.h; /*A8 mask*/
    }

    sinxos_draw_buf_t * decoded = sinxos_draw_buf_create(dsc->header.w, dsc->header.h, cf, dsc->header.stride);
    if(decoded == NULL) {
        SINXOS_LOG_ERROR("No memory for rgb file read");
        return false;
    }

    uint8_t * img_data = decoded->data;

    res = fs_read_file_at(f, sizeof(sinxos_image_header_t), img_data, len);
    if(res != 0) {
        SINXOS_LOG_WARN("Read rgb file failed: %d", res);
        sinxos_draw_buf_destroy(decoded);
        return false;
    }

    dsc->decoded = decoded;
    decoder_data->decoded = decoded; /*Free when decoder closes*/
    return true;
}
#endif

/**
 * Extend A1/2/4 to A8 with interpolation to reduce rounding error.
 */
static inline uint8_t bit_extend(uint8_t value, uint8_t bpp)
{
    if(value == 0) return 0;

    uint8_t res = value;
    uint8_t bpp_now = bpp;
    while(bpp_now < 8) {
        res |= value << (8 - bpp_now);
        bpp_now += bpp;
    };

    return res;
}

static bool decode_alpha_only(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc)
{
    bool res;
    decoder_data_t * decoder_data = dsc->user_data;
    uint8_t bpp = sinxos_color_format_get_bpp(dsc->header.cf);
    uint32_t w = (dsc->header.stride * 8) / bpp;
    uint32_t buf_stride = (w * 8 + 7) >> 3; /*stride for img_data*/
    uint32_t buf_len = w * dsc->header.h; /*always decode to A8 format*/
    sinxos_draw_buf_t * decoded;
    uint32_t file_len = (uint32_t)dsc->header.stride * dsc->header.h;

    decoded = sinxos_draw_buf_create(w, dsc->header.h, SINXOS_COLOR_FORMAT_A8, buf_stride);
    if(decoded == NULL) {
        SINXOS_LOG_ERROR("Out of memory");
        return false;
    }

    uint8_t * img_data = decoded->data;

    if(dsc->header.flags & SINXOS_IMAGE_FLAGS_COMPRESSED) {
        /*Copy from image data*/
        memcpy(img_data, decoder_data->decompressed->data, file_len);
    }
    else if(dsc->src_type == SINXOS_IMAGE_SRC_FILE) {
        res = fs_read_file_at(decoder_data->f, sizeof(sinxos_image_header_t), img_data, file_len);
        if(res != 0) {
            SINXOS_LOG_WARN("Read header failed: %d", res);
            sinxos_draw_buf_destroy(decoded);
            return false;
        }
    }
    else if(dsc->src_type == SINXOS_IMAGE_SRC_VARIABLE) {
        /*Copy from image data*/
        memcpy(img_data, ((sinxos_image_dsc_t *)dsc->src)->data, file_len);
    }

    if(dsc->header.cf != SINXOS_COLOR_FORMAT_A8) {
        /*Convert A1/2/4 to A8 from last pixel to first pixel*/
        uint8_t * in = img_data + file_len - 1;
        uint8_t * out = img_data + buf_len - 1;
        uint8_t mask = (1 << bpp) - 1;
        uint8_t shift = 0;
        for(uint32_t i = 0; i < buf_len; i++) {
            /**
             * Rounding error:
             * Take bpp = 4 as example, alpha value of 0x0 to 0x0F should be
             * mapped to 0x00 to 0xFF. Using below equation will give us 0x00 to 0xF0
             * thus causes error. We can simply interpolate the value to fix it.
             *
             * Equation: *out = ((*in >> shift) & mask) << (8 - bpp);
             * Ideal: *out = ((*in >> shift) & mask) * 255 / ((1L << bpp) - 1)
             */
            uint8_t value = ((*in >> shift) & mask);
            *out = bit_extend(value, bpp);
            shift += bpp;
            if(shift >= 8) {
                shift = 0;
                in--;
            }
            out--;
        }
    }

    decoder_data->decoded = decoded;
    dsc->decoded = decoded;
    return true;
}

static bool decode_compressed(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc)
{
    uint32_t len;
    int compressed_len;
    decoder_data_t * decoder_data = get_decoder_data(dsc);
    bool res;
    uint8_t * file_buf = NULL;
    sinxos_image_compressed_t * compressed = &decoder_data->compressed;

    memset(compressed, 0, sizeof(sinxos_image_compressed_t));

    if(dsc->src_type == SINXOS_IMAGE_SRC_FILE) {
        struct file * f = decoder_data->f;

        if(file_seek(f, 0, SEEK_END) != 0 || file_get_length(f, &compressed_len) != 0) {
            SINXOS_LOG_WARN("Failed to get compressed file len");
            return false;
        }

        compressed_len -= sizeof(sinxos_image_header_t);
        compressed_len -= 12;

        /*Read compress header*/
        len = 12;
        res = fs_read_file_at(f, sizeof(sinxos_image_header_t), compressed, len);
        if(res != 0) {
            SINXOS_LOG_WARN("Read compressed header failed: %d", res);
            return false;
        }

        if(compressed->compressed_size != compressed_len) {
            SINXOS_LOG_WARN("Compressed size mismatch: %" PRIu32" != %" PRIu32, compressed->compressed_size, compressed_len);
            return false;
        }

        file_buf = malloc(compressed_len);
        if(file_buf == NULL) {
            SINXOS_LOG_WARN("No memory for compressed file");
            return false;

        }

        /*Continue to read the compressed data following compression header*/
        res = file_read(f, file_buf, compressed_len);
        if(res != 0) {
            SINXOS_LOG_WARN("Read compressed file failed: %d", res);
            free(file_buf);
            return false;
        }

        /*Decompress the image*/
        compressed->data = file_buf;
    }
    else if(dsc->src_type == SINXOS_IMAGE_SRC_VARIABLE) {
        sinxos_image_dsc_t * image = (sinxos_image_dsc_t *)dsc->src;
        compressed_len = image->data_size;

        /*Read compress header*/
        len = 12;
        compressed_len -= len;
        memcpy(compressed, image->data, len);
        compressed->data = image->data + len;
        if(compressed->compressed_size != compressed_len) {
            SINXOS_LOG_WARN("Compressed size mismatch: %" PRIu32" != %" PRIu32, compressed->compressed_size, compressed_len);
            return false;
        }
    }
    else {
        SINXOS_LOG_WARN("Compressed image only support file or variable");
        return false;
    }

    res = decompress_image(dsc, compressed);
    compressed->data = NULL; /*No need to store the data any more*/
    free(file_buf);
    if(res != true) {
        SINXOS_LOG_WARN("Decompress failed");
        return false;
    }

    /*Depends on the cf, need to further decode image like an C-array image*/
    sinxos_image_dsc_t * image = (sinxos_image_dsc_t *)dsc->src;
    if(image->data == NULL) {
        return false;
    }

    sinxos_color_format_t cf = dsc->header.cf;
    if(SINXOS_COLOR_FORMAT_IS_INDEXED(cf)) {
        if(dsc->args.use_indexed) res = load_indexed(decoder, dsc);
        else res = decode_indexed(decoder, dsc);
    }
    else if(SINXOS_COLOR_FORMAT_IS_ALPHA_ONLY(cf)) {
        res = decode_alpha_only(decoder, dsc);
    }
    else {
        /*The decompressed data is the original image data.*/
        dsc->decoded = decoder_data->decompressed;

        /*Transfer ownership of decompressed to `decoded` since it can be used directly*/
        decoder_data->decoded = decoder_data->decompressed;
        decoder_data->decompressed = NULL;
        res = true;
    }

    return res;
}

static bool decode_indexed_line(sinxos_color_format_t color_format, const sinxos_color32_t * palette, int32_t x,
                                       int32_t w_px, const uint8_t * in, sinxos_color32_t * out)
{
    uint8_t px_size;
    uint16_t mask;

    int8_t shift   = 0;
    switch(color_format) {
        case SINXOS_COLOR_FORMAT_I1:
            px_size = 1;
            in += x / 8;                /*8pixel per byte*/
            shift = 7 - (x & 0x7);
            break;
        case SINXOS_COLOR_FORMAT_I2:
            px_size = 2;
            in += x / 4;                /*4pixel per byte*/
            shift = 6 - 2 * (x & 0x3);
            break;
        case SINXOS_COLOR_FORMAT_I4:
            px_size = 4;
            in += x / 2;                /*2pixel per byte*/
            shift = 4 - 4 * (x & 0x1);
            break;
        case SINXOS_COLOR_FORMAT_I8:
            px_size = 8;
            in += x;
            shift = 0;
            break;
        default:
            return false;
    }

    mask   = (1 << px_size) - 1; /*E.g. px_size = 2; mask = 0x03*/

    int32_t i;
    for(i = 0; i < w_px; i++) {
        uint8_t val_act = (*in >> shift) & mask;
        out[i] = palette[val_act];

        shift -= px_size;
        if(shift < 0) {
            shift = 8 - px_size;
            in++;
        }
    }
    return true;
}

static int fs_read_file_at(struct file* f, uint32_t pos, void * buff, uint32_t btr)
{
    int res = -1;

    res = file_seek(f, pos, SEEK_SET);
    if(res != 0) {
        return res;
    }

    res |= file_read(f, buff, btr);
    if(res != 0) {
        return res;
    }

    return 0;
}

static bool decompress_image(sinxos_image_decoder_dsc_t * dsc, const sinxos_image_compressed_t * compressed)
{
    /*Need to store decompressed data to decoder to free on close*/
    decoder_data_t * decoder_data = get_decoder_data(dsc);
    if(decoder_data == NULL) {
        return false;
    }

    uint8_t * img_data;
    uint32_t out_len = compressed->decompressed_size;
    uint32_t input_len = compressed->compressed_size;

    /**
     * @todo
     * FIXME, RLE compressed image needs extra memory because decompression operates on
     * pixel unit not byte unit. Should optimize RLE decompress to not write to extra memory.
     */
    dsc->header.h += 1;
    sinxos_draw_buf_t * decompressed = sinxos_draw_buf_create(dsc->header.w, dsc->header.h, dsc->header.cf, dsc->header.stride);
    if(decompressed == NULL) {
        SINXOS_LOG_WARN("No memory for decompressed image, input: %" PRIu32 ", output: %" PRIu32, input_len, out_len);
        return false;
    }

    dsc->header.h -= 1; /*Change it back*/
    if(decompressed->data_size < out_len) {
        SINXOS_LOG_WARN("decompressed size mismatch: %" PRIu32 ", %" PRIu32, decompressed->data_size, out_len);
        sinxos_draw_buf_destroy(decompressed);
        return false;
    }

    img_data = decompressed->data;

    if(compressed->method == SINXOS_IMAGE_COMPRESS_LZ4) {
#if 1
        const char * input = (const char *)compressed->data;
        char * output = (char *)img_data;
        int len;
        len = LZ4_decompress_safe(input, output, input_len, out_len);
        if(len < 0 || (uint32_t)len != compressed->decompressed_size) {
            SINXOS_LOG_WARN("Decompress failed: %" PRId32 ", got: %" PRId32, out_len, len);
            sinxos_draw_buf_destroy(decompressed);
            return false;
        }
#else
        SINXOS_LOG_WARN("LZ4 decompress is not enabled");
        sinxos_draw_buf_destroy(decompressed);
        return false;
#endif
    }
    else {
        SINXOS_LOG_WARN("Unknown compression method: %d", compressed->method);
        sinxos_draw_buf_destroy(decompressed);
        return false;
    }

    decoder_data->decompressed = decompressed; /*Free on decoder close*/
    return true;
}

static void bin_decoder_cache_free_cb(sinxos_image_cache_data_t * cached_data, void * user_data)
{
    sinxos_draw_buf_destroy((sinxos_draw_buf_t *)cached_data->decoded);
    if(cached_data->src_type == SINXOS_IMAGE_SRC_FILE) free((void *)cached_data->src);
}


#endif