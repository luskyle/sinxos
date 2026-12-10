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

#include "sinxos/gui/core/draw/sinxos-draw.h"

#ifdef CONFIG_USE_SW

#include "sinxos/string.h"
#include "sinxos/gui/core/sinxos-gui-refresh.h"
#include "sinxos/gui/core/draw/sw/sinxos-draw-sw.h"
#include "sinxos/gui/core/sinxos-display-private.h"
#include "sinxos/gui/sinxos-gui-global.h"

#define DRAW_UNIT_ID_SW     1

#define SINXOS_DRAW_SW_RGB565_SWAP(...) false

#define SINXOS_DRAW_SW_ROTATE90_ARGB8888(...) false

#define SINXOS_DRAW_SW_ROTATE180_ARGB8888(...) false

#define SINXOS_DRAW_SW_ROTATE270_ARGB8888(...) false

#define SINXOS_DRAW_SW_ROTATE90_RGB888(...) false

#define SINXOS_DRAW_SW_ROTATE180_RGB888(...) false

#define SINXOS_DRAW_SW_ROTATE270_RGB888(...) false

#define SINXOS_DRAW_SW_ROTATE90_RGB565(...) false

#define SINXOS_DRAW_SW_ROTATE180_RGB565(...) false

#define SINXOS_DRAW_SW_ROTATE270_RGB565(...) false

static void execute_drawing(sinxos_draw_sw_unit_t * u);

static int32_t dispatch(sinxos_draw_unit_t * draw_unit, sinxos_layer_t * layer);

static int32_t evaluate(sinxos_draw_unit_t * draw_unit, sinxos_draw_task_t * task);

static void rotate90_argb8888(const uint32_t * src, uint32_t * dst, int32_t srcWidth, int32_t srcHeight, int32_t srcStride, int32_t dstStride);

static void rotate180_argb8888(const uint32_t * src, uint32_t * dst, int32_t width, int32_t height, int32_t src_stride, int32_t dest_stride);

static void rotate270_argb8888(const uint32_t * src, uint32_t * dst, int32_t srcWidth, int32_t srcHeight, int32_t srcStride, int32_t dstStride);

static void rotate90_rgb888(const uint8_t * src, uint8_t * dst, int32_t srcWidth, int32_t srcHeight, int32_t srcStride, int32_t dstStride);

static void rotate180_rgb888(const uint8_t * src, uint8_t * dst, int32_t width, int32_t height, int32_t src_stride, int32_t dest_stride);

static void rotate270_rgb888(const uint8_t * src, uint8_t * dst, int32_t width, int32_t height, int32_t srcStride, int32_t dstStride);

static void rotate90_rgb565(const uint16_t * src, uint16_t * dst, int32_t srcWidth, int32_t srcHeight, int32_t srcStride, int32_t dstStride);

static void rotate180_rgb565(const uint16_t * src, uint16_t * dst, int32_t width, int32_t height, int32_t src_stride, int32_t dest_stride);

static void rotate270_rgb565(const uint16_t * src, uint16_t * dst, int32_t srcWidth, int32_t srcHeight, int32_t srcStride, int32_t dstStride);

#define _draw_info SINXOS_GLOBAL_DEFAULT()->draw_info

void sinxos_draw_sw_init(void)
{

#ifdef CONFIG_SW_COMPLEX
    sinxos_draw_sw_mask_init();
#endif

    uint32_t i;
    for(i = 0; i < CONFIG_SW_DRAW_UNIT_CNT; i++) {
        sinxos_draw_sw_unit_t * draw_sw_unit = sinxos_draw_create_unit(sizeof(sinxos_draw_sw_unit_t));
        draw_sw_unit->base_unit.dispatch_cb = dispatch;
        draw_sw_unit->base_unit.evaluate_cb = evaluate;
        draw_sw_unit->idx = i;
        draw_sw_unit->base_unit.delete_cb = NULL;
    }
}

void sinxos_draw_sw_deinit(void)
{
#ifdef CONFIG_SW_COMPLEX
    sinxos_draw_sw_mask_deinit();
#endif
}

void sinxos_draw_sw_rgb565_swap(void * buf, uint32_t buf_size_px)
{
    if(SINXOS_DRAW_SW_RGB565_SWAP(buf, buf_size_px) == true) return;

    uint32_t u32_cnt = buf_size_px / 2;
    uint16_t * buf16 = buf;
    uint32_t * buf32 = buf;

    while(u32_cnt >= 8) {
        buf32[0] = ((buf32[0] & 0xff00ff00) >> 8) | ((buf32[0] & 0x00ff00ff) << 8);
        buf32[1] = ((buf32[1] & 0xff00ff00) >> 8) | ((buf32[1] & 0x00ff00ff) << 8);
        buf32[2] = ((buf32[2] & 0xff00ff00) >> 8) | ((buf32[2] & 0x00ff00ff) << 8);
        buf32[3] = ((buf32[3] & 0xff00ff00) >> 8) | ((buf32[3] & 0x00ff00ff) << 8);
        buf32[4] = ((buf32[4] & 0xff00ff00) >> 8) | ((buf32[4] & 0x00ff00ff) << 8);
        buf32[5] = ((buf32[5] & 0xff00ff00) >> 8) | ((buf32[5] & 0x00ff00ff) << 8);
        buf32[6] = ((buf32[6] & 0xff00ff00) >> 8) | ((buf32[6] & 0x00ff00ff) << 8);
        buf32[7] = ((buf32[7] & 0xff00ff00) >> 8) | ((buf32[7] & 0x00ff00ff) << 8);
        buf32 += 8;
        u32_cnt -= 8;
    }

    while(u32_cnt) {
        *buf32 = ((*buf32 & 0xff00ff00) >> 8) | ((*buf32 & 0x00ff00ff) << 8);
        buf32++;
        u32_cnt--;
    }

    if(buf_size_px & 0x1) {
        uint32_t e = buf_size_px - 1;
        buf16[e] = ((buf16[e] & 0xff00) >> 8) | ((buf16[e] & 0x00ff) << 8);
    }

}

void sinxos_draw_sw_rotate(const void * src, void * dest, int32_t src_width, int32_t src_height, int32_t src_sride,
                       int32_t dest_stride, sinxos_display_rotation_t rotation, sinxos_color_format_t color_format)
{
    uint32_t px_bpp = sinxos_color_format_get_bpp(color_format);
    if(rotation == SINXOS_DISPLAY_ROTATION_90) {
        if(px_bpp == 16) rotate90_rgb565(src, dest, src_width, src_height, src_sride, dest_stride);
        if(px_bpp == 24) rotate90_rgb888(src, dest, src_width, src_height, src_sride, dest_stride);
        if(px_bpp == 32) rotate90_argb8888(src, dest, src_width, src_height, src_sride, dest_stride);
    }
    else if(rotation == SINXOS_DISPLAY_ROTATION_180) {
        if(px_bpp == 16) rotate180_rgb565(src, dest, src_width, src_height, src_sride, dest_stride);
        if(px_bpp == 24) rotate180_rgb888(src, dest, src_width, src_height, src_sride, dest_stride);
        if(px_bpp == 32) rotate180_argb8888(src, dest, src_width, src_height, src_sride, dest_stride);
    }
    else if(rotation == SINXOS_DISPLAY_ROTATION_270) {
        if(px_bpp == 16) rotate270_rgb565(src, dest, src_width, src_height, src_sride, dest_stride);
        if(px_bpp == 24) rotate270_rgb888(src, dest, src_width, src_height, src_sride, dest_stride);
        if(px_bpp == 32) rotate270_argb8888(src, dest, src_width, src_height, src_sride, dest_stride);
    }
}

/**********************
 *   STATIC FUNCTIONS
 **********************/
static inline void execute_drawing_unit(sinxos_draw_sw_unit_t * u)
{
    execute_drawing(u);

    u->task_act->state = SINXOS_DRAW_TASK_STATE_READY;
    u->task_act = NULL;

    /*The draw unit is free now. Request a new dispatching as it can get a new task*/
    sinxos_draw_dispatch_request();
}

static int32_t evaluate(sinxos_draw_unit_t * draw_unit, sinxos_draw_task_t * task)
{
    switch(task->type) {
        case SINXOS_DRAW_TASK_TYPE_IMAGE:
        case SINXOS_DRAW_TASK_TYPE_LAYER: {
                sinxos_draw_image_dsc_t * draw_dsc = task->draw_dsc;

                /* not support skew */
                if(draw_dsc->skew_x != 0 || draw_dsc->skew_y != 0) {
                    return 0;
                }
            }
            break;
        default:
            break;
    }

    if(task->preference_score >= 100) {
        task->preference_score = 100;
        task->preferred_draw_unit_id = DRAW_UNIT_ID_SW;
    }

    return 0;
}

static int32_t dispatch(sinxos_draw_unit_t * draw_unit, sinxos_layer_t * layer)
{
    ;
    sinxos_draw_sw_unit_t * draw_sw_unit = (sinxos_draw_sw_unit_t *) draw_unit;

    /*Return immediately if it's busy with draw task*/
    if(draw_sw_unit->task_act) {
        ;
        return 0;
    }

    sinxos_draw_task_t * t = NULL;
    t = sinxos_draw_get_next_available_task(layer, NULL, DRAW_UNIT_ID_SW);
    if(t == NULL) {
        ;
        return -1;
    }

    void * buf = sinxos_draw_layer_alloc_buf(layer);
    if(buf == NULL) {
        ;
        return -1;
    }

    t->state = SINXOS_DRAW_TASK_STATE_IN_PROGRESS;
    draw_sw_unit->base_unit.target_layer = layer;
    draw_sw_unit->base_unit.clip_area = &t->clip_area;
    draw_sw_unit->task_act = t;

    execute_drawing_unit(draw_sw_unit);
    ;
    return 1;
}

static void execute_drawing(sinxos_draw_sw_unit_t * u)
{
    ;
    /*Render the draw task*/
    sinxos_draw_task_t * t = u->task_act;
    switch(t->type) {
        case SINXOS_DRAW_TASK_TYPE_FILL:
            sinxos_draw_sw_fill((sinxos_draw_unit_t *)u, t->draw_dsc, &t->area);
            break;
        case SINXOS_DRAW_TASK_TYPE_BORDER:
            sinxos_draw_sw_border((sinxos_draw_unit_t *)u, t->draw_dsc, &t->area);
            break;
        case SINXOS_DRAW_TASK_TYPE_BOX_SHADOW:
            sinxos_draw_sw_box_shadow((sinxos_draw_unit_t *)u, t->draw_dsc, &t->area);
            break;
        case SINXOS_DRAW_TASK_TYPE_LABEL:
            sinxos_draw_sw_label((sinxos_draw_unit_t *)u, t->draw_dsc, &t->area);
            break;
        case SINXOS_DRAW_TASK_TYPE_IMAGE:
            sinxos_draw_sw_image((sinxos_draw_unit_t *)u, t->draw_dsc, &t->area);
            break;
        case SINXOS_DRAW_TASK_TYPE_ARC:
            sinxos_draw_sw_arc((sinxos_draw_unit_t *)u, t->draw_dsc, &t->area);
            break;
        case SINXOS_DRAW_TASK_TYPE_LINE:
            sinxos_draw_sw_line((sinxos_draw_unit_t *)u, t->draw_dsc);
            break;
        case SINXOS_DRAW_TASK_TYPE_TRIANGLE:
            sinxos_draw_sw_triangle((sinxos_draw_unit_t *)u, t->draw_dsc);
            break;
        case SINXOS_DRAW_TASK_TYPE_LAYER:
            sinxos_draw_sw_layer((sinxos_draw_unit_t *)u, t->draw_dsc, &t->area);
            break;
        case SINXOS_DRAW_TASK_TYPE_MASK_RECTANGLE:
            sinxos_draw_sw_mask_rect((sinxos_draw_unit_t *)u, t->draw_dsc, &t->area);
            break;
        default:
            break;
    }
}

static void rotate90_argb8888(const uint32_t * src, uint32_t * dst, int32_t srcWidth, int32_t srcHeight,
                              int32_t srcStride,
                              int32_t dstStride)
{
    if(true == SINXOS_DRAW_SW_ROTATE90_ARGB8888(src, dst, srcWidth, srcHeight, srcStride, dstStride)) {
        return ;
    }

    srcStride /= sizeof(uint32_t);
    dstStride /= sizeof(uint32_t);

    for(int32_t x = 0; x < srcWidth; ++x) {
        int32_t dstIndex = x * dstStride;
        int32_t srcIndex = x;
        for(int32_t y = 0; y < srcHeight; ++y) {
            dst[dstIndex + (srcHeight - y - 1)] = src[srcIndex];
            srcIndex += srcStride;
        }
    }
}

static void rotate180_argb8888(const uint32_t * src, uint32_t * dst, int32_t width, int32_t height, int32_t src_stride,
                               int32_t dest_stride)
{
    if(true == SINXOS_DRAW_SW_ROTATE180_ARGB8888(src, dst, srcWidth, srcHeight, srcStride, dstStride)) {
        return ;
    }

    src_stride /= sizeof(uint32_t);
    dest_stride /= sizeof(uint32_t);

    for(int32_t y = 0; y < height; ++y) {
        int32_t dstIndex = (height - y - 1) * src_stride;
        int32_t srcIndex = y * src_stride;
        for(int32_t x = 0; x < width; ++x) {
            dst[dstIndex + width - x - 1] = src[srcIndex + x];
        }
    }
}

static void rotate270_argb8888(const uint32_t * src, uint32_t * dst, int32_t srcWidth, int32_t srcHeight,
                               int32_t srcStride,
                               int32_t dstStride)
{
    if(true == SINXOS_DRAW_SW_ROTATE270_ARGB8888(src, dst, srcWidth, srcHeight, srcStride, dstStride)) {
        return ;
    }

    srcStride /= sizeof(uint32_t);
    dstStride /= sizeof(uint32_t);

    for(int32_t x = 0; x < srcWidth; ++x) {
        int32_t dstIndex = (srcWidth - x - 1);
        int32_t srcIndex = x;
        for(int32_t y = 0; y < srcHeight; ++y) {
            dst[dstIndex * dstStride + y] = src[srcIndex];
            srcIndex += srcStride;
        }
    }
}

static void rotate90_rgb888(const uint8_t * src, uint8_t * dst, int32_t srcWidth, int32_t srcHeight, int32_t srcStride,
                            int32_t dstStride)
{
    if(true == SINXOS_DRAW_SW_ROTATE90_RGB888(src, dst, srcWidth, srcHeight, srcStride, dstStride)) {
        return ;
    }

    for(int32_t x = 0; x < srcWidth; ++x) {
        for(int32_t y = 0; y < srcHeight; ++y) {
            int32_t srcIndex = y * srcStride + x * 3;
            int32_t dstIndex = (srcWidth - x - 1) * dstStride + y * 3;
            dst[dstIndex] = src[srcIndex];       /*Red*/
            dst[dstIndex + 1] = src[srcIndex + 1]; /*Green*/
            dst[dstIndex + 2] = src[srcIndex + 2]; /*Blue*/
        }
    }
}

static void rotate180_rgb888(const uint8_t * src, uint8_t * dst, int32_t width, int32_t height, int32_t src_stride,
                             int32_t dest_stride)
{
    if(true == SINXOS_DRAW_SW_ROTATE180_RGB888(src, dst, srcWidth, srcHeight, srcStride, dstStride)) {
        return ;
    }

    for(int32_t y = 0; y < height; ++y) {
        for(int32_t x = 0; x < width; ++x) {
            int32_t srcIndex = y * src_stride + x * 3;
            int32_t dstIndex = (height - y - 1) * dest_stride + (width - x - 1) * 3;
            dst[dstIndex] = src[srcIndex];
            dst[dstIndex + 1] = src[srcIndex + 1];
            dst[dstIndex + 2] = src[srcIndex + 2];
        }
    }
}

static void rotate270_rgb888(const uint8_t * src, uint8_t * dst, int32_t width, int32_t height, int32_t srcStride,
                             int32_t dstStride)
{
    if(true == SINXOS_DRAW_SW_ROTATE270_RGB888(src, dst, srcWidth, srcHeight, srcStride, dstStride)) {
        return ;
    }

    for(int32_t x = 0; x < width; ++x) {
        for(int32_t y = 0; y < height; ++y) {
            int32_t srcIndex = y * srcStride + x * 3;
            int32_t dstIndex = x * dstStride + (height - y - 1) * 3;
            dst[dstIndex] = src[srcIndex];       /*Red*/
            dst[dstIndex + 1] = src[srcIndex + 1]; /*Green*/
            dst[dstIndex + 2] = src[srcIndex + 2]; /*Blue*/
        }
    }
}

static void rotate90_rgb565(const uint16_t * src, uint16_t * dst, int32_t srcWidth, int32_t srcHeight,
                            int32_t srcStride,
                            int32_t dstStride)
{
    if(true == SINXOS_DRAW_SW_ROTATE90_RGB565(src, dst, srcWidth, srcHeight, srcStride, dstStride)) {
        return ;
    }

    srcStride /= sizeof(uint16_t);
    dstStride /= sizeof(uint16_t);

    for(int32_t x = 0; x < srcWidth; ++x) {
        int32_t dstIndex = x * dstStride;
        int32_t srcIndex = x;
        for(int32_t y = 0; y < srcHeight; ++y) {
            dst[dstIndex + (srcHeight - y - 1)] = src[srcIndex];
            srcIndex += srcStride;
        }
    }
}

static void rotate180_rgb565(const uint16_t * src, uint16_t * dst, int32_t width, int32_t height, int32_t src_stride,
                             int32_t dest_stride)
{
    if(true == SINXOS_DRAW_SW_ROTATE180_RGB565(src, dst, srcWidth, srcHeight, srcStride, dstStride)) {
        return ;
    }

    src_stride /= sizeof(uint16_t);
    dest_stride /= sizeof(uint16_t);

    for(int32_t y = 0; y < height; ++y) {
        int32_t dstIndex = (height - y - 1) * dest_stride;
        int32_t srcIndex = y * src_stride;
        for(int32_t x = 0; x < width; ++x) {
            dst[dstIndex + width - x - 1] = src[srcIndex + x];
        }
    }
}

static void rotate270_rgb565(const uint16_t * src, uint16_t * dst, int32_t srcWidth, int32_t srcHeight,
                             int32_t srcStride,
                             int32_t dstStride)
{
    if(true == SINXOS_DRAW_SW_ROTATE270_RGB565(src, dst, srcWidth, srcHeight, srcStride, dstStride)) {
        return ;
    }

    srcStride /= sizeof(uint16_t);
    dstStride /= sizeof(uint16_t);

    for(int32_t x = 0; x < srcWidth; ++x) {
        int32_t dstIndex = (srcWidth - x - 1);
        int32_t srcIndex = x;
        for(int32_t y = 0; y < srcHeight; ++y) {
            dst[dstIndex * dstStride + y] = src[srcIndex];
            srcIndex += srcStride;
        }
    }
}

#endif /*CONFIG_USE_SW*/
