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


#include "sinxos/stdint.h"
#include "sinxos/stdbool.h"
#include "sinxos/gui/core/misc/ltd-color.h"

typedef enum {
    LTD_PALETTE_RED,
    LTD_PALETTE_PINK,
    LTD_PALETTE_PURPLE,
    LTD_PALETTE_DEEP_PURPLE,
    LTD_PALETTE_INDIGO,
    LTD_PALETTE_BLUE,
    LTD_PALETTE_LIGHT_BLUE,
    LTD_PALETTE_CYAN,
    LTD_PALETTE_TEAL,
    LTD_PALETTE_GREEN,
    LTD_PALETTE_LIGHT_GREEN,
    LTD_PALETTE_LIME,
    LTD_PALETTE_YELLOW,
    LTD_PALETTE_AMBER,
    LTD_PALETTE_ORANGE,
    LTD_PALETTE_DEEP_ORANGE,
    LTD_PALETTE_BROWN,
    LTD_PALETTE_BLUE_GREY,
    LTD_PALETTE_GREY,
    _LTD_PALETTE_LAST,
    LTD_PALETTE_NONE = 0xff,
} ltd_palette_t;


/*Source: https://vuetifyjs.com/en/styles/colors/#material-colors*/

ltd_color_t ltd_palette_main(ltd_palette_t p);
ltd_color_t ltd_palette_lighten(ltd_palette_t p, uint8_t lvl);
ltd_color_t ltd_palette_darken(ltd_palette_t p, uint8_t lvl);


#ifdef __cplusplus
} /*extern "C"*/
#endif
