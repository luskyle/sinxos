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

#include "sinxos/gui/controls/ltd-canvas.h"
#include "sinxos/gui/core/draw/ltd-draw.h"
#include "sinxos/gui/core/ltd-gui-refresh.h"
#include "sinxos/gui/core/ltd-display.h"
#include "sinxos/gui/core/draw/sw/ltd-draw-sw.h"
#include "sinxos/gui/core/misc/cache/ltd-cache.h"
#include "sinxos/string.h"
#include "sinxos/math/math.h"
#include "sinxos/assert.h"
#include "sinxos/gui/controls/ltd-image-private.h"


#ifdef CONFIG_USE_CANVAS

#define MY_CLASS &ltd_canvas_class


static void ltd_canvas_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_canvas_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);


const ltd_obj_class_t ltd_canvas_class = {
    .constructor_cb = ltd_canvas_constructor,
    .destructor_cb = ltd_canvas_destructor,
    .instance_size = sizeof(ltd_canvas_t),
    .base_class = &ltd_image_class,
    .name = "canvas",
};


ltd_obj_t * ltd_canvas_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void ltd_canvas_set_buffer(ltd_obj_t * obj, void * buf, int32_t w, int32_t h, ltd_color_format_t cf)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(buf);

    ltd_canvas_t * canvas = (ltd_canvas_t *)obj;
    uint32_t stride = ltd_draw_buf_width_to_stride(w, cf);
    ltd_draw_buf_init(&canvas->static_buf, w, h, cf, stride, buf, stride * h);
    canvas->draw_buf = &canvas->static_buf;

    const void * src = ltd_image_get_src(obj);
    if(src) {
        ltd_image_cache_drop(src);
    }

    ltd_image_set_src(obj, canvas->draw_buf);
    ltd_image_cache_drop(canvas->draw_buf);
}

void ltd_canvas_set_draw_buf(ltd_obj_t * obj, ltd_draw_buf_t * draw_buf)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(draw_buf);

    ltd_canvas_t * canvas = (ltd_canvas_t *)obj;
    canvas->draw_buf = draw_buf;

    const void * src = ltd_image_get_src(obj);
    if(src) {
        ltd_image_cache_drop(src);
    }

    ltd_image_set_src(obj, draw_buf);
    ltd_image_cache_drop(draw_buf);
}

void ltd_canvas_set_px(ltd_obj_t * obj, int32_t x, int32_t y, ltd_color_t color, ltd_opa_t opa)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_canvas_t * canvas = (ltd_canvas_t *)obj;
    ltd_draw_buf_t * draw_buf = canvas->draw_buf;

    ltd_color_format_t cf = draw_buf->header.cf;
    uint32_t stride = draw_buf->header.stride;
    uint8_t * data = ltd_draw_buf_goto_xy(draw_buf, x, y);

    if(LTD_COLOR_FORMAT_IS_INDEXED(cf)) {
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
    else if(cf == LTD_COLOR_FORMAT_A8) {
        *data = opa;
    }
    else if(cf == LTD_COLOR_FORMAT_RGB565) {
        ltd_color16_t * buf = (ltd_color16_t *)data;
        buf->red = color.red >> 3;
        buf->green = color.green >> 2;
        buf->blue = color.blue >> 3;
    }
    else if(cf == LTD_COLOR_FORMAT_RGB888) {
        data[2] = color.red;
        data[1] = color.green;
        data[0] = color.blue;
    }
    else if(cf == LTD_COLOR_FORMAT_XRGB8888) {
        data[2] = color.red;
        data[1] = color.green;
        data[0] = color.blue;
        data[3] = 0xFF;
    }
    else if(cf == LTD_COLOR_FORMAT_ARGB8888) {
        ltd_color32_t * buf = (ltd_color32_t *)data;
        buf->red = color.red;
        buf->green = color.green;
        buf->blue = color.blue;
        buf->alpha = opa;
    }
    ltd_obj_invalidate(obj);
}

void ltd_canvas_set_palette(ltd_obj_t * obj, uint8_t id, ltd_color32_t c)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_canvas_t * canvas = (ltd_canvas_t *)obj;

    ltd_image_dsc_t dsc;
    ltd_draw_buf_to_image(canvas->draw_buf, &dsc);

    ltd_image_buf_set_palette(&dsc, id, c);
    ltd_obj_invalidate(obj);
}

/*=====================
 * Getter functions
 *====================*/

ltd_draw_buf_t * ltd_canvas_get_draw_buf(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_canvas_t * canvas = (ltd_canvas_t *)obj;
    return canvas->draw_buf;
}

ltd_color32_t ltd_canvas_get_px(ltd_obj_t * obj, int32_t x, int32_t y)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_color32_t ret = { 0 };
    ltd_canvas_t * canvas = (ltd_canvas_t *)obj;
    if(canvas->draw_buf == NULL) return ret;

    ltd_image_header_t * header = &canvas->draw_buf->header;
    const uint8_t * px = ltd_draw_buf_goto_xy(canvas->draw_buf, x, y);

    switch(header->cf) {
        case LTD_COLOR_FORMAT_ARGB8888:
            ret = *(ltd_color32_t *)px;
            break;
        case LTD_COLOR_FORMAT_RGB888:
        case LTD_COLOR_FORMAT_XRGB8888:
            ret.red = px[2];
            ret.green = px[1];
            ret.blue = px[0];
            ret.alpha = 0xFF;
            break;
        case LTD_COLOR_FORMAT_RGB565: {
                ltd_color16_t * c16 = (ltd_color16_t *) px;
                ret.red = (c16[x].red * 2106) >> 8;  /*To make it rounded*/
                ret.green = (c16[x].green * 1037) >> 8;
                ret.blue = (c16[x].blue * 2106) >> 8;
                ret.alpha = 0xFF;
                break;
            }
        case LTD_COLOR_FORMAT_A8: {
                ltd_color_t alpha_color = ltd_obj_get_style_image_recolor(obj, LTD_PART_MAIN);
                ret.red = alpha_color.red;
                ret.green = alpha_color.green;
                ret.blue = alpha_color.blue;
                ret.alpha = px[0];
                break;
            }
        default:
            memset(&ret, 0, sizeof(ltd_color32_t));
            break;
    }

    return ret;
}

ltd_image_dsc_t * ltd_canvas_get_image(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_canvas_t * canvas = (ltd_canvas_t *)obj;
    return (ltd_image_dsc_t *)canvas->draw_buf;
}

const void * ltd_canvas_get_buf(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_canvas_t * canvas = (ltd_canvas_t *)obj;
    if(canvas->draw_buf)
        return canvas->draw_buf->unaligned_data;

    return NULL;
}

/*=====================
 * Other functions
 *====================*/

void ltd_canvas_copy_buf(ltd_obj_t * obj, const ltd_area_t * canvas_area, ltd_draw_buf_t * dest_buf,
                        const ltd_area_t * dest_area)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(canvas_area && dest_buf);

    ltd_canvas_t * canvas = (ltd_canvas_t *)obj;
    if(canvas->draw_buf == NULL) return;

    assert(canvas->draw_buf->header.cf != dest_buf->header.cf);

    ltd_draw_buf_copy(canvas->draw_buf, canvas_area, dest_buf, dest_area);
}

void ltd_canvas_fill_bg(ltd_obj_t * obj, ltd_color_t color, ltd_opa_t opa)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_canvas_t * canvas = (ltd_canvas_t *)obj;
    ltd_draw_buf_t * draw_buf = canvas->draw_buf;
    if(draw_buf == NULL) return;

    ltd_image_header_t * header = &draw_buf->header;
    uint32_t x;
    uint32_t y;

    uint32_t stride = header->stride;
    uint8_t * data = draw_buf->data;
    if(header->cf == LTD_COLOR_FORMAT_RGB565) {
        uint16_t c16 = ltd_color_to_u16(color);
        for(y = 0; y < header->h; y++) {
            uint16_t * buf16 = (uint16_t *)(data + y * stride);
            for(x = 0; x < header->w; x++) {
                buf16[x] = c16;
            }
        }
    }
    else if(header->cf == LTD_COLOR_FORMAT_XRGB8888 || header->cf == LTD_COLOR_FORMAT_ARGB8888) {
        uint32_t c32 = ltd_color_to_u32(color);
        if(header->cf == LTD_COLOR_FORMAT_ARGB8888) {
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
    else if(header->cf == LTD_COLOR_FORMAT_RGB888) {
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
                ltd_canvas_set_px(obj, x, y, color, opa);
            }
        }
    }

    ltd_obj_invalidate(obj);
}

void ltd_canvas_init_layer(ltd_obj_t * obj, ltd_layer_t * layer)
{
    assert(obj);
    assert(layer);
    ltd_canvas_t * canvas = (ltd_canvas_t *)obj;
    if(canvas->draw_buf == NULL) return;

    ltd_image_header_t * header = &canvas->draw_buf->header;
    ltd_area_t canvas_area = {0, 0, header->w - 1,  header->h - 1};
    memset(layer, 0, sizeof(*layer));

    layer->draw_buf = canvas->draw_buf;
    layer->color_format = header->cf;
    layer->buf_area = canvas_area;
    layer->_clip_area = canvas_area;
}

void ltd_canvas_finish_layer(ltd_obj_t * canvas, ltd_layer_t * layer)
{
    while(layer->draw_task_head) {
        ltd_draw_dispatch_wait_for_request();
        ltd_draw_dispatch_layer(ltd_obj_get_display(canvas), layer);
    }
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_canvas_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
}

static void ltd_canvas_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_canvas_t * canvas = (ltd_canvas_t *)obj;
    if(canvas->draw_buf == NULL) return;

    ltd_image_cache_drop(&canvas->draw_buf);
}

#endif /*CONFIG_USE_CANVAS*/