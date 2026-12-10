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

#include "sinxos/gui/core/draw/sw/sinxos-draw-sw.h"


#ifdef CONFIG_USE_SW

#include "sinxos/math/math.h"
#include "sinxos/log/sinxos-log.h"
#include "sinxos/string.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/sinxos-display.h"
#include "sinxos/gui/core/sinxos-display-private.h"
#include "sinxos/gui/core/sinxos-gui-refresh.h"
#include "sinxos/gui/core/misc/sinxos-color.h"
#include "sinxos/gui/sinxos-gui-global.h"

#define MAX_BUF_SIZE (uint32_t) (4 * sinxos_display_get_horizontal_resolution(sinxos_refresh_get_display()) * sinxos_color_format_get_size(sinxos_display_get_color_format(sinxos_refresh_get_display())))

#define SINXOS_DRAW_SW_IMAGE(...)   false

#define SINXOS_DRAW_SW_RGB565_RECOLOR(...)  false

#define SINXOS_DRAW_SW_RGB888_RECOLOR(...)  false


static void img_draw_core(sinxos_draw_unit_t * draw_unit, const sinxos_draw_image_dsc_t * draw_dsc,
                          const sinxos_image_decoder_dsc_t * decoder_dsc, sinxos_draw_image_sup_t * sup,
                          const sinxos_area_t * img_coords, const sinxos_area_t * clipped_img_area);


#define _draw_info SINXOS_GLOBAL_DEFAULT()->draw_info


void sinxos_draw_sw_layer(sinxos_draw_unit_t * draw_unit, const sinxos_draw_image_dsc_t * draw_dsc, const sinxos_area_t * coords)
{
    sinxos_layer_t * layer_to_draw = (sinxos_layer_t *)draw_dsc->src;

    /*It can happen that nothing was draw on a layer and therefore its buffer is not allocated.
     *In this case just return. */
    if(layer_to_draw->draw_buf == NULL) return;

    sinxos_draw_image_dsc_t new_draw_dsc = *draw_dsc;
    new_draw_dsc.src = layer_to_draw->draw_buf;
    sinxos_draw_sw_image(draw_unit, &new_draw_dsc, coords);
}

void sinxos_draw_sw_image(sinxos_draw_unit_t * draw_unit, const sinxos_draw_image_dsc_t * draw_dsc, const sinxos_area_t * coords)
{
    if(!draw_dsc->tile) {
        _sinxos_draw_image_normal_helper(draw_unit, draw_dsc, coords, img_draw_core);
    }
    else {
        _sinxos_draw_image_tiled_helper(draw_unit, draw_dsc, coords, img_draw_core);
    }
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void img_draw_core(sinxos_draw_unit_t * draw_unit, const sinxos_draw_image_dsc_t * draw_dsc,
                          const sinxos_image_decoder_dsc_t * decoder_dsc, sinxos_draw_image_sup_t * sup,
                          const sinxos_area_t * img_coords, const sinxos_area_t * clipped_img_area)
{
    bool transformed = draw_dsc->rotation != 0 || draw_dsc->scale_x != SINXOS_SCALE_NONE ||
                       draw_dsc->scale_y != SINXOS_SCALE_NONE ? true : false;

    sinxos_draw_sw_blend_dsc_t blend_dsc;
    const sinxos_draw_buf_t * decoded = decoder_dsc->decoded;
    const uint8_t * src_buf = decoded->data;
    const sinxos_image_header_t * header = &decoded->header;
    uint32_t img_stride = decoded->header.stride;
    sinxos_color_format_t cf = decoded->header.cf;

    memset(&blend_dsc, 0, sizeof(sinxos_draw_sw_blend_dsc_t));
    blend_dsc.opa = draw_dsc->opa;
    blend_dsc.blend_mode = draw_dsc->blend_mode;
    blend_dsc.src_stride = img_stride;

    if(!transformed && cf == SINXOS_COLOR_FORMAT_A8) {
        sinxos_area_t clipped_coords;
        if(!_sinxos_area_intersect(&clipped_coords, img_coords, draw_unit->clip_area)) return;

        blend_dsc.mask_buf = (sinxos_opa_t *)src_buf;
        blend_dsc.mask_area = img_coords;
        blend_dsc.mask_stride = img_stride;
        blend_dsc.src_buf = NULL;
        blend_dsc.color = draw_dsc->recolor;
        blend_dsc.mask_res = SINXOS_DRAW_SW_MASK_RES_CHANGED;

        blend_dsc.blend_area = img_coords;
        sinxos_draw_sw_blend(draw_unit, &blend_dsc);
    }
    else if(!transformed && cf == SINXOS_COLOR_FORMAT_RGB565A8 && draw_dsc->recolor_opa <= SINXOS_OPA_MIN) {
        int32_t src_h = sinxos_area_get_height(img_coords);
        int32_t src_w = sinxos_area_get_width(img_coords);
        blend_dsc.src_area = img_coords;
        blend_dsc.src_buf = src_buf;
        blend_dsc.mask_buf = (sinxos_opa_t *)src_buf;
        blend_dsc.mask_buf += img_stride * src_w / header->w * src_h;
        /**
         * Note, for RGB565A8, lacking of stride parameter, we always use
         * always half of RGB map stride as alpha map stride. The image should
         * be generated in this way too.
         */
        blend_dsc.mask_stride = img_stride / 2;
        blend_dsc.blend_area = img_coords;
        blend_dsc.mask_area = img_coords;
        blend_dsc.mask_res = SINXOS_DRAW_SW_MASK_RES_CHANGED;
        blend_dsc.src_color_format = SINXOS_COLOR_FORMAT_RGB565;
        sinxos_draw_sw_blend(draw_unit, &blend_dsc);
    }
    /*The simplest case just copy the pixels into the draw_buf. Blending will convert the colors if needed*/
    else if(!transformed && draw_dsc->recolor_opa <= SINXOS_OPA_MIN) {
        blend_dsc.src_area = img_coords;
        blend_dsc.src_buf = src_buf;
        blend_dsc.blend_area = img_coords;
        blend_dsc.src_color_format = cf;
        sinxos_draw_sw_blend(draw_unit, &blend_dsc);
    }
    /* check whethr it is possible to accelerate the operation in synchronouse mode */
    else if(false == SINXOS_DRAW_SW_IMAGE(transformed,      /* whether require transform */
                                                  cf,               /* image format */
                                                  src_buf,          /* image buffer */
                                                  img_coords,       /* src_h, src_w, src_x1, src_y1 */
                                                  img_stride,       /* image stride */
                                                  clipped_img_area, /* blend area */
                                                  draw_unit,        /* target buffer, buffer width, buffer height, buffer stride */
                                                  draw_dsc)) {      /* opa, recolour_opa and colour */
        /*In the other cases every pixel need to be checked one-by-one*/

        sinxos_area_t blend_area = *clipped_img_area;
        blend_dsc.blend_area = &blend_area;

        int32_t src_w = sinxos_area_get_width(img_coords);
        int32_t src_h = sinxos_area_get_height(img_coords);
        int32_t blend_w = sinxos_area_get_width(&blend_area);
        int32_t blend_h = sinxos_area_get_height(&blend_area);

        sinxos_color_format_t cf_final = cf;
        if(transformed) {
            if(cf == SINXOS_COLOR_FORMAT_RGB888 || cf == SINXOS_COLOR_FORMAT_XRGB8888) cf_final = SINXOS_COLOR_FORMAT_ARGB8888;
            else if(cf == SINXOS_COLOR_FORMAT_RGB565) cf_final = SINXOS_COLOR_FORMAT_RGB565A8;
        }

        uint8_t * tmp_buf;
        uint32_t px_size = sinxos_color_format_get_size(cf_final);
        int32_t buf_h;
        if(cf_final == SINXOS_COLOR_FORMAT_RGB565A8) {
            uint32_t buf_stride = blend_w * 3;
            buf_h = MAX_BUF_SIZE / buf_stride;
            if(buf_h > blend_h) buf_h = blend_h;
            tmp_buf = malloc(buf_stride * buf_h);
        }
        else {
            uint32_t buf_stride = blend_w * sinxos_color_format_get_size(cf_final);
            buf_h = MAX_BUF_SIZE / buf_stride;
            if(buf_h > blend_h) buf_h = blend_h;
            tmp_buf = malloc(buf_stride * buf_h);
        }
        assert(tmp_buf);

        blend_dsc.src_buf = tmp_buf;
        blend_dsc.src_color_format = cf_final;
        int32_t y_last = blend_area.y2;
        blend_area.y2 = blend_area.y1 + buf_h - 1;

        blend_dsc.src_area = &blend_area;
        if(cf_final == SINXOS_COLOR_FORMAT_RGB565A8) {
            /*RGB565A8 images will blended as RGB565 + mask
             *Therefore the stride can be different. */
            blend_dsc.src_stride = blend_w * 2;
            blend_dsc.mask_buf =  tmp_buf + blend_w * 2 * buf_h;
            blend_dsc.mask_stride = blend_w;
            blend_dsc.mask_area = &blend_area;
            blend_dsc.mask_res = SINXOS_DRAW_SW_MASK_RES_CHANGED;
            blend_dsc.src_color_format = SINXOS_COLOR_FORMAT_RGB565;
        }
        else if(cf_final == SINXOS_COLOR_FORMAT_A8) {
            blend_dsc.mask_buf = blend_dsc.src_buf;
            blend_dsc.mask_stride = blend_w;
            blend_dsc.mask_area = &blend_area;
            blend_dsc.mask_res = SINXOS_DRAW_SW_MASK_RES_CHANGED;
            blend_dsc.color = draw_dsc->recolor;
            blend_dsc.src_buf = NULL;
        }
        else {
            blend_dsc.src_stride = blend_w * sinxos_color_format_get_size(cf_final);
        }

        while(blend_area.y1 <= y_last) {
            /*Apply transformations if any or separate the channels*/
            sinxos_area_t relative_area;
            sinxos_area_copy(&relative_area, &blend_area);
            sinxos_area_move(&relative_area, -img_coords->x1, -img_coords->y1);
            if(transformed) {
                sinxos_draw_sw_transform(draw_unit, &relative_area, src_buf, src_w, src_h, img_stride,
                                     draw_dsc, sup, cf, tmp_buf);
            }
            else if(draw_dsc->recolor_opa >= SINXOS_OPA_MIN) {
                int32_t h = sinxos_area_get_height(&relative_area);
                if(cf_final == SINXOS_COLOR_FORMAT_RGB565A8) {
                    uint32_t stride_px = img_stride / 2;
                    const uint8_t * rgb_src_buf = src_buf + stride_px * 2 * relative_area.y1 + relative_area.x1 * 2;
                    const uint8_t * a_src_buf = src_buf + stride_px * 2 * src_h + stride_px * relative_area.y1 +
                                                relative_area.x1;
                    uint8_t * rgb_dest_buf = tmp_buf;
                    uint8_t * a_dest_buf = (uint8_t *)blend_dsc.mask_buf;
                    int32_t i;
                    for(i = 0; i < h; i++) {
                        memcpy(rgb_dest_buf, rgb_src_buf, blend_w * 2);
                        memcpy(a_dest_buf, a_src_buf, blend_w);
                        rgb_src_buf += stride_px * 2;
                        a_src_buf += stride_px;
                        rgb_dest_buf +=  blend_w * 2;
                        a_dest_buf += blend_w;
                    }
                }
                else if(cf_final != SINXOS_COLOR_FORMAT_A8) {
                    const uint8_t * src_buf_tmp = src_buf + img_stride * relative_area.y1 + relative_area.x1 * px_size;
                    uint8_t * dest_buf_tmp = tmp_buf;
                    int32_t i;
                    for(i = 0; i < h; i++) {
                        memcpy(dest_buf_tmp, src_buf_tmp, blend_w * px_size);
                        dest_buf_tmp += blend_w * px_size;
                        src_buf_tmp += img_stride;
                    }
                }
            }

            /*Apply recolor*/
            if(draw_dsc->recolor_opa > SINXOS_OPA_MIN) {
                sinxos_color_t color = draw_dsc->recolor;
                sinxos_opa_t mix = draw_dsc->recolor_opa;
                sinxos_opa_t mix_inv = 255 - mix;
                if(cf_final == SINXOS_COLOR_FORMAT_RGB565A8 || cf_final == SINXOS_COLOR_FORMAT_RGB565) {
                    if(false == SINXOS_DRAW_SW_RGB565_RECOLOR(tmp_buf, blend_area, color, mix)) {
                        uint16_t c_mult[3];
                        c_mult[0] = (color.blue >> 3) * mix;
                        c_mult[1] = (color.green >> 2) * mix;
                        c_mult[2] = (color.red >> 3) * mix;
                        uint16_t * buf16 = (uint16_t *)tmp_buf;
                        int32_t i;
                        int32_t size = sinxos_area_get_size(&blend_area);
                        for(i = 0; i < size; i++) {
                            buf16[i] = (((c_mult[2] + ((buf16[i] >> 11) & 0x1F) * mix_inv) << 3) & 0xF800) +
                                       (((c_mult[1] + ((buf16[i] >> 5) & 0x3F) * mix_inv) >> 3) & 0x07E0) +
                                       ((c_mult[0] + (buf16[i] & 0x1F) * mix_inv) >> 8);
                        }
                    }
                }
                else  if(cf_final != SINXOS_COLOR_FORMAT_A8) {
                    if(false == SINXOS_DRAW_SW_RGB888_RECOLOR(tmp_buf, blend_area, color, mix, cf_final)) {
                        uint32_t size = sinxos_area_get_size(&blend_area);
                        uint32_t i;
                        uint16_t c_mult[3];
                        c_mult[0] = color.blue * mix;
                        c_mult[1] = color.green * mix;
                        c_mult[2] = color.red * mix;
                        uint8_t * tmp_buf_2 = tmp_buf;
                        for(i = 0; i < size * px_size; i += px_size) {
                            tmp_buf_2[i + 0] = (c_mult[0] + (tmp_buf_2[i + 0] * mix_inv)) >> 8;
                            tmp_buf_2[i + 1] = (c_mult[1] + (tmp_buf_2[i + 1] * mix_inv)) >> 8;
                            tmp_buf_2[i + 2] = (c_mult[2] + (tmp_buf_2[i + 2] * mix_inv)) >> 8;
                        }
                    }
                }
            }

            /*Blend*/
            sinxos_draw_sw_blend(draw_unit, &blend_dsc);

            /*Go to the next area*/
            blend_area.y1 = blend_area.y2 + 1;
            blend_area.y2 = blend_area.y1 + buf_h - 1;
            if(blend_area.y2 > y_last) {
                blend_area.y2 = y_last;
                if(cf_final == SINXOS_COLOR_FORMAT_RGB565A8) {
                    blend_dsc.mask_buf =  tmp_buf + blend_w * 2 * sinxos_area_get_height(&blend_area);
                }
            }
        }

        free(tmp_buf);
    }
}

#endif /*CONFIG_USE_SW*/
