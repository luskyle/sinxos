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
#include "sinxos/gui/core/misc/sinxos-color.h"

typedef enum {
    SINXOS_PALETTE_RED,
    SINXOS_PALETTE_PINK,
    SINXOS_PALETTE_PURPLE,
    SINXOS_PALETTE_DEEP_PURPLE,
    SINXOS_PALETTE_INDIGO,
    SINXOS_PALETTE_BLUE,
    SINXOS_PALETTE_LIGHT_BLUE,
    SINXOS_PALETTE_CYAN,
    SINXOS_PALETTE_TEAL,
    SINXOS_PALETTE_GREEN,
    SINXOS_PALETTE_LIGHT_GREEN,
    SINXOS_PALETTE_LIME,
    SINXOS_PALETTE_YELLOW,
    SINXOS_PALETTE_AMBER,
    SINXOS_PALETTE_ORANGE,
    SINXOS_PALETTE_DEEP_ORANGE,
    SINXOS_PALETTE_BROWN,
    SINXOS_PALETTE_BLUE_GREY,
    SINXOS_PALETTE_GREY,
    _SINXOS_PALETTE_LAST,
    SINXOS_PALETTE_NONE = 0xff,
} sinxos_palette_t;


/*Source: https://vuetifyjs.com/en/styles/colors/#material-colors*/

sinxos_color_t sinxos_palette_main(sinxos_palette_t p);
sinxos_color_t sinxos_palette_lighten(sinxos_palette_t p, uint8_t lvl);
sinxos_color_t sinxos_palette_darken(sinxos_palette_t p, uint8_t lvl);


#ifdef __cplusplus
} /*extern "C"*/
#endif
