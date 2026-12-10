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

#include "sinxos/gui/controls/sinxos-canvas.h"
#include "sinxos/gui/core/draw/sinxos-draw.h"
#include "sinxos/gui/core/sinxos-gui-refresh.h"
#include "sinxos/gui/core/sinxos-display.h"
#include "sinxos/gui/core/draw/sw/sinxos-draw-sw.h"
#include "sinxos/gui/core/misc/cache/sinxos-cache.h"
#include "sinxos/string.h"
#include "sinxos/math/math.h"
#include "sinxos/assert.h"
#include "sinxos/gui/controls/sinxos-image-private.h"


#ifdef CONFIG_USE_CANVAS

#define MY_CLASS &sinxos_canvas_class


static void sinxos_canvas_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_canvas_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);


const sinxos_obj_class_t sinxos_canvas_class = {
    .constructor_cb = sinxos_canvas_constructor,
    .destructor_cb = sinxos_canvas_destructor,
    .instance_size = sizeof(sinxos_canvas_t),
    .base_class = &sinxos_image_class,
    .name = "canvas",
};


sinxos_obj_t * sinxos_canvas_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void sinxos_canvas_set_buffer(sinxos_obj_t * obj, void * buf, int32_t w, int32_t h, sinxos_color_format_t cf)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(buf);

    sinxos_canvas_t * canvas = (sinxos_canvas_t *)obj;
    uint32_t stride = sinxos_draw_buf_width_to_stride(w, cf);
    sinxos_draw_buf_init(&canvas->static_buf, w, h, cf, stride, buf, stride * h);
    canvas->draw_buf = &canvas->static_buf;

    const void * src = sinxos_image_get_src(obj);
    if(src) {
        sinxos_image_cache_drop(src);
    }

    sinxos_image_set_src(obj, canvas->draw_buf);
    sinxos_image_cache_drop(canvas->draw_buf);
}

void sinxos_canvas_set_draw_buf(sinxos_obj_t * obj, sinxos_draw_buf_t * draw_buf)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(draw_buf);

    sinxos_canvas_t * canvas = (sinxos_canvas_t *)obj;
    canvas->draw_buf = draw_buf;

    const void * src = sinxos_image_get_src(obj);
    if(src) {
        sinxos_image_cache_drop(src);
    }

    sinxos_image_set_src(obj, draw_buf);
    sinxos_image_cache_drop(draw_buf);
}

void sinxos_canvas_set_px(sinxos_obj_t * obj, int32_t x, int32_t y, sinxos_color_t color, sinxos_opa_t opa)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_canvas_t * canvas = (sinxos_canvas_t *)obj;
    sinxos_draw_buf_t * draw_buf = canvas->draw_buf;

    sinxos_color_format_t cf = draw_buf->header.cf;
    uint32_t stride = draw_buf->header.stride;
    uint8_t * data = sinxos_draw_buf_goto_xy(draw_buf, x, y);

    if(SINXOS_COLOR_FORMAT_IS_INDEXED(cf)) {
        /*Indexed image bpp could be less than 8, calculate again*/
        uint8_t * buf = (uint8_t *)canvas->draw_buf->data;
        buf += 8;
        buf += y * stride;
        buf += x >> 3;
        uint32_t bit = 7 - (x & 0x7);
        uint32_t c_int = color.blue;

        *buf &= ~(1 << bit);
        *buf |= c_int << bit;
    }
    else if(cf == SINXOS_COLOR_FORMAT_A8) {
        *data = opa;
    }
    else if(cf == SINXOS_COLOR_FORMAT_RGB565) {
        sinxos_color16_t * buf = (sinxos_color16_t *)data;
        buf->red = color.red >> 3;
        buf->green = color.green >> 2;
        buf->blue = color.blue >> 3;
    }
    else if(cf == SINXOS_COLOR_FORMAT_RGB888) {
        data[2] = color.red;
        data[1] = color.green;
        data[0] = color.blue;
    }
    else if(cf == SINXOS_COLOR_FORMAT_XRGB8888) {
        data[2] = color.red;
        data[1] = color.green;
        data[0] = color.blue;
        data[3] = 0xFF;
    }
    else if(cf == SINXOS_COLOR_FORMAT_ARGB8888) {
        sinxos_color32_t * buf = (sinxos_color32_t *)data;
        buf->red = color.red;
        buf->green = color.green;
        buf->blue = color.blue;
        buf->alpha = opa;
    }
    sinxos_obj_invalidate(obj);
}

void sinxos_canvas_set_palette(sinxos_obj_t * obj, uint8_t id, sinxos_color32_t c)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_canvas_t * canvas = (sinxos_canvas_t *)obj;

    sinxos_image_dsc_t dsc;
    sinxos_draw_buf_to_image(canvas->draw_buf, &dsc);

    sinxos_image_buf_set_palette(&dsc, id, c);
    sinxos_obj_invalidate(obj);
}

/*=====================
 * Getter functions
 *====================*/

sinxos_draw_buf_t * sinxos_canvas_get_draw_buf(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_canvas_t * canvas = (sinxos_canvas_t *)obj;
    return canvas->draw_buf;
}

sinxos_color32_t sinxos_canvas_get_px(sinxos_obj_t * obj, int32_t x, int32_t y)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_color32_t ret = { 0 };
    sinxos_canvas_t * canvas = (sinxos_canvas_t *)obj;
    if(canvas->draw_buf == NULL) return ret;

    sinxos_image_header_t * header = &canvas->draw_buf->header;
    const uint8_t * px = sinxos_draw_buf_goto_xy(canvas->draw_buf, x, y);

    switch(header->cf) {
        case SINXOS_COLOR_FORMAT_ARGB8888:
            ret = *(sinxos_color32_t *)px;
            break;
        case SINXOS_COLOR_FORMAT_RGB888:
        case SINXOS_COLOR_FORMAT_XRGB8888:
            ret.red = px[2];
            ret.green = px[1];
            ret.blue = px[0];
            ret.alpha = 0xFF;
            break;
        case SINXOS_COLOR_FORMAT_RGB565: {
                sinxos_color16_t * c16 = (sinxos_color16_t *) px;
                ret.red = (c16[x].red * 2106) >> 8;  /*To make it rounded*/
                ret.green = (c16[x].green * 1037) >> 8;
                ret.blue = (c16[x].blue * 2106) >> 8;
                ret.alpha = 0xFF;
                break;
            }
        case SINXOS_COLOR_FORMAT_A8: {
                sinxos_color_t alpha_color = sinxos_obj_get_style_image_recolor(obj, SINXOS_PART_MAIN);
                ret.red = alpha_color.red;
                ret.green = alpha_color.green;
                ret.blue = alpha_color.blue;
                ret.alpha = px[0];
                break;
            }
        default:
            memset(&ret, 0, sizeof(sinxos_color32_t));
            break;
    }

    return ret;
}

sinxos_image_dsc_t * sinxos_canvas_get_image(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_canvas_t * canvas = (sinxos_canvas_t *)obj;
    return (sinxos_image_dsc_t *)canvas->draw_buf;
}

const void * sinxos_canvas_get_buf(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_canvas_t * canvas = (sinxos_canvas_t *)obj;
    if(canvas->draw_buf)
        return canvas->draw_buf->unaligned_data;

    return NULL;
}

/*=====================
 * Other functions
 *====================*/

void sinxos_canvas_copy_buf(sinxos_obj_t * obj, const sinxos_area_t * canvas_area, sinxos_draw_buf_t * dest_buf,
                        const sinxos_area_t * dest_area)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(canvas_area && dest_buf);

    sinxos_canvas_t * canvas = (sinxos_canvas_t *)obj;
    if(canvas->draw_buf == NULL) return;

    assert(canvas->draw_buf->header.cf != dest_buf->header.cf);

    sinxos_draw_buf_copy(canvas->draw_buf, canvas_area, dest_buf, dest_area);
}

void sinxos_canvas_fill_bg(sinxos_obj_t * obj, sinxos_color_t color, sinxos_opa_t opa)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_canvas_t * canvas = (sinxos_canvas_t *)obj;
    sinxos_draw_buf_t * draw_buf = canvas->draw_buf;
    if(draw_buf == NULL) return;

    sinxos_image_header_t * header = &draw_buf->header;
    uint32_t x;
    uint32_t y;

    uint32_t stride = header->stride;
    uint8_t * data = draw_buf->data;
    if(header->cf == SINXOS_COLOR_FORMAT_RGB565) {
        uint16_t c16 = sinxos_color_to_u16(color);
        for(y = 0; y < header->h; y++) {
            uint16_t * buf16 = (uint16_t *)(data + y * stride);
            for(x = 0; x < header->w; x++) {
                buf16[x] = c16;
            }
        }
    }
    else if(header->cf == SINXOS_COLOR_FORMAT_XRGB8888 || header->cf == SINXOS_COLOR_FORMAT_ARGB8888) {
        uint32_t c32 = sinxos_color_to_u32(color);
        if(header->cf == SINXOS_COLOR_FORMAT_ARGB8888) {
            c32 &= 0x00ffffff;
            c32 |= (uint32_t)opa << 24;
        }
        for(y = 0; y < header->h; y++) {
            uint32_t * buf32 = (uint32_t *)(data + y * stride);
            for(x = 0; x < header->w; x++) {
                buf32[x] = c32;
            }
        }
    }
    else if(header->cf == SINXOS_COLOR_FORMAT_RGB888) {
        for(y = 0; y < header->h; y++) {
            uint8_t * buf8 = (uint8_t *)(data + y * stride);
            for(x = 0; x < header->w * 3; x += 3) {
                buf8[x + 0] = color.blue;
                buf8[x + 1] = color.green;
                buf8[x + 2] = color.red;
            }
        }
    }
    else {
        for(y = 0; y < header->h; y++) {
            for(x = 0; x < header->w; x++) {
                sinxos_canvas_set_px(obj, x, y, color, opa);
            }
        }
    }

    sinxos_obj_invalidate(obj);
}

void sinxos_canvas_init_layer(sinxos_obj_t * obj, sinxos_layer_t * layer)
{
    assert(obj);
    assert(layer);
    sinxos_canvas_t * canvas = (sinxos_canvas_t *)obj;
    if(canvas->draw_buf == NULL) return;

    sinxos_image_header_t * header = &canvas->draw_buf->header;
    sinxos_area_t canvas_area = {0, 0, header->w - 1,  header->h - 1};
    memset(layer, 0, sizeof(*layer));

    layer->draw_buf = canvas->draw_buf;
    layer->color_format = header->cf;
    layer->buf_area = canvas_area;
    layer->_clip_area = canvas_area;
}

void sinxos_canvas_finish_layer(sinxos_obj_t * canvas, sinxos_layer_t * layer)
{
    while(layer->draw_task_head) {
        sinxos_draw_dispatch_wait_for_request();
        sinxos_draw_dispatch_layer(sinxos_obj_get_display(canvas), layer);
    }
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_canvas_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
}

static void sinxos_canvas_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_canvas_t * canvas = (sinxos_canvas_t *)obj;
    if(canvas->draw_buf == NULL) return;

    sinxos_image_cache_drop(&canvas->draw_buf);
}

#endif /*CONFIG_USE_CANVAS*/