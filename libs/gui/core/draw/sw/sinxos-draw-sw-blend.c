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
#include "sinxos/gui/core/draw/sw/sinxos-draw-sw-blend.h"

#ifdef CONFIG_USE_SW

void sinxos_draw_sw_blend(sinxos_draw_unit_t * draw_unit, const sinxos_draw_sw_blend_dsc_t * blend_dsc)
{
    /*Do not draw transparent things*/
    if(blend_dsc->opa <= SINXOS_OPA_MIN) return;
    if(blend_dsc->mask_buf && blend_dsc->mask_res == SINXOS_DRAW_SW_MASK_RES_TRANSP) return;

    sinxos_area_t blend_area;
    if(!_sinxos_area_intersect(&blend_area, blend_dsc->blend_area, draw_unit->clip_area)) return;

    ;
    sinxos_layer_t * layer = draw_unit->target_layer;
    uint32_t layer_stride_byte = sinxos_draw_buf_width_to_stride(sinxos_area_get_width(&layer->buf_area), layer->color_format);

    if(blend_dsc->src_buf == NULL) {
        _sinxos_draw_sw_blend_fill_dsc_t fill_dsc;
        fill_dsc.dest_w = sinxos_area_get_width(&blend_area);
        fill_dsc.dest_h = sinxos_area_get_height(&blend_area);
        fill_dsc.dest_stride = layer_stride_byte;
        fill_dsc.opa = blend_dsc->opa;
        fill_dsc.color = blend_dsc->color;

        if(blend_dsc->mask_buf == NULL) fill_dsc.mask_buf = NULL;
        else if(blend_dsc->mask_res == SINXOS_DRAW_SW_MASK_RES_FULL_COVER) fill_dsc.mask_buf = NULL;
        else fill_dsc.mask_buf = blend_dsc->mask_buf;

        fill_dsc.dest_buf = sinxos_draw_layer_go_to_xy(layer, blend_area.x1 - layer->buf_area.x1, blend_area.y1 - layer->buf_area.y1);

        if(fill_dsc.mask_buf) {
            fill_dsc.mask_stride = blend_dsc->mask_stride == 0  ? sinxos_area_get_width(blend_dsc->mask_area) : blend_dsc->mask_stride;
            fill_dsc.mask_buf += fill_dsc.mask_stride * (blend_area.y1 - blend_dsc->mask_area->y1) + (blend_area.x1 - blend_dsc->mask_area->x1);
        }

        switch(layer->color_format) {
            case SINXOS_COLOR_FORMAT_RGB565:
#ifdef CONFIG_USE_OPENCL
                sinxos_draw_sw_blend_color_to_rgb565_opencl(&fill_dsc);
#else
                sinxos_draw_sw_blend_color_to_rgb565(&fill_dsc);
#endif
                break;
            case SINXOS_COLOR_FORMAT_ARGB8888:
                sinxos_draw_sw_blend_color_to_argb8888(&fill_dsc);
                break;
            case SINXOS_COLOR_FORMAT_RGB888:
                sinxos_draw_sw_blend_color_to_rgb888(&fill_dsc, 3);
                break;
            case SINXOS_COLOR_FORMAT_XRGB8888:
                sinxos_draw_sw_blend_color_to_rgb888(&fill_dsc, 4);
                break;
            default:
                break;
        }
    }
    else {
        if(!_sinxos_area_intersect(&blend_area, &blend_area, blend_dsc->src_area)) {
            ;
            return;
        }

        _sinxos_draw_sw_blend_image_dsc_t image_dsc;
        image_dsc.dest_w = sinxos_area_get_width(&blend_area);
        image_dsc.dest_h = sinxos_area_get_height(&blend_area);
        image_dsc.dest_stride = layer_stride_byte;

        image_dsc.opa = blend_dsc->opa;
        image_dsc.blend_mode = blend_dsc->blend_mode;
        image_dsc.src_stride = blend_dsc->src_stride;
        image_dsc.src_color_format = blend_dsc->src_color_format;

        const uint8_t * src_buf = blend_dsc->src_buf;
        uint32_t src_px_size = sinxos_color_format_get_size(blend_dsc->src_color_format);
        src_buf += image_dsc.src_stride * (blend_area.y1 - blend_dsc->src_area->y1);
        src_buf += (blend_area.x1 - blend_dsc->src_area->x1) * src_px_size;
        image_dsc.src_buf = src_buf;

        if(blend_dsc->mask_buf == NULL) image_dsc.mask_buf = NULL;
        else if(blend_dsc->mask_res == SINXOS_DRAW_SW_MASK_RES_FULL_COVER) image_dsc.mask_buf = NULL;
        else image_dsc.mask_buf = blend_dsc->mask_buf;

        if(image_dsc.mask_buf) {
            image_dsc.mask_buf = blend_dsc->mask_buf;
            image_dsc.mask_stride = blend_dsc->mask_stride ? blend_dsc->mask_stride : sinxos_area_get_width(blend_dsc->mask_area);
            image_dsc.mask_buf += image_dsc.mask_stride * (blend_area.y1 - blend_dsc->mask_area->y1) + (blend_area.x1 - blend_dsc->mask_area->x1);
        }

        image_dsc.dest_buf = sinxos_draw_layer_go_to_xy(layer, blend_area.x1 - layer->buf_area.x1,
                                                    blend_area.y1 - layer->buf_area.y1);

        switch(layer->color_format) {
            case SINXOS_COLOR_FORMAT_RGB565:
            case SINXOS_COLOR_FORMAT_RGB565A8:
                sinxos_draw_sw_blend_image_to_rgb565(&image_dsc);
                break;
            case SINXOS_COLOR_FORMAT_ARGB8888:
                sinxos_draw_sw_blend_image_to_argb8888(&image_dsc);
                break;
            case SINXOS_COLOR_FORMAT_RGB888:
                sinxos_draw_sw_blend_image_to_rgb888(&image_dsc, 3);
                break;
            case SINXOS_COLOR_FORMAT_XRGB8888:
                sinxos_draw_sw_blend_image_to_rgb888(&image_dsc, 4);
                break;
            default:
                break;
        }
    }
    ;
}

#endif
