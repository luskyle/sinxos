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

#include "sinxos/gui/controls/ltd-barcode.h"
#include "sinxos/gui/core/font/code128.h"
#include "sinxos/gui/controls/ltd-image-private.h"

#ifdef CONFIG_USE_BARCODE

#define MY_CLASS &ltd_barcode_class


static void ltd_barcode_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_barcode_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static bool ltd_barcode_change_buf_size(ltd_obj_t * obj, int32_t w, int32_t h);


const ltd_obj_class_t ltd_barcode_class = {
    .constructor_cb = ltd_barcode_constructor,
    .destructor_cb = ltd_barcode_destructor,
    .width_def = LTD_SIZE_CONTENT,
    .instance_size = sizeof(ltd_barcode_t),
    .base_class = &ltd_canvas_class,
    .name = "barcode",
};


ltd_obj_t * ltd_barcode_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

void ltd_barcode_set_dark_color(ltd_obj_t * obj, ltd_color_t color)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_barcode_t * barcode = (ltd_barcode_t *)obj;
    barcode->dark_color = color;
}

void ltd_barcode_set_light_color(ltd_obj_t * obj, ltd_color_t color)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_barcode_t * barcode = (ltd_barcode_t *)obj;
    barcode->light_color = color;
}

void ltd_barcode_set_scale(ltd_obj_t * obj, uint16_t scale)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    if(scale == 0) {
        scale = 1;
    }

    ltd_barcode_t * barcode = (ltd_barcode_t *)obj;
    barcode->scale = scale;
}

void ltd_barcode_set_direction(ltd_obj_t * obj, ltd_dir_t direction)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_barcode_t * barcode = (ltd_barcode_t *)obj;
    barcode->direction = direction;
}

bool ltd_barcode_update(ltd_obj_t * obj, const char * data)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(data);

    bool res = false;
    ltd_barcode_t * barcode = (ltd_barcode_t *)obj;

    if(data == NULL || strlen(data) == 0) {
        LTD_LOG_WARN("data is empty");
        return false;
    }

    size_t len = code128_estimate_len(data);
    LTD_LOG_INFO("data: %s, len = %zu", data, len);

    char * out_buf = malloc(len);
    assert(out_buf);
    if(!out_buf) {
        LTD_LOG_ERROR("malloc failed for out_buf");
        return false;
    }

    int32_t barcode_w = code128_encode_gs1(data, out_buf, len);
    LTD_LOG_INFO("barcode width = %d", (int)barcode_w);

    assert(barcode->scale > 0);
    uint16_t scale = barcode->scale;

    int32_t buf_w = (barcode->direction == LTD_DIR_HOR) ? barcode_w * scale : 1;
    int32_t buf_h = (barcode->direction == LTD_DIR_VER) ? barcode_w * scale : 1;

    if(!ltd_barcode_change_buf_size(obj, buf_w, buf_h)) {
        goto failed;
    }

    ltd_canvas_set_palette(obj, 0, ltd_color_to_32(barcode->dark_color, 0xff));
    ltd_canvas_set_palette(obj, 1, ltd_color_to_32(barcode->light_color, 0xff));

    for(int32_t x = 0; x < barcode_w; x++) {
        ltd_color_t color;
        color = ltd_get_color_from_hex(out_buf[x] ? 0 : 1);
        for(uint16_t i = 0; i < scale; i++) {
            if(barcode->direction == LTD_DIR_HOR) {
                ltd_canvas_set_px(obj, x * scale + i, 0, color, LTD_OPA_COVER);
            }
            else {
                ltd_canvas_set_px(obj, 0, x * scale + i, color, LTD_OPA_COVER);
            }
        }
    }

    res = true;

failed:
    free(out_buf);
    return res;
}

ltd_color_t ltd_barcode_get_dark_color(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_barcode_t * barcode = (ltd_barcode_t *)obj;
    return barcode->dark_color;
}

ltd_color_t ltd_barcode_get_light_color(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_barcode_t * barcode = (ltd_barcode_t *)obj;
    return barcode->light_color;
}

uint16_t ltd_barcode_get_scale(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_barcode_t * barcode = (ltd_barcode_t *)obj;
    return barcode->scale;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_barcode_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_barcode_t * barcode = (ltd_barcode_t *)obj;
    barcode->dark_color = ltd_color_black();
    barcode->light_color = ltd_color_white();
    barcode->scale = 1;
    barcode->direction = LTD_DIR_HOR;
    ltd_image_set_align(obj, LTD_IMAGE_ALIGN_TILE);
}

static void ltd_barcode_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_draw_buf_t * draw_buf = ltd_canvas_get_draw_buf(obj);
    if(draw_buf == NULL) return;
    ltd_image_cache_drop(draw_buf);

    /*@fixme destroy buffer in cache free_cb.*/
    ltd_draw_buf_destroy(draw_buf);
}

static bool ltd_barcode_change_buf_size(ltd_obj_t * obj, int32_t w, int32_t h)
{
    assert(obj);
    assert(w > 0);

    ltd_draw_buf_t * old_buf = ltd_canvas_get_draw_buf(obj);
    ltd_draw_buf_t * new_buf = ltd_draw_buf_create(w, h, LTD_COLOR_FORMAT_I1, CONFIG_STRIDE_AUTO);
    if(new_buf == NULL) {
        LTD_LOG_ERROR("malloc failed for canvas buffer");
        return false;
    }

    ltd_canvas_set_draw_buf(obj, new_buf);
    LTD_LOG_INFO("set canvas buffer: %p, width = %d", new_buf, (int)w);

    if(old_buf != NULL) ltd_draw_buf_destroy(old_buf);
    return true;
}

#endif /*LTD_USE_BARCODE*/
