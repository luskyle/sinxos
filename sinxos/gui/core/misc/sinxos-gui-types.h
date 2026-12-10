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


#include "sinxos/gui/ltd-gui.h"
#include "sinxos/sys/types.h"


#ifdef CONFIG_HAVE_FLOAT
typedef float ltd_value_precise_t;
#else
typedef int32_t ltd_value_precise_t;
#endif


struct _ltd_obj_t;
typedef struct _ltd_obj_t ltd_obj_t;

typedef uint16_t ltd_state_t;
typedef uint32_t ltd_part_t;
typedef uint32_t ltd_obj_flag_t;

struct _ltd_obj_class_t;
typedef struct _ltd_obj_class_t ltd_obj_class_t;

struct _ltd_group_t;
typedef struct _ltd_group_t ltd_group_t;

typedef uint8_t ltd_key_t;

struct _ltd_display_t;
typedef struct _ltd_display_t ltd_display_t;

struct _ltd_layer_t;
typedef struct _ltd_layer_t ltd_layer_t;

struct _ltd_draw_unit_t;
typedef struct _ltd_draw_unit_t ltd_draw_unit_t;

struct _ltd_draw_task_t;
typedef struct _ltd_draw_task_t ltd_draw_task_t;


typedef struct _ltd_draw_dsc_base_t {
    ltd_obj_t * obj;
    uint32_t part;
    uint32_t id1;
    uint32_t id2;
    ltd_layer_t * layer;
    size_t dsc_size;
    void * user_data;
}ltd_draw_dsc_base_t;

struct _ltd_draw_line_dsc_t;
typedef struct _ltd_draw_line_dsc_t ltd_draw_line_dsc_t;

struct _ltd_draw_image_dsc_t;
typedef struct _ltd_draw_image_dsc_t ltd_draw_image_dsc_t;

struct _ltd_grad_dsc_t;
typedef struct _ltd_grad_dsc_t ltd_grad_dsc_t;

struct _ltd_obj_style_t;
typedef struct _ltd_obj_style_t ltd_obj_style_t;


enum _ltd_blend_mode_t;
typedef uint8_t ltd_blend_mode_t;

enum _ltd_text_decor_t;
typedef uint8_t ltd_text_decor_t;

enum _ltd_style_prop_t;
typedef uint8_t ltd_style_prop_t;


// struct _ltd_indev_t;
// typedef struct _ltd_indev_t ltd_indev_t;

struct _ltd_event_t;
typedef struct _ltd_event_t ltd_event_t;

struct _ltd_theme_t;
typedef struct _ltd_theme_t ltd_theme_t;

struct _ltd_anim_t;
typedef struct _ltd_anim_t ltd_anim_t;

struct _ltd_font_t;
typedef struct _ltd_font_t ltd_font_t;

struct _ltd_image_decoder_t;
typedef struct _ltd_image_decoder_t ltd_image_decoder_t;

struct _ltd_property_t;
typedef struct _ltd_property_t ltd_property_t;



#ifdef __cplusplus
} /*extern "C"*/
#endif
