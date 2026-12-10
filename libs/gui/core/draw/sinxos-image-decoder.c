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

#include "sinxos/ltd-ll.h"
#include "sinxos/assert.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/draw/ltd-draw-image.h"
#include "sinxos/gui/ltd-gui-global.h"
#include "sinxos/gui/core/draw/ltd-image-decoder.h"


#define img_decoder_ll_p &(LTD_GLOBAL_DEFAULT()->img_decoder_ll)
#define img_cache_p (LTD_GLOBAL_DEFAULT()->img_cache)
#define img_header_cache_p (LTD_GLOBAL_DEFAULT()->img_header_cache)


static uint32_t img_width_to_stride(ltd_image_header_t * header);

/**
 * Get the header info of an image source, and return the a pointer to the decoder that can open it.
 * @param src       The image source (e.g. a filename or a pointer to a C array)
 * @param header    The header of the image
 * @return The decoder that can open the image source or NULL if not found (or can't open it).
 */
static ltd_image_decoder_t * image_decoder_get_info(const void * src, ltd_image_header_t * header);

#if CONFIG_DEFAULT_IMAGE_HEADER_CACHE_COUNT > 0
static ltd_cache_compare_res_t image_decoder_header_cache_compare_cb(const ltd_image_header_cache_data_t * lhs,
                                                                    const ltd_image_header_cache_data_t * rhs);
static void image_decoder_header_cache_free_cb(ltd_image_header_cache_data_t * entry, void * user_data);
#endif

#if CONFIG_DEFAULT_CACHE_SIZE > 0
static ltd_cache_compare_res_t image_decoder_cache_compare_cb(const ltd_image_cache_data_t * lhs,
                                                             const ltd_image_cache_data_t * rhs);
static void image_decoder_cache_free_cb(ltd_image_cache_data_t * entry, void * user_data);

static bool try_cache(ltd_image_decoder_dsc_t * dsc);
#endif
/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

/**
 * Initialize the image decoder module
 */
void _ltd_image_decoder_init(void)
{
    ltd_ll_init(img_decoder_ll_p, sizeof(ltd_image_decoder_t));

#if CONFIG_DEFAULT_CACHE_SIZE > 0
    img_cache_p = ltd_cache_create(&ltd_cache_class_lru_rb_size,
    sizeof(ltd_image_cache_data_t), CONFIG_DEFAULT_CACHE_SIZE, (ltd_cache_ops_t) {
        .compare_cb = (ltd_cache_compare_cb_t)image_decoder_cache_compare_cb,
        .create_cb = NULL,
        .free_cb = (ltd_cache_free_cb_t)image_decoder_cache_free_cb,
    });

#endif

#if CONFIG_DEFAULT_IMAGE_HEADER_CACHE_COUNT > 0
    img_header_cache_p = ltd_cache_create(&ltd_cache_class_lru_rb_count,
    sizeof(ltd_image_header_cache_data_t), CONFIG_DEFAULT_IMAGE_HEADER_CACHE_COUNT, (ltd_cache_ops_t) {
        .compare_cb = (ltd_cache_compare_cb_t)image_decoder_header_cache_compare_cb,
        .create_cb = NULL,
        .free_cb = (ltd_cache_free_cb_t)image_decoder_header_cache_free_cb
    });
#endif
}

/**
 * Deinitialize the image decoder module
 */
void _ltd_image_decoder_deinit(void)
{
#if CONFIG_DEFAULT_CACHE_SIZE > 0
    ltd_cache_destroy(img_cache_p, NULL);
#endif

#if CONFIG_DEFAULT_IMAGE_HEADER_CACHE_COUNT > 0
    ltd_cache_destroy(img_header_cache_p, NULL);
#endif
    ltd_ll_clear(img_decoder_ll_p);
}

bool ltd_image_decoder_get_info(const void * src, ltd_image_header_t * header)
{
    ltd_image_decoder_t * decoder = image_decoder_get_info(src, header);
    if(decoder == NULL) return false;

    return true;
}

bool ltd_image_decoder_open(ltd_image_decoder_dsc_t * dsc, const void * src, const ltd_image_decoder_args_t * args)
{
    memset(dsc, 0, sizeof(ltd_image_decoder_dsc_t));

    if(src == NULL) return false;
    dsc->src = src;
    dsc->src_type = ltd_image_src_get_type(src);

#if CONFIG_DEFAULT_CACHE_SIZE > 0
    dsc->cache = img_cache_p;
    /*
     * Check the cache first
     * If the image is found in the cache, just return it.*/
    if(try_cache(dsc) == true) return true;
#endif

    /*Find the decoder that can open the image source, and get the header info in the same time.*/
    dsc->decoder = image_decoder_get_info(src, &dsc->header);
    if(dsc->decoder == NULL) return false;

    /*Duplicate the source if it's a file*/
    if(dsc->src_type == LTD_IMAGE_SRC_FILE) dsc->src = strdup(dsc->src);

    /*Make a copy of args*/
    dsc->args = args ? *args : (ltd_image_decoder_args_t) {
        .stride_align = CONFIG_DRAW_BUF_STRIDE_ALIGN != 1,
        .premultiply = false,
        .no_cache = false,
        .use_indexed = false,
    };

    /*
     * We assume that if a decoder can get the info, it can open the image.
     * If decoder open failed, free the source and return error.
     * If decoder open succeed, add the image to cache if enabled.
     * */
    bool res = dsc->decoder->open_cb(dsc->decoder, dsc);

    return res;
}

bool ltd_image_decoder_get_area(ltd_image_decoder_dsc_t * dsc, const ltd_area_t * full_area,
                                      ltd_area_t * decoded_area)
{
    bool res = false;
    if(dsc->decoder->get_area_cb) res = dsc->decoder->get_area_cb(dsc->decoder, dsc, full_area, decoded_area);

    return res;
}

void ltd_image_decoder_close(ltd_image_decoder_dsc_t * dsc)
{
    if(dsc->decoder) {
        if(dsc->decoder->close_cb) dsc->decoder->close_cb(dsc->decoder, dsc);

        if(dsc->src_type == LTD_IMAGE_SRC_FILE) {
            free((void *)dsc->src);
            dsc->src = NULL;
        }
    }
}

/**
 * Create a new image decoder
 * @return pointer to the new image decoder
 */
ltd_image_decoder_t * ltd_image_decoder_create(void)
{
    ltd_image_decoder_t * decoder;
    decoder = ltd_ll_ins_head(img_decoder_ll_p);
    assert(decoder);
    if(decoder == NULL) return NULL;

    memset(decoder, 0, sizeof(ltd_image_decoder_t));

    return decoder;
}

void ltd_image_decoder_delete(ltd_image_decoder_t * decoder)
{
    ltd_ll_remove(img_decoder_ll_p, decoder);
    free(decoder);
}

ltd_image_decoder_t * ltd_image_decoder_get_next(ltd_image_decoder_t * decoder)
{
    if(decoder == NULL)
        return ltd_ll_get_head(img_decoder_ll_p);
    else
        return ltd_ll_get_next(img_decoder_ll_p, decoder);
}

void ltd_image_decoder_set_info_cb(ltd_image_decoder_t * decoder, ltd_image_decoder_info_f_t info_cb)
{
    decoder->info_cb = info_cb;
}

void ltd_image_decoder_set_open_cb(ltd_image_decoder_t * decoder, ltd_image_decoder_open_f_t open_cb)
{
    decoder->open_cb = open_cb;
}

void ltd_image_decoder_set_get_area_cb(ltd_image_decoder_t * decoder, ltd_image_decoder_get_area_cb_t get_area_cb)
{
    decoder->get_area_cb = get_area_cb;
}

void ltd_image_decoder_set_close_cb(ltd_image_decoder_t * decoder, ltd_image_decoder_close_f_t close_cb)
{
    decoder->close_cb = close_cb;
}

void ltd_image_decoder_set_cache_free_cb(ltd_image_decoder_t * decoder, ltd_cache_free_cb_t cache_free_cb)
{
    decoder->cache_free_cb = cache_free_cb;
}

#if CONFIG_DEFAULT_CACHE_SIZE > 0
ltd_cache_entry_t * ltd_image_decoder_add_to_cache(ltd_image_decoder_t * decoder,
                                                 ltd_image_cache_data_t * search_key,
                                                 const ltd_draw_buf_t * decoded, void * user_data)
{
    ltd_cache_entry_t * cache_entry = ltd_cache_add(img_cache_p, search_key, NULL);
    if(cache_entry == NULL) {
        return NULL;
    }

    ltd_image_cache_data_t * cached_data;
    cached_data = ltd_cache_entry_get_data(cache_entry);

    /*Set the cache entry to decoder data*/
    cached_data->decoded = decoded;
    if(cached_data->src_type == LTD_IMAGE_SRC_FILE) {
        cached_data->src = strdup(cached_data->src);
    }
    cached_data->user_data = user_data; /*Need to free data on cache invalidate instead of decoder_close*/
    cached_data->decoder = decoder;

    return cache_entry;
}
#endif

ltd_draw_buf_t * ltd_image_decoder_post_process(ltd_image_decoder_dsc_t * dsc, ltd_draw_buf_t * decoded)
{
    if(decoded == NULL) return NULL; /*No need to adjust*/

    ltd_image_decoder_args_t * args = &dsc->args;
    if(args->stride_align && decoded->header.cf != LTD_COLOR_FORMAT_RGB565A8) {
        uint32_t stride_expect = ltd_draw_buf_width_to_stride(decoded->header.w, decoded->header.cf);
        if(decoded->header.stride != stride_expect) {
            LTD_LOG_TRACE("Stride mismatch");
            ltd_draw_buf_t * aligned = ltd_draw_buf_adjust_stride(decoded, stride_expect);
            if(aligned == NULL) {
                LTD_LOG_ERROR("No memory for Stride adjust.");
                return NULL;
            }

            decoded = aligned;
        }
    }

    /*Premultiply alpha channel*/
    if(args->premultiply
       && !LTD_COLOR_FORMAT_IS_ALPHA_ONLY(decoded->header.cf)
       && ltd_color_format_has_alpha(decoded->header.cf)
       && !ltd_draw_buf_has_flag(decoded, LTD_IMAGE_FLAGS_PREMULTIPLIED) /*Hasn't done yet*/
      ) {
        LTD_LOG_TRACE("Alpha premultiply.");
        if(ltd_draw_buf_has_flag(decoded, LTD_IMAGE_FLAGS_MODIFIABLE)) {
            /*Do it directly*/
            ltd_draw_buf_premultiply(decoded);
        }
        else {
            decoded = ltd_draw_buf_dup(decoded);
            if(decoded == NULL) {
                LTD_LOG_ERROR("No memory for premulitplying.");
                return NULL;
            }

            ltd_draw_buf_premultiply(decoded);
        }
    }

    return decoded;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static ltd_image_decoder_t * image_decoder_get_info(const void * src, ltd_image_header_t * header)
{
    memset(header, 0, sizeof(ltd_image_header_t));

    if(src == NULL) return NULL;

    ltd_image_src_t src_type = ltd_image_src_get_type(src);
    if(src_type == LTD_IMAGE_SRC_VARIABLE) {
        const ltd_image_dsc_t * img_dsc = src;
        if(img_dsc->data == NULL) return NULL;
    }

    ltd_image_decoder_t * decoder;

#if CONFIG_DEFAULT_IMAGE_HEADER_CACHE_COUNT > 0
    ltd_image_header_cache_data_t search_key;
    search_key.src_type = src_type;
    search_key.src = src;

    ltd_cache_entry_t * entry = ltd_cache_acquire(img_header_cache_p, &search_key, NULL);

    if(entry) {
        ltd_image_header_cache_data_t * cached_data = ltd_cache_entry_get_data(entry);
        *header = cached_data->header;
        decoder = cached_data->decoder;
        ltd_cache_release(img_header_cache_p, entry, NULL);
        return decoder;
    }
#endif

    LTD_LL_READ(img_decoder_ll_p, decoder) {
        /*Info and Open callbacks are required*/
        if(decoder->info_cb && decoder->open_cb) {
            bool res = decoder->info_cb(decoder, src, header);
            if(res == true) {
                if(header->stride == 0) header->stride = img_width_to_stride(header);
                break;
            }
        }
    }

#if CONFIG_DEFAULT_IMAGE_HEADER_CACHE_COUNT > 0
    if(decoder) {
        if(src_type == LTD_IMAGE_SRC_FILE) search_key.src = strdup(src);
        search_key.decoder = decoder;
        search_key.header = *header;
        entry = ltd_cache_add(img_header_cache_p, &search_key, NULL);

        if(entry == NULL) {
            if(src_type == LTD_IMAGE_SRC_FILE) free((void *)search_key.src);
            return NULL;
        }

        ltd_cache_release(img_header_cache_p, entry, NULL);
    }
#endif

    return decoder;
}

static uint32_t img_width_to_stride(ltd_image_header_t * header)
{
    if(header->cf == LTD_COLOR_FORMAT_RGB565A8) {
        return header->w * 2;
    }
    else {
        return ((uint32_t)header->w * ltd_color_format_get_bpp(header->cf) + 7) >> 3;
    }
}

#if CONFIG_DEFAULT_CACHE_SIZE > 0 || CONFIG_DEFAULT_IMAGE_HEADER_CACHE_COUNT > 0
inline static ltd_cache_compare_res_t image_decoder_common_compare(const void * lhs_src, ltd_image_src_t lhs_src_type,
                                                                  const void * rhs_src, ltd_image_src_t rhs_src_type)
{
    if(lhs_src_type == rhs_src_type) {
        if(lhs_src_type == LTD_IMAGE_SRC_FILE) {
            int32_t cmp_res = strcmp(lhs_src, rhs_src);
            if(cmp_res != 0) {
                return cmp_res > 0 ? 1 : -1;
            }
        }
        else if(lhs_src_type == LTD_IMAGE_SRC_VARIABLE) {
            if(lhs_src != rhs_src) {
                return lhs_src > rhs_src ? 1 : -1;
            }
        }
        return 0;
    }
    return lhs_src_type > rhs_src_type ? 1 : -1;
}
#endif

#if CONFIG_DEFAULT_IMAGE_HEADER_CACHE_COUNT > 0
static ltd_cache_compare_res_t image_decoder_header_cache_compare_cb(
    const ltd_image_header_cache_data_t * lhs,
    const ltd_image_header_cache_data_t * rhs)
{
    return image_decoder_common_compare(lhs->src, lhs->src_type, rhs->src, rhs->src_type);
}

static void image_decoder_header_cache_free_cb(ltd_image_header_cache_data_t * entry, void * user_data)
{
    if(entry->src_type == LTD_IMAGE_SRC_FILE) free((void *)entry->src);
}
#endif

#if CONFIG_DEFAULT_CACHE_SIZE > 0
static ltd_cache_compare_res_t image_decoder_cache_compare_cb(
    const ltd_image_cache_data_t * lhs,
    const ltd_image_cache_data_t * rhs)
{
    return image_decoder_common_compare(lhs->src, lhs->src_type, rhs->src, rhs->src_type);
}

static void image_decoder_cache_free_cb(ltd_image_cache_data_t * entry, void * user_data)
{
    const ltd_image_decoder_t * decoder = entry->decoder;
    if(decoder && decoder->cache_free_cb) {
        decoder->cache_free_cb(entry, user_data);
    }
}

static bool try_cache(ltd_image_decoder_dsc_t * dsc)
{
    ltd_cache_t * cache = dsc->cache;

    ltd_image_cache_data_t search_key;
    search_key.src_type = dsc->src_type;
    search_key.src = dsc->src;

    ltd_cache_entry_t * entry = ltd_cache_acquire(cache, &search_key, NULL);

    if(entry) {
        ltd_image_cache_data_t * cached_data = ltd_cache_entry_get_data(entry);
        dsc->decoded = cached_data->decoded;
        dsc->cache_entry = entry;     /*Save the cache to release it in decoder_close*/
        return true;
    }

    return false;
}
#endif
