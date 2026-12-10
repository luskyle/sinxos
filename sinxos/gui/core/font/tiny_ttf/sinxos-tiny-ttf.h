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

#ifdef CONFIG_USE_TINY_TTF


#if CONFIG_TINY_TTF_FILE_SUPPORT !=0
/* create a font from the specified file or path with the specified line height.*/
ltd_font_t * ltd_tiny_ttf_create_file(const char * path, int32_t font_size);

/* create a font from the specified file or path with the specified line height with the specified cache size.*/
ltd_font_t * ltd_tiny_ttf_create_file_ex(const char * path, int32_t font_size, size_t cache_size);
#endif

void ltd_tiny_ttf_init(void);

void ltd_tiny_ttf_deinit(void);

/* create a font from the specified data pointer with the specified line height.*/
ltd_font_t * ltd_tiny_ttf_create_data(const void * data, size_t data_size, int32_t font_size);

/* create a font from the specified data pointer with the specified line height and the specified cache size.*/
ltd_font_t * ltd_tiny_ttf_create_data_ex(const void * data, size_t data_size, int32_t font_size, size_t cache_size);

/* set the size of the font to a new font_size*/
void ltd_tiny_ttf_set_size(ltd_font_t * font, int32_t font_size);

/* destroy a font previously created with lv_tiny_ttf_create_xxxx()*/
void ltd_tiny_ttf_destroy(ltd_font_t * font);


#endif /*CONFIG_USE_TINY_TTF*/

#ifdef __cplusplus
} /*extern "C"*/
#endif
