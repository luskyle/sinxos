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

#include "sinxos/gui/controls/sinxos-barcode.h"
#include "sinxos/gui/core/font/code128.h"
#include "sinxos/gui/controls/sinxos-image-private.h"

#ifdef CONFIG_USE_BARCODE

#define MY_CLASS &sinxos_barcode_class


static void sinxos_barcode_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_barcode_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static bool sinxos_barcode_change_buf_size(sinxos_obj_t * obj, int32_t w, int32_t h);


const sinxos_obj_class_t sinxos_barcode_class = {
    .constructor_cb = sinxos_barcode_constructor,
    .destructor_cb = sinxos_barcode_destructor,
    .width_def = SINXOS_SIZE_CONTENT,
    .instance_size = sizeof(sinxos_barcode_t),
    .base_class = &sinxos_canvas_class,
    .name = "barcode",
};


sinxos_obj_t * sinxos_barcode_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

void sinxos_barcode_set_dark_color(sinxos_obj_t * obj, sinxos_color_t color)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_barcode_t * barcode = (sinxos_barcode_t *)obj;
    barcode->dark_color = color;
}

void sinxos_barcode_set_light_color(sinxos_obj_t * obj, sinxos_color_t color)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_barcode_t * barcode = (sinxos_barcode_t *)obj;
    barcode->light_color = color;
}

void sinxos_barcode_set_scale(sinxos_obj_t * obj, uint16_t scale)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    if(scale == 0) {
        scale = 1;
    }

    sinxos_barcode_t * barcode = (sinxos_barcode_t *)obj;
    barcode->scale = scale;
}

void sinxos_barcode_set_direction(sinxos_obj_t * obj, sinxos_dir_t direction)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_barcode_t * barcode = (sinxos_barcode_t *)obj;
    barcode->direction = direction;
}

bool sinxos_barcode_update(sinxos_obj_t * obj, const char * data)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(data);

    bool res = false;
    sinxos_barcode_t * barcode = (sinxos_barcode_t *)obj;

    if(data == NULL || strlen(data) == 0) {
        SINXOS_LOG_WARN("data is empty");
        return false;
    }

    size_t len = code128_estimate_len(data);
    SINXOS_LOG_INFO("data: %s, len = %zu", data, len);

    char * out_buf = malloc(len);
    assert(out_buf);
    if(!out_buf) {
        SINXOS_LOG_ERROR("malloc failed for out_buf");
        return false;
    }

    int32_t barcode_w = code128_encode_gs1(data, out_buf, len);
    SINXOS_LOG_INFO("barcode width = %d", (int)barcode_w);

    assert(barcode->scale > 0);
    uint16_t scale = barcode->scale;

    int32_t buf_w = (barcode->direction == SINXOS_DIR_HOR) ? barcode_w * scale : 1;
    int32_t buf_h = (barcode->direction == SINXOS_DIR_VER) ? barcode_w * scale : 1;

    if(!sinxos_barcode_change_buf_size(obj, buf_w, buf_h)) {
        goto failed;
    }

    sinxos_canvas_set_palette(obj, 0, sinxos_color_to_32(barcode->dark_color, 0xff));
    sinxos_canvas_set_palette(obj, 1, sinxos_color_to_32(barcode->light_color, 0xff));

    for(int32_t x = 0; x < barcode_w; x++) {
        sinxos_color_t color;
        color = sinxos_get_color_from_hex(out_buf[x] ? 0 : 1);
        for(uint16_t i = 0; i < scale; i++) {
            if(barcode->direction == SINXOS_DIR_HOR) {
                sinxos_canvas_set_px(obj, x * scale + i, 0, color, SINXOS_OPA_COVER);
            }
            else {
                sinxos_canvas_set_px(obj, 0, x * scale + i, color, SINXOS_OPA_COVER);
            }
        }
    }

    res = true;

failed:
    free(out_buf);
    return res;
}

sinxos_color_t sinxos_barcode_get_dark_color(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_barcode_t * barcode = (sinxos_barcode_t *)obj;
    return barcode->dark_color;
}

sinxos_color_t sinxos_barcode_get_light_color(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_barcode_t * barcode = (sinxos_barcode_t *)obj;
    return barcode->light_color;
}

uint16_t sinxos_barcode_get_scale(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_barcode_t * barcode = (sinxos_barcode_t *)obj;
    return barcode->scale;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_barcode_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_barcode_t * barcode = (sinxos_barcode_t *)obj;
    barcode->dark_color = sinxos_color_black();
    barcode->light_color = sinxos_color_white();
    barcode->scale = 1;
    barcode->direction = SINXOS_DIR_HOR;
    sinxos_image_set_align(obj, SINXOS_IMAGE_ALIGN_TILE);
}

static void sinxos_barcode_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_draw_buf_t * draw_buf = sinxos_canvas_get_draw_buf(obj);
    if(draw_buf == NULL) return;
    sinxos_image_cache_drop(draw_buf);

    /*@fixme destroy buffer in cache free_cb.*/
    sinxos_draw_buf_destroy(draw_buf);
}

static bool sinxos_barcode_change_buf_size(sinxos_obj_t * obj, int32_t w, int32_t h)
{
    assert(obj);
    assert(w > 0);

    sinxos_draw_buf_t * old_buf = sinxos_canvas_get_draw_buf(obj);
    sinxos_draw_buf_t * new_buf = sinxos_draw_buf_create(w, h, SINXOS_COLOR_FORMAT_I1, CONFIG_STRIDE_AUTO);
    if(new_buf == NULL) {
        SINXOS_LOG_ERROR("malloc failed for canvas buffer");
        return false;
    }

    sinxos_canvas_set_draw_buf(obj, new_buf);
    SINXOS_LOG_INFO("set canvas buffer: %p, width = %d", new_buf, (int)w);

    if(old_buf != NULL) sinxos_draw_buf_destroy(old_buf);
    return true;
}

#endif /*SINXOS_USE_BARCODE*/
