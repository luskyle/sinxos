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
#include "sinxos/gui/core/ltd-obj.h"

typedef struct {
    ltd_obj_t obj;
    ltd_obj_t * tile_act;
} ltd_tileview_t;

typedef struct {
    ltd_obj_t obj;
    ltd_dir_t dir;
} ltd_tileview_tile_t;

extern const ltd_obj_class_t ltd_tileview_class;
extern const ltd_obj_class_t ltd_tileview_tile_class;


/**
 * Create a Tileview object
 * @param parent pointer to an object, it will be the parent of the new tileview
 * @return pointer to the created tileview
 */
ltd_obj_t * ltd_tileview_create(ltd_obj_t * parent);

ltd_obj_t * ltd_tileview_add_tile(ltd_obj_t * tv, uint8_t col_id, uint8_t row_id, ltd_dir_t dir);

void ltd_tileview_set_tile(ltd_obj_t * tv, ltd_obj_t * tile_obj, ltd_anim_enable_t anim_en);

void ltd_tileview_set_tile_by_index(ltd_obj_t * tv, uint32_t col_id, uint32_t row_id, ltd_anim_enable_t anim_en);

ltd_obj_t * ltd_tileview_get_tile_active(ltd_obj_t * obj);

#ifdef __cplusplus
} /*extern "C"*/
#endif
