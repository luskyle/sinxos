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
#include "sinxos/gui/core/draw/ltd-image-decoder.h"


#ifdef CONFIG_USE_BIN_DECODER

void ltd_bin_decoder_init(void);

bool ltd_bin_decoder_info(ltd_image_decoder_t * decoder, const void * src, ltd_image_header_t * header);

bool ltd_bin_decoder_get_area(ltd_image_decoder_t * decoder, ltd_image_decoder_dsc_t * dsc, const ltd_area_t * full_area, ltd_area_t * decoded_area);

bool ltd_bin_decoder_open(ltd_image_decoder_t * decoder, ltd_image_decoder_dsc_t * dsc);

void ltd_bin_decoder_close(ltd_image_decoder_t * decoder, ltd_image_decoder_dsc_t * dsc);

#endif /*CONFIG_USE_BIN_DECODER*/

#ifdef __cplusplus
} /*extern "C"*/
#endif
