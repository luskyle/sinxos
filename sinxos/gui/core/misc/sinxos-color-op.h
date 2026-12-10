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


#include "sinxos/assert.h"
#include "sinxos/stdint.h"
#include "sinxos/gui/core/misc/ltd-color.h"
#include "sinxos/math/math.h"


struct _ltd_color_filter_dsc_t;

typedef ltd_color_t (*ltd_color_filter_cb_t)(const struct _ltd_color_filter_dsc_t *, ltd_color_t, ltd_opa_t);

typedef struct _ltd_color_filter_dsc_t {
    ltd_color_filter_cb_t filter_cb;
    void * user_data;
} ltd_color_filter_dsc_t;


/**
 * Mix two colors with a given ratio.
 * @param c1 the first color to mix (usually the foreground)
 * @param c2 the second color to mix (usually the background)
 * @param mix The ratio of the colors. 0: full `c2`, 255: full `c1`, 127: half `c1` and half`c2`
 * @return the mixed color
 */
static inline ltd_color_t ltd_color_mix(ltd_color_t c1, ltd_color_t c2, uint8_t mix)
{
    ltd_color_t ret;

    ret.red = UDIV255((uint16_t)c1.red * mix + c2.red * (255 - mix) + CONFIG_COLOR_MIX_ROUND_OFS);
    ret.green = UDIV255((uint16_t)c1.green * mix + c2.green * (255 - mix) + CONFIG_COLOR_MIX_ROUND_OFS);
    ret.blue = UDIV255((uint16_t)c1.blue * mix + c2.blue * (255 - mix) + CONFIG_COLOR_MIX_ROUND_OFS);
    return ret;
}


static inline ltd_color32_t ltd_color_mix32(ltd_color32_t fg, ltd_color32_t bg)
{
    if(fg.alpha >= LTD_OPA_MAX) {
        fg.alpha = bg.alpha;
        return fg;
    }
    if(fg.alpha <= LTD_OPA_MIN) {
        return bg;
    }
    bg.red = (uint32_t)((uint32_t)fg.red * fg.alpha + (uint32_t)bg.red * (255 - fg.alpha)) >> 8;
    bg.green = (uint32_t)((uint32_t)fg.green * fg.alpha + (uint32_t)bg.green * (255 - fg.alpha)) >> 8;
    bg.blue = (uint32_t)((uint32_t)fg.blue * fg.alpha + (uint32_t)bg.blue * (255 - fg.alpha)) >> 8;
    return bg;
}

/**
 * Get the brightness of a color
 * @param color a color
 * @return the brightness [0..255]
 */
static inline uint8_t ltd_color_brightness(ltd_color_t c)
{
    uint16_t bright = (uint16_t)(3u * c.red + c.green + 4u * c.blue);
    return (uint8_t)(bright >> 3);
}

static inline void ltd_color_filter_dsc_init(ltd_color_filter_dsc_t * dsc, ltd_color_filter_cb_t cb)
{
    dsc->filter_cb = cb;
}

#ifdef __cplusplus
} /*extern "C"*/
#endif
