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

#include "sinxos/gui/controls/sinxos-qrcode.h"
#include "sinxos/assert.h"
#include "sinxos/gui/core/font/qrcodegen.h"

#ifdef CONFIG_USE_QRCODE


#define MY_CLASS &sinxos_qrcode_class

static void sinxos_qrcode_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_qrcode_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);

const sinxos_obj_class_t sinxos_qrcode_class = {
    .constructor_cb = sinxos_qrcode_constructor,
    .destructor_cb = sinxos_qrcode_destructor,
    .instance_size = sizeof(sinxos_qrcode_t),
    .base_class = &sinxos_canvas_class,
    .name = "qrcode",
};


sinxos_obj_t * sinxos_qrcode_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

void sinxos_qrcode_set_size(sinxos_obj_t * obj, int32_t size)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_draw_buf_t * old_buf = sinxos_canvas_get_draw_buf(obj);
    sinxos_draw_buf_t * new_buf = sinxos_draw_buf_create(size, size, SINXOS_COLOR_FORMAT_I1, CONFIG_STRIDE_AUTO);
    if(new_buf == NULL) {
        SINXOS_LOG_ERROR("malloc failed for canvas buffer");
        return;
    }

    sinxos_canvas_set_draw_buf(obj, new_buf);
    SINXOS_LOG_INFO("set canvas buffer: %p, size = %d", new_buf, (int)size);

    /*Clear canvas buffer*/
    sinxos_canvas_fill_bg(obj, sinxos_color_white(), SINXOS_OPA_COVER);

    if(old_buf != NULL) sinxos_draw_buf_destroy(old_buf);
}

void sinxos_qrcode_set_dark_color(sinxos_obj_t * obj, sinxos_color_t color)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_qrcode_t * qrcode = (sinxos_qrcode_t *)obj;
    qrcode->dark_color = color;
}

void sinxos_qrcode_set_light_color(sinxos_obj_t * obj, sinxos_color_t color)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_qrcode_t * qrcode = (sinxos_qrcode_t *)obj;
    qrcode->light_color = color;
}

bool sinxos_qrcode_update(sinxos_obj_t * obj, const void * data, uint32_t data_len)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_qrcode_t * qrcode = (sinxos_qrcode_t *)obj;

    sinxos_draw_buf_t * draw_buf = sinxos_canvas_get_draw_buf(obj);
    if(draw_buf == NULL) {
        SINXOS_LOG_ERROR("canvas draw buffer is NULL");
        return false;
    }

    sinxos_canvas_set_palette(obj, 0, sinxos_color_to_32(qrcode->dark_color, 0xff));
    sinxos_canvas_set_palette(obj, 1, sinxos_color_to_32(qrcode->light_color, 0xff));
    sinxos_color_t c = sinxos_get_color_from_hex(1);
    sinxos_canvas_fill_bg(obj, c, SINXOS_OPA_COVER);

    if(data_len > qrcodegen_BUFFER_LEN_MAX) return false;

    int32_t qr_version = qrcodegen_getMinFitVersion(qrcodegen_Ecc_MEDIUM, data_len);
    if(qr_version <= 0) return false;
    int32_t qr_size = qrcodegen_version2size(qr_version);
    if(qr_size <= 0) return false;
    int32_t scale = draw_buf->header.w / qr_size;
    if(scale <= 0) return false;

    /* Pick the largest QR code that still maintains scale. */
    for(int32_t i = qr_version + 1; i < qrcodegen_VERSION_MAX; i++) {
        if(qrcodegen_version2size(i) * scale > draw_buf->header.w)
            break;

        qr_version = i;
    }
    qr_size = qrcodegen_version2size(qr_version);

    uint8_t * qr0 = malloc(qrcodegen_BUFFER_LEN_FOR_VERSION(qr_version));
    assert(qr0);
    uint8_t * data_tmp = malloc(qrcodegen_BUFFER_LEN_FOR_VERSION(qr_version));
    assert(data_tmp);
    memcpy(data_tmp, data, data_len);

    bool ok = qrcodegen_encodeBinary(data_tmp, data_len,
                                     qr0, qrcodegen_Ecc_MEDIUM,
                                     qr_version, qr_version,
                                     qrcodegen_Mask_AUTO, true);

    if(!ok) {
        free(qr0);
        free(data_tmp);
        return false;
    }

    int32_t obj_w = draw_buf->header.w;
    qr_size = qrcodegen_getSize(qr0);
    scale = obj_w / qr_size;
    int scaled = qr_size * scale;
    int margin = (obj_w - scaled) / 2;
    uint8_t * buf_u8 = (uint8_t *)draw_buf->data + 8;    /*+8 skip the palette*/

    /* Copy the qr code canvas:
     * A simple `sinxos_canvas_set_px` would work but it's slow for so many pixels.
     * So buffer 1 byte (8 px) from the qr code and set it in the canvas image */
    uint32_t row_byte_cnt = draw_buf->header.stride;
    int y;
    for(y = margin; y < scaled + margin; y += scale) {
        uint8_t b = 0;
        uint8_t p = 0;
        bool aligned = false;
        int x;
        for(x = margin; x < scaled + margin; x++) {
            bool a = qrcodegen_getModule(qr0, (x - margin) / scale, (y - margin) / scale);

            if(aligned == false && (x & 0x7) == 0) aligned = true;

            if(aligned == false) {
                c = sinxos_get_color_from_hex(a ? 0 : 1);
                sinxos_canvas_set_px(obj, x, y, c, SINXOS_OPA_COVER);
            }
            else {
                if(!a) b |= (1 << (7 - p));
                p++;
                if(p == 8) {
                    uint32_t px = row_byte_cnt * y + (x >> 3);
                    buf_u8[px] = b;
                    b = 0;
                    p = 0;
                }
            }
        }

        /*Process the last byte of the row*/
        if(p) {
            /*Make the rest of the bits white*/
            b |= (1 << (8 - p)) - 1;

            uint32_t px = row_byte_cnt * y + (x >> 3);
            buf_u8[px] = b;
        }

        /*The Qr is probably scaled so simply to the repeated rows*/
        int s;
        const uint8_t * row_ori = buf_u8 + row_byte_cnt * y;
        for(s = 1; s < scale; s++) {
            memcpy((uint8_t *)buf_u8 + row_byte_cnt * (y + s), row_ori, row_byte_cnt);
        }
    }

    free(qr0);
    free(data_tmp);
    return true;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_qrcode_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    /*Set default size*/
    sinxos_qrcode_set_size(obj, CONFIG_DPI);

    /*Set default color*/
    sinxos_qrcode_set_dark_color(obj, sinxos_color_black());
    sinxos_qrcode_set_light_color(obj, sinxos_color_white());
}

static void sinxos_qrcode_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_draw_buf_t * draw_buf = sinxos_canvas_get_draw_buf(obj);
    if(draw_buf == NULL) return;
    sinxos_image_cache_drop(draw_buf);

    /*@fixme destroy buffer in cache free_cb.*/
    sinxos_draw_buf_destroy(draw_buf);
}

#endif /*CONFIG_USE_QRCODE*/
