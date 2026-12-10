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

#include "sinxos/string.h"
#include "sinxos/fs/fs.h"
#include "sinxos/fcntl.h"
#include "sinxos/gui/core/misc/sinxos-gui-types.h"
#include "sinxos/gui/core/draw/sinxos-image-buf.h"
#include "sinxos/gui/core/draw/sinxos-image-decoder.h"


#ifdef CONFIG_USE_BMP

typedef struct {
    struct file* f;
    unsigned int px_offset;
    int px_width;
    int px_height;
    unsigned int bpp;
    int row_size_bytes;
} bmp_dsc_t;

/**********************
 *  STATIC PROTOTYPES
 **********************/
static bool decoder_info(sinxos_image_decoder_t * decoder, const void * src, sinxos_image_header_t * header);

static bool decoder_open(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc);

static bool decoder_get_area(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc, const sinxos_area_t * full_area, sinxos_area_t * decoded_area);

static void decoder_close(sinxos_image_decoder_t * dec, sinxos_image_decoder_dsc_t * dsc);


void sinxos_bmp_init(void)
{
    sinxos_image_decoder_t * dec = sinxos_image_decoder_create();
    sinxos_image_decoder_set_info_cb(dec, decoder_info);
    sinxos_image_decoder_set_open_cb(dec, decoder_open);
    sinxos_image_decoder_set_get_area_cb(dec, decoder_get_area);
    sinxos_image_decoder_set_close_cb(dec, decoder_close);
}

void sinxos_bmp_deinit(void)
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
 * Get info about a BMP image
 * @param src can be file name or pointer to a C array
 * @param header store the info here
 * @return true: no error; false: can't get the info
 */
static bool decoder_info(sinxos_image_decoder_t * decoder, const void * src, sinxos_image_header_t * header)
{
    sinxos_image_src_t src_type = sinxos_image_src_get_type(src);          /*Get the source type*/

    /*If it's a BMP file...*/
    if(src_type == SINXOS_IMAGE_SRC_FILE) {
        const char * fn = src;
        if(strcmp(file_get_ext(fn), "bmp") == 0) {              /*Check the extension*/
            /*Save the data in the header*/
            struct file f;
            int res = file_open(&f, src, O_RDONLY);
            if(res != 0) return false;
            uint8_t headers[54];

            file_read(&f, headers, 54);
            uint32_t w;
            uint32_t h;
            memcpy(&w, headers + 18, 4);
            memcpy(&h, headers + 22, 4);
            header->w = w;
            header->h = h;
            file_close(&f);

            uint16_t bpp;
            memcpy(&bpp, headers + 28, 2);
            switch(bpp) {
                case 16:
                    header->cf = SINXOS_COLOR_FORMAT_RGB565;
                    break;
                case 24:
                    header->cf = SINXOS_COLOR_FORMAT_RGB888;
                    break;
                case 32:
                    header->cf = SINXOS_COLOR_FORMAT_ARGB8888;
                    break;
                default:
                    SINXOS_LOG_WARN("Not supported bpp: %d", bpp);
                    return true;
            }
            return true;
        }
    }
    /* BMP file as data not supported for simplicity.
     * Convert them to LVGL compatible C arrays directly. */
    else if(src_type == SINXOS_IMAGE_SRC_VARIABLE) {
        return false;
    }

    return false;         /*If didn't succeeded earlier then it's an error*/
}

/**
 * Open a BMP image and return the decided image
 * @param decoder pointer to the decoder
 * @param dsc     pointer to the decoder descriptor
 * @return true: no error; false: can't open the image
 */
static bool decoder_open(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc)
{
    /*If it's a BMP file...*/
    if(dsc->src_type == SINXOS_IMAGE_SRC_FILE) {
        const char * fn = dsc->src;

        if(strcmp(file_get_ext(fn), "bmp") != 0) {
            return false;       /*Check the extension*/
        }

        bmp_dsc_t b;
        memset(&b, 0x00, sizeof(b));

        int res = file_open(b.f, dsc->src, O_RDONLY);
        if(res == true) return false;

        uint8_t header[54];
        file_read(b.f, header, 54);

        if(0x42 != header[0] || 0x4d != header[1]) {
            file_close(b.f);
            return false;
        }

        memcpy(&b.px_offset, header + 10, 4);
        memcpy(&b.px_width, header + 18, 4);
        memcpy(&b.px_height, header + 22, 4);
        memcpy(&b.bpp, header + 28, 2);
        b.row_size_bytes = ((b.bpp * b.px_width + 31) / 32) * 4;

        dsc->user_data = malloc(sizeof(bmp_dsc_t));
        assert(dsc->user_data);
        if(dsc->user_data == NULL) return false;
        memcpy(dsc->user_data, &b, sizeof(b));
        return true;
    }
    /* BMP file as data not supported for simplicity.
     * Convert them to LVGL compatible C arrays directly. */
    else if(dsc->src_type == SINXOS_IMAGE_SRC_VARIABLE) {
        return false;
    }

    return false;    /*If not returned earlier then it failed*/
}

static bool decoder_get_area(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc, const sinxos_area_t * full_area, sinxos_area_t * decoded_area)
{
    bmp_dsc_t * b = dsc->user_data;
    sinxos_draw_buf_t * decoded = (void *)dsc->decoded;

    if(decoded_area->y1 == SINXOS_COORD_MIN) {
        *decoded_area = *full_area;
        decoded_area->y2 = decoded_area->y1;
        if(decoded == NULL) decoded = sinxos_draw_buf_create(sinxos_area_get_width(full_area), 1, dsc->header.cf, CONFIG_STRIDE_AUTO);
        dsc->decoded = decoded;
    }
    else {
        decoded_area->y1++;
        decoded_area->y2++;
    }

    if(decoded_area->y1 > full_area->y2) {
        return false;
    }
    else {
        int32_t y = (b->px_height - 1) - (decoded_area->y1); /*BMP images are stored upside down*/
        uint32_t p = b->px_offset + b->row_size_bytes * y;
        p += (decoded_area->x1) * (b->bpp / 8);
        file_seek(b->f, p, SEEK_SET);
        uint32_t line_width_byte = sinxos_area_get_width(full_area) * (b->bpp / 8);
        file_read(b->f, decoded->data, line_width_byte);

        return true;
    }
}

/**
 * Free the allocated resources
 */
static void decoder_close(sinxos_image_decoder_t * decoder, sinxos_image_decoder_dsc_t * dsc)
{
    bmp_dsc_t * b = dsc->user_data;
    file_close(b->f);
    free(dsc->user_data);
    if(dsc->decoded) sinxos_draw_buf_destroy((void *)dsc->decoded);
}

#endif /*CONFIG_USE_BMP*/