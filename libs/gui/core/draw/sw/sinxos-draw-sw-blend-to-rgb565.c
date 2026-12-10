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

#include "sinxos/gui/core/draw/sw/sinxos-draw-sw-blend.h"

#ifdef CONFIG_USE_SW

#include "sinxos/math/math.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/sinxos-display.h"
#include "sinxos/gui/core/sinxos-gui-refresh.h"
#include "sinxos/gui/core/misc/sinxos-color.h"


#ifdef CONFIG_USE_OPENCL
#include "sinxos/gui/core/libs/opencl/sinxos-opencl.h"
#endif


static void rgb565_image_blend(_sinxos_draw_sw_blend_image_dsc_t * dsc);

static void rgb888_image_blend(_sinxos_draw_sw_blend_image_dsc_t * dsc, const uint8_t src_px_size);

static void argb8888_image_blend(_sinxos_draw_sw_blend_image_dsc_t * dsc);

static inline uint16_t sinxos_color_24_16_mix(const uint8_t * c1, uint16_t c2, uint8_t mix);

static inline void * drawbuf_next_row(const void * buf, uint32_t stride);


#define SINXOS_DRAW_SW_COLOR_BLEND_TO_RGB565(...)                           false

#define SINXOS_DRAW_SW_COLOR_BLEND_TO_RGB565_WITH_OPA(...)                  false

#define SINXOS_DRAW_SW_COLOR_BLEND_TO_RGB565_WITH_MASK(...)                 false

#define SINXOS_DRAW_SW_COLOR_BLEND_TO_RGB565_MIX_MASK_OPA(...)              false

#define SINXOS_DRAW_SW_RGB565_BLEND_NORMAL_TO_RGB565(...)                   false

#define SINXOS_DRAW_SW_RGB565_BLEND_NORMAL_TO_RGB565_WITH_OPA(...)          false

#define SINXOS_DRAW_SW_RGB565_BLEND_NORMAL_TO_RGB565_WITH_MASK(...)         false

#define SINXOS_DRAW_SW_RGB565_BLEND_NORMAL_TO_RGB565_MIX_MASK_OPA(...)      false

#define SINXOS_DRAW_SW_RGB888_BLEND_NORMAL_TO_RGB565(...)                   false

#define SINXOS_DRAW_SW_RGB888_BLEND_NORMAL_TO_RGB565_WITH_OPA(...)          false

#define SINXOS_DRAW_SW_RGB888_BLEND_NORMAL_TO_RGB565_WITH_MASK(...)         false

#define SINXOS_DRAW_SW_RGB888_BLEND_NORMAL_TO_RGB565_MIX_MASK_OPA(...)      false

#define SINXOS_DRAW_SW_ARGB8888_BLEND_NORMAL_TO_RGB565(...)                 false

#define SINXOS_DRAW_SW_ARGB8888_BLEND_NORMAL_TO_RGB565_WITH_OPA(...)        false

#define SINXOS_DRAW_SW_ARGB8888_BLEND_NORMAL_TO_RGB565_WITH_MASK(...)       false

#define SINXOS_DRAW_SW_ARGB8888_BLEND_NORMAL_TO_RGB565_MIX_MASK_OPA(...)    false

#ifdef CONFIG_USE_OPENCL 

/**
 * Fill an area with a color.
 * Supports normal fill, fill with opacity, fill with mask, and fill with mask and opacity.
 * dest_buf and color have native color depth. (RGB565, RGB888, XRGB8888)
 * The background (dest_buf) cannot have alpha channel
 * @param dest_buf
 * @param dest_area
 * @param dest_stride
 * @param color
 * @param opa
 * @param mask
 * @param mask_stride
 */
void sinxos_draw_sw_blend_color_to_rgb565_opencl(_sinxos_draw_sw_blend_fill_dsc_t * dsc)
{
    int32_t w = dsc->dest_w;
    int32_t h = dsc->dest_h;
    uint16_t color16 = sinxos_color_to_u16(dsc->color);
    sinxos_opa_t opa = dsc->opa;
    const sinxos_opa_t * mask = dsc->mask_buf;
    int32_t mask_stride = dsc->mask_stride;
    uint16_t * dest_buf_u16 = dsc->dest_buf;
    int32_t dest_stride = dsc->dest_stride;

    int32_t x;
    int32_t y;

    /*Simple fill*/
    if(mask == NULL && opa >= SINXOS_OPA_MAX)  {

    //     if(false == SINXOS_DRAW_SW_COLOR_BLEND_TO_RGB565(dsc)) {
    //         for(y = 0; y < h; y++) {
    //             uint16_t * dest_end_final = dest_buf_u16 + w;
    //             uint32_t * dest_end_mid = (uint32_t *)((uint16_t *) dest_buf_u16 + ((w - 1) & ~(0xF)));
    //             if((uintptr_t)&dest_buf_u16[0] & 0x3) {
    //                 dest_buf_u16[0] = color16;
    //                 dest_buf_u16++;
    //             }

    //             uint32_t c32 = (uint32_t)color16 + ((uint32_t)color16 << 16);
    //             uint32_t * dest32 = (uint32_t *)dest_buf_u16;
    //             while(dest32 < dest_end_mid) {
    //                 dest32[0] = c32;
    //                 dest32[1] = c32;
    //                 dest32[2] = c32;
    //                 dest32[3] = c32;
    //                 dest32[4] = c32;
    //                 dest32[5] = c32;
    //                 dest32[6] = c32;
    //                 dest32[7] = c32;
    //                 dest32 += 8;
    //             }

    //             dest_buf_u16 = (uint16_t *)dest32;

    //             while(dest_buf_u16 < dest_end_final) {
    //                 *dest_buf_u16 = color16;
    //                 dest_buf_u16++;
    //             }

    //             dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
    //             dest_buf_u16 -= w;
    //         }
    //     }
    // }

        if(false == SINXOS_DRAW_SW_COLOR_BLEND_TO_RGB565(dsc))
        {
            cl_context context = sinxos_get_cl_context();
            cl_command_queue queue = sinxos_get_cl_cmdqueue();

            cl_int err;
            int element_sze = w * h * sizeof(uint16_t);
            cl_mem dest_buf_u16_mem = clCreateBuffer(context, CL_MEM_READ_WRITE, element_sze, NULL, &err);
            err = clEnqueueWriteBuffer(queue, dest_buf_u16_mem, CL_TRUE, 0, element_sze, dest_buf_u16, 0, NULL, NULL);

            cl_kernel kernel = sinxos_get_kernel_process_image_row();
            
            size_t global_size = h;  // 每个工作项处理一行，总工作项数
            size_t local_size = 1;  // 每个工作组的工作项数

            // 设置内核参数
            clSetKernelArg(kernel, 0, sizeof(cl_mem), &dest_buf_u16_mem);  // 输出缓冲区
            clSetKernelArg(kernel, 1, sizeof(uint32_t), &w);           // 图像宽度
            clSetKernelArg(kernel, 2, sizeof(uint32_t), &h);           // 图像高度
            clSetKernelArg(kernel, 3, sizeof(uint16_t), &color16);     // 输入颜色值
            clSetKernelArg(kernel, 4, sizeof(uint32_t), &dest_stride); // 每行的字节跨度

            // 执行内核
            err = clEnqueueNDRangeKernel(queue, kernel, 1, NULL, &global_size, &local_size, 0, NULL, NULL);
            if (err != CL_SUCCESS) {
                printf("Error in clEnqueueNDRangeKernel: %d\n", err);
            }
            
            // 等待内核执行完成
            clFinish(queue);
            
            // 释放内存
            clReleaseMemObject(dest_buf_u16_mem);
        }
    }


    /*Opacity only*/
    else if(mask == NULL && opa < SINXOS_OPA_MAX) {
        if(false == SINXOS_DRAW_SW_COLOR_BLEND_TO_RGB565_WITH_OPA(dsc)) {
            uint32_t last_dest32_color = dest_buf_u16[0] + 1; /*Set to value which is not equal to the first pixel*/
            uint32_t last_res32_color = 0;

            for(y = 0; y < h; y++) {
                x = 0;
                if((uintptr_t)&dest_buf_u16[0] & 0x3) {
                    dest_buf_u16[0] = sinxos_color_16_16_mix(color16, dest_buf_u16[0], opa);
                    x = 1;
                }

                for(; x < w - 2; x += 2) {
                    if(dest_buf_u16[x] != dest_buf_u16[x + 1]) {
                        dest_buf_u16[x + 0] = sinxos_color_16_16_mix(color16, dest_buf_u16[x + 0], opa);
                        dest_buf_u16[x + 1] = sinxos_color_16_16_mix(color16, dest_buf_u16[x + 1], opa);
                    }
                    else {
                        volatile uint32_t * dest32 = (uint32_t *)&dest_buf_u16[x];
                        if(last_dest32_color == *dest32) {
                            *dest32 = last_res32_color;
                        }
                        else {
                            last_dest32_color =  *dest32;

                            dest_buf_u16[x] = sinxos_color_16_16_mix(color16, dest_buf_u16[x + 0], opa);
                            dest_buf_u16[x + 1] = dest_buf_u16[x];

                            last_res32_color = *dest32;
                        }
                    }
                }

                for(; x < w ; x++) {
                    dest_buf_u16[x] = sinxos_color_16_16_mix(color16, dest_buf_u16[x], opa);
                }
                dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
            }
        }
    }

    /*Masked with full opacity*/
    // else if(mask && opa >= SINXOS_OPA_MAX) {
    //     if(false == SINXOS_DRAW_SW_COLOR_BLEND_TO_RGB565_WITH_MASK(dsc)) {
    //         uint32_t c32 = color16 + ((uint32_t)color16 << 16);

    //         cl_context context = sinxos_get_cl_context();
    //         cl_command_queue queue = sinxos_get_cl_cmdqueue();

    //         cl_int err;
    //         int element_sze = w * h * sizeof(uint16_t);
    //         cl_mem dest_buf_u16_mem = clCreateBuffer(context, CL_MEM_READ_WRITE, element_sze, NULL, &err);
    //         err = clEnqueueWriteBuffer(queue, dest_buf_u16_mem, CL_TRUE, 0, element_sze, dest_buf_u16, 0, NULL, NULL);

    //         int mask_size = w*h * sizeof(uint8_t);
    //         cl_mem mask_buf_mem = clCreateBuffer(context, CL_MEM_READ_WRITE, mask_size, NULL, &err);
    //         err = clEnqueueWriteBuffer(queue, mask_buf_mem, CL_TRUE, 0, mask_size, mask, 0, NULL, NULL);

    //         cl_mem x_output_mem = clCreateBuffer(context, CL_MEM_READ_WRITE, 1 * sizeof(uint32_t), NULL, &err);

    //         cl_kernel kernel = sinxos_get_kernel_process_image_row_with_mask();
            
    //         size_t global_size = h;  // 每个工作项处理一行，总工作项数
    //         size_t local_size = 1;  // 每个工作组的工作项数

    //         // 设置内核参数
    //         clSetKernelArg(kernel, 0, sizeof(cl_mem), &dest_buf_u16_mem);  // 输出缓冲区
    //         clSetKernelArg(kernel, 1, sizeof(cl_mem), &mask_buf_mem);
    //         clSetKernelArg(kernel, 2, sizeof(uint32_t), &mask_stride);
    //         clSetKernelArg(kernel, 3, sizeof(uint32_t), &c32);
    //         clSetKernelArg(kernel, 4, sizeof(uint32_t), &x);
    //         clSetKernelArg(kernel, 5, sizeof(uint32_t), &w);
    //         clSetKernelArg(kernel, 6, sizeof(uint32_t), &h);
    //         clSetKernelArg(kernel, 7, sizeof(uint16_t), &color16);
    //         clSetKernelArg(kernel, 8, sizeof(uint32_t), &dest_stride); // 每行的字节跨度
    //         clSetKernelArg(kernel, 9, sizeof(cl_mem), &x_output_mem);

    //         // 执行内核
    //         err = clEnqueueNDRangeKernel(queue, kernel, 1, NULL, &global_size, &local_size, 0, NULL, NULL);
    //         if (err != CL_SUCCESS) {
    //             printf("Error in clEnqueueNDRangeKernel: %d\n", err);
    //         }
            
    //         // 等待内核执行完成
    //         clFinish(queue);

    //         uint32_t xx[1];
    //         err = clEnqueueReadBuffer(queue, x_output_mem, CL_TRUE, 0, sizeof(uint32_t), xx, 0, NULL, NULL);
    //         x = xx[0];
            
    //         // 释放内存
    //         clReleaseMemObject(dest_buf_u16_mem);
    //         clReleaseMemObject(mask_buf_mem);
    //         clReleaseMemObject(x_output_mem);
    //     }
    // }

    /*Masked with full opacity*/
    else if(mask && opa >= SINXOS_OPA_MAX) {
        if(false == SINXOS_DRAW_SW_COLOR_BLEND_TO_RGB565_WITH_MASK(dsc)) {
            uint32_t c32 = color16 + ((uint32_t)color16 << 16);
            for(y = 0; y < h; y++) {
                for(x = 0; x < w && ((uintptr_t)(mask) & 0x3); x++) {
                    dest_buf_u16[x] = sinxos_color_16_16_mix(color16, dest_buf_u16[x], mask[x]);
                }

                for(; x <= w - 4; x += 4) {
                    uint32_t mask32 = *((uint32_t *)&mask[x]);
                    if(mask32 == 0xFFFFFFFF) {
                        if((uintptr_t)&dest_buf_u16[x] & 0x3) {
                            dest_buf_u16[x] = color16;
                            uint32_t * d32 = (uint32_t *)(&dest_buf_u16[x + 1]);
                            *d32 = c32;
                            dest_buf_u16[x + 3] = color16;
                        }
                        else {
                            uint32_t * dest32 = (uint32_t *)&dest_buf_u16[x];
                            dest32[0] = c32;
                            dest32[1] = c32;
                        }
                    }
                    else if(mask32) {
                        dest_buf_u16[x + 0] = sinxos_color_16_16_mix(color16, dest_buf_u16[x + 0], mask[x + 0]);
                        dest_buf_u16[x + 1] = sinxos_color_16_16_mix(color16, dest_buf_u16[x + 1], mask[x + 1]);
                        dest_buf_u16[x + 2] = sinxos_color_16_16_mix(color16, dest_buf_u16[x + 2], mask[x + 2]);
                        dest_buf_u16[x + 3] = sinxos_color_16_16_mix(color16, dest_buf_u16[x + 3], mask[x + 3]);
                    }
                }

                for(; x < w ; x++) {
                    dest_buf_u16[x] = sinxos_color_16_16_mix(color16, dest_buf_u16[x], mask[x]);
                }
                dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
                mask += mask_stride;
            }
        }
    }

    /*Masked with opacity*/
    else if(mask && opa < SINXOS_OPA_MAX) {
        if(false == SINXOS_DRAW_SW_COLOR_BLEND_TO_RGB565_MIX_MASK_OPA(dsc)) {
            for(y = 0; y < h; y++) {
                for(x = 0; x < w; x++) {
                    dest_buf_u16[x] = sinxos_color_16_16_mix(color16, dest_buf_u16[x], SINXOS_OPA_MIX2(mask[x], opa));
                }
                dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
                mask += mask_stride;
            }
        }
    }
}

#endif

/**
 * Fill an area with a color.
 * Supports normal fill, fill with opacity, fill with mask, and fill with mask and opacity.
 * dest_buf and color have native color depth. (RGB565, RGB888, XRGB8888)
 * The background (dest_buf) cannot have alpha channel
 * @param dest_buf
 * @param dest_area
 * @param dest_stride
 * @param color
 * @param opa
 * @param mask
 * @param mask_stride
 */
void sinxos_draw_sw_blend_color_to_rgb565(_sinxos_draw_sw_blend_fill_dsc_t * dsc)
{
    int32_t w = dsc->dest_w;
    int32_t h = dsc->dest_h;
    uint16_t color16 = sinxos_color_to_u16(dsc->color);
    sinxos_opa_t opa = dsc->opa;
    const sinxos_opa_t * mask = dsc->mask_buf;
    int32_t mask_stride = dsc->mask_stride;
    uint16_t * dest_buf_u16 = dsc->dest_buf;
    int32_t dest_stride = dsc->dest_stride;

    int32_t x;
    int32_t y;

    /*Simple fill*/
    if(mask == NULL && opa >= SINXOS_OPA_MAX)  {
        if(false == SINXOS_DRAW_SW_COLOR_BLEND_TO_RGB565(dsc)) {
            for(y = 0; y < h; y++) {
                uint16_t * dest_end_final = dest_buf_u16 + w;
                uint32_t * dest_end_mid = (uint32_t *)((uint16_t *) dest_buf_u16 + ((w - 1) & ~(0xF)));
                if((uintptr_t)&dest_buf_u16[0] & 0x3) {
                    dest_buf_u16[0] = color16;
                    dest_buf_u16++;
                }

                uint32_t c32 = (uint32_t)color16 + ((uint32_t)color16 << 16);
                uint32_t * dest32 = (uint32_t *)dest_buf_u16;
                while(dest32 < dest_end_mid) {
                    dest32[0] = c32;
                    dest32[1] = c32;
                    dest32[2] = c32;
                    dest32[3] = c32;
                    dest32[4] = c32;
                    dest32[5] = c32;
                    dest32[6] = c32;
                    dest32[7] = c32;
                    dest32 += 8;
                }

                dest_buf_u16 = (uint16_t *)dest32;

                while(dest_buf_u16 < dest_end_final) {
                    *dest_buf_u16 = color16;
                    dest_buf_u16++;
                }

                dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
                dest_buf_u16 -= w;
            }
        }
    }
    /*Opacity only*/
    else if(mask == NULL && opa < SINXOS_OPA_MAX) {
        if(false == SINXOS_DRAW_SW_COLOR_BLEND_TO_RGB565_WITH_OPA(dsc)) {
            uint32_t last_dest32_color = dest_buf_u16[0] + 1; /*Set to value which is not equal to the first pixel*/
            uint32_t last_res32_color = 0;

            for(y = 0; y < h; y++) {
                x = 0;
                if((uintptr_t)&dest_buf_u16[0] & 0x3) {
                    dest_buf_u16[0] = sinxos_color_16_16_mix(color16, dest_buf_u16[0], opa);
                    x = 1;
                }

                for(; x < w - 2; x += 2) {
                    if(dest_buf_u16[x] != dest_buf_u16[x + 1]) {
                        dest_buf_u16[x + 0] = sinxos_color_16_16_mix(color16, dest_buf_u16[x + 0], opa);
                        dest_buf_u16[x + 1] = sinxos_color_16_16_mix(color16, dest_buf_u16[x + 1], opa);
                    }
                    else {
                        volatile uint32_t * dest32 = (uint32_t *)&dest_buf_u16[x];
                        if(last_dest32_color == *dest32) {
                            *dest32 = last_res32_color;
                        }
                        else {
                            last_dest32_color =  *dest32;

                            dest_buf_u16[x] = sinxos_color_16_16_mix(color16, dest_buf_u16[x + 0], opa);
                            dest_buf_u16[x + 1] = dest_buf_u16[x];

                            last_res32_color = *dest32;
                        }
                    }
                }

                for(; x < w ; x++) {
                    dest_buf_u16[x] = sinxos_color_16_16_mix(color16, dest_buf_u16[x], opa);
                }
                dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
            }
        }

    }

    /*Masked with full opacity*/
    else if(mask && opa >= SINXOS_OPA_MAX) {
        if(false == SINXOS_DRAW_SW_COLOR_BLEND_TO_RGB565_WITH_MASK(dsc)) {
            uint32_t c32 = color16 + ((uint32_t)color16 << 16);
            for(y = 0; y < h; y++) {
                for(x = 0; x < w && ((uintptr_t)(mask) & 0x3); x++) {
                    dest_buf_u16[x] = sinxos_color_16_16_mix(color16, dest_buf_u16[x], mask[x]);
                }

                for(; x <= w - 4; x += 4) {
                    uint32_t mask32 = *((uint32_t *)&mask[x]);
                    if(mask32 == 0xFFFFFFFF) {
                        if((uintptr_t)&dest_buf_u16[x] & 0x3) {
                            dest_buf_u16[x] = color16;
                            uint32_t * d32 = (uint32_t *)(&dest_buf_u16[x + 1]);
                            *d32 = c32;
                            dest_buf_u16[x + 3] = color16;
                        }
                        else {
                            uint32_t * dest32 = (uint32_t *)&dest_buf_u16[x];
                            dest32[0] = c32;
                            dest32[1] = c32;
                        }
                    }
                    else if(mask32) {
                        dest_buf_u16[x + 0] = sinxos_color_16_16_mix(color16, dest_buf_u16[x + 0], mask[x + 0]);
                        dest_buf_u16[x + 1] = sinxos_color_16_16_mix(color16, dest_buf_u16[x + 1], mask[x + 1]);
                        dest_buf_u16[x + 2] = sinxos_color_16_16_mix(color16, dest_buf_u16[x + 2], mask[x + 2]);
                        dest_buf_u16[x + 3] = sinxos_color_16_16_mix(color16, dest_buf_u16[x + 3], mask[x + 3]);
                    }
                }

                for(; x < w ; x++) {
                    dest_buf_u16[x] = sinxos_color_16_16_mix(color16, dest_buf_u16[x], mask[x]);
                }
                dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
                mask += mask_stride;
            }
        }

    }
    /*Masked with opacity*/
    else if(mask && opa < SINXOS_OPA_MAX) {
        if(false == SINXOS_DRAW_SW_COLOR_BLEND_TO_RGB565_MIX_MASK_OPA(dsc)) {
            for(y = 0; y < h; y++) {
                for(x = 0; x < w; x++) {
                    dest_buf_u16[x] = sinxos_color_16_16_mix(color16, dest_buf_u16[x], SINXOS_OPA_MIX2(mask[x], opa));
                }
                dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
                mask += mask_stride;
            }
        }
    }
}

void sinxos_draw_sw_blend_image_to_rgb565(_sinxos_draw_sw_blend_image_dsc_t * dsc)
{
    switch(dsc->src_color_format) {
        case SINXOS_COLOR_FORMAT_RGB565:
            rgb565_image_blend(dsc);
            break;
        case SINXOS_COLOR_FORMAT_RGB888:
            rgb888_image_blend(dsc, 3);
            break;
        case SINXOS_COLOR_FORMAT_XRGB8888:
            rgb888_image_blend(dsc, 4);
            break;
        case SINXOS_COLOR_FORMAT_ARGB8888:
            argb8888_image_blend(dsc);
            break;
        default:
            SINXOS_LOG_WARN("Not supported source color format");
            break;
    }
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void rgb565_image_blend(_sinxos_draw_sw_blend_image_dsc_t * dsc)
{
    int32_t w = dsc->dest_w;
    int32_t h = dsc->dest_h;
    sinxos_opa_t opa = dsc->opa;
    uint16_t * dest_buf_u16 = dsc->dest_buf;
    int32_t dest_stride = dsc->dest_stride;
    const uint16_t * src_buf_u16 = dsc->src_buf;
    int32_t src_stride = dsc->src_stride;
    const sinxos_opa_t * mask_buf = dsc->mask_buf;
    int32_t mask_stride = dsc->mask_stride;

    int32_t x;
    int32_t y;

    if(dsc->blend_mode == SINXOS_BLEND_MODE_NORMAL) {
        if(mask_buf == NULL && opa >= SINXOS_OPA_MAX) {
            if(false == SINXOS_DRAW_SW_RGB565_BLEND_NORMAL_TO_RGB565(dsc)) {
                uint32_t line_in_bytes = w * 2;
                for(y = 0; y < h; y++) {
                    memcpy(dest_buf_u16, src_buf_u16, line_in_bytes);
                    dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
                    src_buf_u16 = drawbuf_next_row(src_buf_u16, src_stride);
                }
            }
        }
        else if(mask_buf == NULL && opa < SINXOS_OPA_MAX) {
            if(false == SINXOS_DRAW_SW_RGB565_BLEND_NORMAL_TO_RGB565_WITH_OPA(dsc)) {
                for(y = 0; y < h; y++) {
                    for(x = 0; x < w; x++) {
                        dest_buf_u16[x] = sinxos_color_16_16_mix(src_buf_u16[x], dest_buf_u16[x], opa);
                    }
                    dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
                    src_buf_u16 = drawbuf_next_row(src_buf_u16, src_stride);
                }
            }
        }
        else if(mask_buf && opa >= SINXOS_OPA_MAX) {
            if(false == SINXOS_DRAW_SW_RGB565_BLEND_NORMAL_TO_RGB565_WITH_MASK(dsc)) {
                for(y = 0; y < h; y++) {
                    for(x = 0; x < w; x++) {
                        dest_buf_u16[x] = sinxos_color_16_16_mix(src_buf_u16[x], dest_buf_u16[x], mask_buf[x]);
                    }
                    dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
                    src_buf_u16 = drawbuf_next_row(src_buf_u16, src_stride);
                    mask_buf += mask_stride;
                }
            }
        }
        else {
            if(false == SINXOS_DRAW_SW_RGB565_BLEND_NORMAL_TO_RGB565_MIX_MASK_OPA(dsc)) {
                for(y = 0; y < h; y++) {
                    for(x = 0; x < w; x++) {
                        dest_buf_u16[x] = sinxos_color_16_16_mix(src_buf_u16[x], dest_buf_u16[x], SINXOS_OPA_MIX2(mask_buf[x], opa));
                    }
                    dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
                    src_buf_u16 = drawbuf_next_row(src_buf_u16, src_stride);
                    mask_buf += mask_stride;
                }
            }
        }
    }
    else {
        uint16_t res = 0;
        for(y = 0; y < h; y++) {
            sinxos_color16_t * dest_buf_c16 = (sinxos_color16_t *) dest_buf_u16;
            sinxos_color16_t * src_buf_c16 = (sinxos_color16_t *) src_buf_u16;
            for(x = 0; x < w; x++) {
                switch(dsc->blend_mode) {
                    case SINXOS_BLEND_MODE_ADDITIVE:
                        if(src_buf_u16[x] == 0x0000) continue;   /*Do not add pure black*/
                        res = (MIN2(dest_buf_c16[x].red + src_buf_c16[x].red, 31)) << 11;
                        res += (MIN2(dest_buf_c16[x].green + src_buf_c16[x].green, 63)) << 5;
                        res += MIN2(dest_buf_c16[x].blue + src_buf_c16[x].blue, 31);
                        break;
                    case SINXOS_BLEND_MODE_SUBTRACTIVE:
                        if(src_buf_u16[x] == 0x0000) continue;   /*Do not subtract pure black*/
                        res = (MAX2(dest_buf_c16[x].red - src_buf_c16[x].red, 0)) << 11;
                        res += (MAX2(dest_buf_c16[x].green - src_buf_c16[x].green, 0)) << 5;
                        res += MAX2(dest_buf_c16[x].blue - src_buf_c16[x].blue, 0);
                        break;
                    case SINXOS_BLEND_MODE_MULTIPLY:
                        if(src_buf_u16[x] == 0xffff) continue;   /*Do not multiply with pure white (considered as 1)*/
                        res = ((dest_buf_c16[x].red * src_buf_c16[x].red) >> 5) << 11;
                        res += ((dest_buf_c16[x].green * src_buf_c16[x].green) >> 6) << 5;
                        res += (dest_buf_c16[x].blue * src_buf_c16[x].blue) >> 5;
                        break;
                    default:
                        SINXOS_LOG_WARN("Not supported blend mode: %d", dsc->blend_mode);
                        return;
                }

                if(mask_buf == NULL) {
                    dest_buf_u16[x] = sinxos_color_16_16_mix(res, dest_buf_u16[x], opa);
                }
                else {
                    if(opa >= SINXOS_OPA_MAX) dest_buf_u16[x] = sinxos_color_16_16_mix(res, dest_buf_u16[x], mask_buf[x]);
                    else dest_buf_u16[x] = sinxos_color_16_16_mix(res, dest_buf_u16[x], SINXOS_OPA_MIX2(mask_buf[x], opa));
                }
            }

            dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
            src_buf_u16 = drawbuf_next_row(src_buf_u16, src_stride);
            if(mask_buf) mask_buf += mask_stride;
        }
    }
}

static void rgb888_image_blend(_sinxos_draw_sw_blend_image_dsc_t * dsc, const uint8_t src_px_size)
{
    int32_t w = dsc->dest_w;
    int32_t h = dsc->dest_h;
    sinxos_opa_t opa = dsc->opa;
    uint16_t * dest_buf_u16 = dsc->dest_buf;
    int32_t dest_stride = dsc->dest_stride;
    const uint8_t * src_buf_u8 = dsc->src_buf;
    int32_t src_stride = dsc->src_stride;
    const sinxos_opa_t * mask_buf = dsc->mask_buf;
    int32_t mask_stride = dsc->mask_stride;

    int32_t dest_x;
    int32_t src_x;
    int32_t y;

    if(dsc->blend_mode == SINXOS_BLEND_MODE_NORMAL) {
        if(mask_buf == NULL && opa >= SINXOS_OPA_MAX) {
            if(false == SINXOS_DRAW_SW_RGB888_BLEND_NORMAL_TO_RGB565(dsc, src_px_size)) {
                for(y = 0; y < h; y++) {
                    for(dest_x = 0, src_x = 0; dest_x < w; dest_x++, src_x += src_px_size) {
                        dest_buf_u16[dest_x]  = ((src_buf_u8[src_x + 2] & 0xF8) << 8) +
                                                ((src_buf_u8[src_x + 1] & 0xFC) << 3) +
                                                ((src_buf_u8[src_x + 0] & 0xF8) >> 3);
                    }
                    dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
                    src_buf_u8 += src_stride;
                }
            }
        }
        else if(mask_buf == NULL && opa < SINXOS_OPA_MAX) {
            if(false == SINXOS_DRAW_SW_RGB888_BLEND_NORMAL_TO_RGB565_WITH_OPA(dsc, src_px_size)) {
                for(y = 0; y < h; y++) {
                    for(dest_x = 0, src_x = 0; dest_x < w; dest_x++, src_x += src_px_size) {
                        dest_buf_u16[dest_x] = sinxos_color_24_16_mix(&src_buf_u8[src_x], dest_buf_u16[dest_x], opa);
                    }
                    dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
                    src_buf_u8 += src_stride;
                }
            }
        }
        if(mask_buf && opa >= SINXOS_OPA_MAX) {
            if(false == SINXOS_DRAW_SW_RGB888_BLEND_NORMAL_TO_RGB565_WITH_MASK(dsc, src_px_size)) {
                for(y = 0; y < h; y++) {
                    for(dest_x = 0, src_x = 0; dest_x < w; dest_x++, src_x += src_px_size) {
                        dest_buf_u16[dest_x] = sinxos_color_24_16_mix(&src_buf_u8[src_x], dest_buf_u16[dest_x], mask_buf[dest_x]);
                    }
                    dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
                    src_buf_u8 += src_stride;
                    mask_buf += mask_stride;
                }
            }
        }
        if(mask_buf && opa < SINXOS_OPA_MAX) {
            if(false == SINXOS_DRAW_SW_RGB888_BLEND_NORMAL_TO_RGB565_MIX_MASK_OPA(dsc, src_px_size)) {
                for(y = 0; y < h; y++) {
                    for(dest_x = 0, src_x = 0; dest_x < w; dest_x++, src_x += src_px_size) {
                        dest_buf_u16[dest_x] = sinxos_color_24_16_mix(&src_buf_u8[src_x], dest_buf_u16[dest_x], SINXOS_OPA_MIX2(mask_buf[dest_x], opa));
                    }
                    dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
                    src_buf_u8 += src_stride;
                    mask_buf += mask_stride;
                }
            }
        }
    }
    else {
        uint16_t res = 0;
        for(y = 0; y < h; y++) {
            sinxos_color16_t * dest_buf_c16 = (sinxos_color16_t *) dest_buf_u16;
            for(dest_x = 0, src_x = 0; dest_x < w; dest_x++, src_x += src_px_size) {
                switch(dsc->blend_mode) {
                    case SINXOS_BLEND_MODE_ADDITIVE:
                        res = (MIN2(dest_buf_c16[dest_x].red + (src_buf_u8[src_x + 2] >> 3), 31)) << 11;
                        res += (MIN2(dest_buf_c16[dest_x].green + (src_buf_u8[src_x + 1] >> 2), 63)) << 5;
                        res += MIN2(dest_buf_c16[dest_x].blue + (src_buf_u8[src_x + 0] >> 3), 31);
                        break;
                    case SINXOS_BLEND_MODE_SUBTRACTIVE:
                        res = (MAX2(dest_buf_c16[dest_x].red - (src_buf_u8[src_x + 2] >> 3), 0)) << 11;
                        res += (MAX2(dest_buf_c16[dest_x].green - (src_buf_u8[src_x + 1] >> 2), 0)) << 5;
                        res += MAX2(dest_buf_c16[dest_x].blue - (src_buf_u8[src_x + 0] >> 3), 0);
                        break;
                    case SINXOS_BLEND_MODE_MULTIPLY:
                        res = ((dest_buf_c16[dest_x].red * (src_buf_u8[src_x + 2] >> 3)) >> 5) << 11;
                        res += ((dest_buf_c16[dest_x].green * (src_buf_u8[src_x + 1] >> 2)) >> 6) << 5;
                        res += (dest_buf_c16[dest_x].blue * (src_buf_u8[src_x + 1] >> 3)) >> 5;
                        break;
                    default:
                        SINXOS_LOG_WARN("Not supported blend mode: %d", dsc->blend_mode);
                        return;
                }

                if(mask_buf == NULL) {
                    dest_buf_u16[dest_x] = sinxos_color_16_16_mix(res, dest_buf_u16[dest_x], opa);
                }
                else {
                    if(opa >= SINXOS_OPA_MAX) dest_buf_u16[dest_x] = sinxos_color_16_16_mix(res, dest_buf_u16[dest_x], mask_buf[dest_x]);
                    else dest_buf_u16[dest_x] = sinxos_color_16_16_mix(res, dest_buf_u16[dest_x], SINXOS_OPA_MIX2(mask_buf[dest_x], opa));
                }
            }
            dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
            src_buf_u8 += src_stride;
            if(mask_buf) mask_buf += mask_stride;
        }

    }
}

static void argb8888_image_blend(_sinxos_draw_sw_blend_image_dsc_t * dsc)
{
    int32_t w = dsc->dest_w;
    int32_t h = dsc->dest_h;
    sinxos_opa_t opa = dsc->opa;
    uint16_t * dest_buf_u16 = dsc->dest_buf;
    int32_t dest_stride = dsc->dest_stride;
    const uint8_t * src_buf_u8 = dsc->src_buf;
    int32_t src_stride = dsc->src_stride;
    const sinxos_opa_t * mask_buf = dsc->mask_buf;
    int32_t mask_stride = dsc->mask_stride;

    int32_t dest_x;
    int32_t src_x;
    int32_t y;

    if(dsc->blend_mode == SINXOS_BLEND_MODE_NORMAL) {
        if(mask_buf == NULL && opa >= SINXOS_OPA_MAX) {
            if(false == SINXOS_DRAW_SW_ARGB8888_BLEND_NORMAL_TO_RGB565(dsc)) {
                for(y = 0; y < h; y++) {
                    for(dest_x = 0, src_x = 0; dest_x < w; dest_x++, src_x += 4) {
                        dest_buf_u16[dest_x] = sinxos_color_24_16_mix(&src_buf_u8[src_x], dest_buf_u16[dest_x], src_buf_u8[src_x + 3]);
                    }
                    dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
                    src_buf_u8 += src_stride;
                }
            }
        }
        else if(mask_buf == NULL && opa < SINXOS_OPA_MAX) {
            if(false == SINXOS_DRAW_SW_ARGB8888_BLEND_NORMAL_TO_RGB565_WITH_OPA(dsc)) {
                for(y = 0; y < h; y++) {
                    for(dest_x = 0, src_x = 0; dest_x < w; dest_x++, src_x += 4) {
                        dest_buf_u16[dest_x] = sinxos_color_24_16_mix(&src_buf_u8[src_x], dest_buf_u16[dest_x], SINXOS_OPA_MIX2(src_buf_u8[src_x + 3],
                                                                                                                        opa));
                    }
                    dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
                    src_buf_u8 += src_stride;
                }
            }
        }
        else if(mask_buf && opa >= SINXOS_OPA_MAX) {
            if(false == SINXOS_DRAW_SW_ARGB8888_BLEND_NORMAL_TO_RGB565_WITH_MASK(dsc)) {
                for(y = 0; y < h; y++) {
                    for(dest_x = 0, src_x = 0; dest_x < w; dest_x++, src_x += 4) {
                        dest_buf_u16[dest_x] = sinxos_color_24_16_mix(&src_buf_u8[src_x], dest_buf_u16[dest_x],
                                                                  SINXOS_OPA_MIX2(src_buf_u8[src_x + 3], mask_buf[dest_x]));
                    }
                    dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
                    src_buf_u8 += src_stride;
                    mask_buf += mask_stride;
                }
            }
        }
        else if(mask_buf && opa < SINXOS_OPA_MAX) {
            if(false == SINXOS_DRAW_SW_ARGB8888_BLEND_NORMAL_TO_RGB565_MIX_MASK_OPA(dsc)) {
                for(y = 0; y < h; y++) {
                    for(dest_x = 0, src_x = 0; dest_x < w; dest_x++, src_x += 4) {
                        dest_buf_u16[dest_x] = sinxos_color_24_16_mix(&src_buf_u8[src_x], dest_buf_u16[dest_x],
                                                                  SINXOS_OPA_MIX3(src_buf_u8[src_x + 3], mask_buf[dest_x], opa));
                    }
                    dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
                    src_buf_u8 += src_stride;
                    mask_buf += mask_stride;
                }
            }
        }
    }
    else {
        uint16_t res = 0;
        for(y = 0; y < h; y++) {
            sinxos_color16_t * dest_buf_c16 = (sinxos_color16_t *) dest_buf_u16;
            for(dest_x = 0, src_x = 0; dest_x < w; dest_x++, src_x += 4) {
                switch(dsc->blend_mode) {
                    case SINXOS_BLEND_MODE_ADDITIVE:
                        res = (MIN2(dest_buf_c16[dest_x].red + (src_buf_u8[src_x + 2] >> 3), 31)) << 11;
                        res += (MIN2(dest_buf_c16[dest_x].green + (src_buf_u8[src_x + 1] >> 2), 63)) << 5;
                        res += MIN2(dest_buf_c16[dest_x].blue + (src_buf_u8[src_x + 0] >> 3), 31);
                        break;
                    case SINXOS_BLEND_MODE_SUBTRACTIVE:
                        res = (MAX2(dest_buf_c16[dest_x].red - (src_buf_u8[src_x + 2] >> 3), 0)) << 11;
                        res += (MAX2(dest_buf_c16[dest_x].green - (src_buf_u8[src_x + 1] >> 2), 0)) << 5;
                        res += MAX2(dest_buf_c16[dest_x].blue - (src_buf_u8[src_x + 0] >> 3), 0);
                        break;
                    case SINXOS_BLEND_MODE_MULTIPLY:
                        res = ((dest_buf_c16[dest_x].red * (src_buf_u8[src_x + 2] >> 3)) >> 5) << 11;
                        res += ((dest_buf_c16[dest_x].green * (src_buf_u8[src_x + 1] >> 2)) >> 6) << 5;
                        res += (dest_buf_c16[dest_x].blue * (src_buf_u8[src_x + 0] >> 3)) >> 5;
                        break;
                    default:
                        SINXOS_LOG_WARN("Not supported blend mode: %d", dsc->blend_mode);
                        return;
                }

                if(mask_buf == NULL && opa >= SINXOS_OPA_MAX) {
                    dest_buf_u16[dest_x] = sinxos_color_16_16_mix(res, dest_buf_u16[dest_x], src_buf_u8[src_x + 3]);
                }
                else if(mask_buf == NULL && opa < SINXOS_OPA_MAX) {
                    dest_buf_u16[dest_x] = sinxos_color_16_16_mix(res, dest_buf_u16[dest_x], SINXOS_OPA_MIX2(opa, src_buf_u8[src_x + 3]));
                }
                else {
                    if(opa >= SINXOS_OPA_MAX) dest_buf_u16[dest_x] = sinxos_color_16_16_mix(res, dest_buf_u16[dest_x], mask_buf[dest_x]);
                    else dest_buf_u16[dest_x] = sinxos_color_16_16_mix(res, dest_buf_u16[dest_x], SINXOS_OPA_MIX3(mask_buf[dest_x], opa,
                                                                                                              src_buf_u8[src_x + 3]));
                }
            }

            dest_buf_u16 = drawbuf_next_row(dest_buf_u16, dest_stride);
            src_buf_u8 += src_stride;
            if(mask_buf) mask_buf += mask_stride;
        }
    }
}

static inline uint16_t sinxos_color_24_16_mix(const uint8_t * c1, uint16_t c2, uint8_t mix)
{
    if(mix == 0) {
        return c2;
    }
    else if(mix == 255) {
        return ((c1[2] & 0xF8) << 8)  + ((c1[1] & 0xFC) << 3) + ((c1[0] & 0xF8) >> 3);
    }
    else {
        sinxos_opa_t mix_inv = 255 - mix;

        return ((((c1[2] >> 3) * mix + ((c2 >> 11) & 0x1F) * mix_inv) << 3) & 0xF800) +
               ((((c1[1] >> 2) * mix + ((c2 >> 5) & 0x3F) * mix_inv) >> 3) & 0x07E0) +
               (((c1[0] >> 3) * mix + (c2 & 0x1F) * mix_inv) >> 8);
    }
}

static inline void * drawbuf_next_row(const void * buf, uint32_t stride)
{
    return (void *)((uint8_t *)buf + stride);
}

#endif
