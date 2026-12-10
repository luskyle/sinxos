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

#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/sys/types.h"


#ifdef CONFIG_HAVE_FLOAT
typedef float sinxos_value_precise_t;
#else
typedef int32_t sinxos_value_precise_t;
#endif


struct _sinxos_obj_t;
typedef struct _sinxos_obj_t sinxos_obj_t;

typedef uint16_t sinxos_state_t;
typedef uint32_t sinxos_part_t;
typedef uint32_t sinxos_obj_flag_t;

struct _sinxos_obj_class_t;
typedef struct _sinxos_obj_class_t sinxos_obj_class_t;

struct _sinxos_group_t;
typedef struct _sinxos_group_t sinxos_group_t;

typedef uint8_t sinxos_key_t;

struct _sinxos_display_t;
typedef struct _sinxos_display_t sinxos_display_t;

struct _sinxos_layer_t;
typedef struct _sinxos_layer_t sinxos_layer_t;

struct _sinxos_draw_unit_t;
typedef struct _sinxos_draw_unit_t sinxos_draw_unit_t;

struct _sinxos_draw_task_t;
typedef struct _sinxos_draw_task_t sinxos_draw_task_t;


typedef struct _sinxos_draw_dsc_base_t {
    sinxos_obj_t * obj;
    uint32_t part;
    uint32_t id1;
    uint32_t id2;
    sinxos_layer_t * layer;
    size_t dsc_size;
    void * user_data;
}sinxos_draw_dsc_base_t;

struct _sinxos_draw_line_dsc_t;
typedef struct _sinxos_draw_line_dsc_t sinxos_draw_line_dsc_t;

struct _sinxos_draw_image_dsc_t;
typedef struct _sinxos_draw_image_dsc_t sinxos_draw_image_dsc_t;

struct _sinxos_grad_dsc_t;
typedef struct _sinxos_grad_dsc_t sinxos_grad_dsc_t;

struct _sinxos_obj_style_t;
typedef struct _sinxos_obj_style_t sinxos_obj_style_t;


enum _sinxos_blend_mode_t;
typedef uint8_t sinxos_blend_mode_t;

enum _sinxos_text_decor_t;
typedef uint8_t sinxos_text_decor_t;

enum _sinxos_style_prop_t;
typedef uint8_t sinxos_style_prop_t;


// struct _sinxos_indev_t;
// typedef struct _sinxos_indev_t sinxos_indev_t;

struct _sinxos_event_t;
typedef struct _sinxos_event_t sinxos_event_t;

struct _sinxos_theme_t;
typedef struct _sinxos_theme_t sinxos_theme_t;

struct _sinxos_anim_t;
typedef struct _sinxos_anim_t sinxos_anim_t;

struct _sinxos_font_t;
typedef struct _sinxos_font_t sinxos_font_t;

struct _sinxos_image_decoder_t;
typedef struct _sinxos_image_decoder_t sinxos_image_decoder_t;

struct _sinxos_property_t;
typedef struct _sinxos_property_t sinxos_property_t;



#ifdef __cplusplus
} /*extern "C"*/
#endif
