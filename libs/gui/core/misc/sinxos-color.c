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

#include "sinxos/gui/core/misc/sinxos-color.h"
#include "sinxos/log/sinxos-log.h"


static sinxos_color_t sinxos_color_filter_shade_cb(const sinxos_color_filter_dsc_t * dsc, sinxos_color_t c, sinxos_opa_t opa);


const sinxos_color_filter_dsc_t sinxos_color_filter_shade = {.filter_cb = sinxos_color_filter_shade_cb};


uint8_t sinxos_color_format_get_bpp(sinxos_color_format_t cf)
{
    switch(cf) {
        case SINXOS_COLOR_FORMAT_I1:
        case SINXOS_COLOR_FORMAT_A1:
            return 1;
        case SINXOS_COLOR_FORMAT_I2:
        case SINXOS_COLOR_FORMAT_A2:
            return 2;
        case SINXOS_COLOR_FORMAT_I4:
        case SINXOS_COLOR_FORMAT_A4:
            return 4;
        case SINXOS_COLOR_FORMAT_L8:
        case SINXOS_COLOR_FORMAT_A8:
        case SINXOS_COLOR_FORMAT_I8:
            return 8;
        case SINXOS_COLOR_FORMAT_RGB565:
            return 16;

        case SINXOS_COLOR_FORMAT_RGB565A8:
        case SINXOS_COLOR_FORMAT_RGB888:
            return 24;
        case SINXOS_COLOR_FORMAT_ARGB8888:
        case SINXOS_COLOR_FORMAT_XRGB8888:
            return 32;

        case SINXOS_COLOR_FORMAT_UNKNOWN:
        default:
            return 0;
    }
}

bool sinxos_color_format_has_alpha(sinxos_color_format_t cf)
{
    switch(cf) {
        case SINXOS_COLOR_FORMAT_A1:
        case SINXOS_COLOR_FORMAT_A2:
        case SINXOS_COLOR_FORMAT_A4:
        case SINXOS_COLOR_FORMAT_A8:
        case SINXOS_COLOR_FORMAT_I1:
        case SINXOS_COLOR_FORMAT_I2:
        case SINXOS_COLOR_FORMAT_I4:
        case SINXOS_COLOR_FORMAT_I8:
        case SINXOS_COLOR_FORMAT_RGB565A8:
        case SINXOS_COLOR_FORMAT_ARGB8888:
            return true;
        default:
            return false;
    }
}

sinxos_color32_t sinxos_color_to_32(sinxos_color_t color, sinxos_opa_t opa)
{
    sinxos_color32_t c32;
    c32.red = color.red;
    c32.green = color.green;
    c32.blue = color.blue;
    c32.alpha = opa;
    return c32;
}

uint16_t sinxos_color_to_u16(sinxos_color_t color)
{
    return ((color.red & 0xF8) << 8) + ((color.green & 0xFC) << 3) + ((color.blue & 0xF8) >> 3);
}

uint32_t sinxos_color_to_u32(sinxos_color_t color)
{
    return (uint32_t)((uint32_t)0xff << 24) + (color.red << 16) + (color.green << 8) + (color.blue);
}

sinxos_color_t sinxos_color_lighten(sinxos_color_t c, sinxos_opa_t lvl)
{

    return sinxos_color_mix(sinxos_color_white(), c, lvl);
}

sinxos_color_t sinxos_color_darken(sinxos_color_t c, sinxos_opa_t lvl)
{
    return sinxos_color_mix(sinxos_color_black(), c, lvl);
}

sinxos_color_t sinxos_color_hsv_to_rgb(uint16_t h, uint8_t s, uint8_t v)
{
    h = (uint32_t)((uint32_t)h * 255) / 360;
    s = (uint16_t)((uint16_t)s * 255) / 100;
    v = (uint16_t)((uint16_t)v * 255) / 100;

    uint8_t r, g, b;

    uint8_t region, remainder, p, q, t;

    if(s == 0) {
        return sinxos_color_make(v, v, v);
    }

    region    = h / 43;
    remainder = (h - (region * 43)) * 6;

    p = (v * (255 - s)) >> 8;
    q = (v * (255 - ((s * remainder) >> 8))) >> 8;
    t = (v * (255 - ((s * (255 - remainder)) >> 8))) >> 8;

    switch(region) {
        case 0:
            r = v;
            g = t;
            b = p;
            break;
        case 1:
            r = q;
            g = v;
            b = p;
            break;
        case 2:
            r = p;
            g = v;
            b = t;
            break;
        case 3:
            r = p;
            g = q;
            b = v;
            break;
        case 4:
            r = t;
            g = p;
            b = v;
            break;
        default:
            r = v;
            g = p;
            b = q;
            break;
    }

    sinxos_color_t result = sinxos_color_make(r, g, b);
    return result;
}

sinxos_color_hsv_t sinxos_color_rgb_to_hsv(uint8_t r8, uint8_t g8, uint8_t b8)
{
    uint16_t r = ((uint32_t)r8 << 10) / 255;
    uint16_t g = ((uint32_t)g8 << 10) / 255;
    uint16_t b = ((uint32_t)b8 << 10) / 255;

    uint16_t rgbMin = r < g ? (r < b ? r : b) : (g < b ? g : b);
    uint16_t rgbMax = r > g ? (r > b ? r : b) : (g > b ? g : b);

    sinxos_color_hsv_t hsv;

    // https://en.wikipedia.org/wiki/HSL_and_HSV#Lightness
    hsv.v = (100 * rgbMax) >> 10;

    int32_t delta = rgbMax - rgbMin;
    if(delta < 3) {
        hsv.h = 0;
        hsv.s = 0;
        return hsv;
    }

    // https://en.wikipedia.org/wiki/HSL_and_HSV#Saturation
    hsv.s = 100 * delta / rgbMax;
    if(hsv.s < 3) {
        hsv.h = 0;
        return hsv;
    }

    // https://en.wikipedia.org/wiki/HSL_and_HSV#Hue_and_chroma
    int32_t h;
    if(rgbMax == r)
        h = (((g - b) << 10) / delta) + (g < b ? (6 << 10) : 0); // between yellow & magenta
    else if(rgbMax == g)
        h = (((b - r) << 10) / delta) + (2 << 10); // between cyan & yellow
    else if(rgbMax == b)
        h = (((r - g) << 10) / delta) + (4 << 10); // between magenta & cyan
    else
        h = 0;
    h *= 60;
    h >>= 10;
    if(h < 0) h += 360;

    hsv.h = h;
    return hsv;
}

/**
 * Convert a color to HSV
 * @param color color
 * @return the given color in HSV
 */
sinxos_color_hsv_t sinxos_color_to_hsv(sinxos_color_t c)
{
    return sinxos_color_rgb_to_hsv(c.red, c.green, c.blue);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

/**
 * Helper function to easily create color filters
 * @param dsc       pointer to a color filter descriptor
 * @param c         the color to modify
 * @param opa       the intensity of the modification
 *                      - SINXOS_OPA_50:    do nothing
 *                      - < SINXOS_OPA_50:  darken
 *                      - SINXOS_OPA_0:     fully black
 *                      - > SINXOS_OPA_50:  lighten
 *                      - SINXOS_OPA_100:   fully white
 * @return          the modified color
 */
static sinxos_color_t sinxos_color_filter_shade_cb(const sinxos_color_filter_dsc_t * dsc, sinxos_color_t c, sinxos_opa_t opa)
{
    if(opa == SINXOS_OPA_50) return c;
    if(opa < SINXOS_OPA_50) return sinxos_color_lighten(c, (SINXOS_OPA_50 - opa) * 2);
    else return sinxos_color_darken(c, (opa - SINXOS_OPA_50 * SINXOS_OPA_50) * 2);
}
