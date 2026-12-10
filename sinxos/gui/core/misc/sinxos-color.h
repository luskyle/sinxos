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
#include "sinxos/gui/core/misc/sinxos-gui-types.h"
#include "sinxos/assert.h"
#include "sinxos/stdint.h"
#include "sinxos/stdbool.h"
#include "sinxos/math/math.h"
#include "sinxos/string.h"
#include "sinxos/log/sinxos-log.h"


#if CONFIG_COLOR_DEPTH_16
#define _SINXOS_COLOR_NATIVE_WITH_ALPHA_SIZE 3
#elif defined (CONFIG_COLOR_DEPTH_24)
#define _SINXOS_COLOR_NATIVE_WITH_ALPHA_SIZE 4
#elif defined (CONFIG_COLOR_DEPTH_32)
#define _SINXOS_COLOR_NATIVE_WITH_ALPHA_SIZE 4
#endif

/**
 * Opacity percentages.
 */

enum _sinxos_opa_t {
    SINXOS_OPA_TRANSP = 0,
    SINXOS_OPA_0      = 0,
    SINXOS_OPA_10     = 25,
    SINXOS_OPA_20     = 51,
    SINXOS_OPA_30     = 76,
    SINXOS_OPA_40     = 102,
    SINXOS_OPA_50     = 127,
    SINXOS_OPA_60     = 153,
    SINXOS_OPA_70     = 178,
    SINXOS_OPA_80     = 204,
    SINXOS_OPA_90     = 229,
    SINXOS_OPA_100    = 255,
    SINXOS_OPA_COVER  = 255,
};

typedef uint8_t sinxos_opa_t;

#define SINXOS_OPA_MIN 2    /*Opacities below this will be transparent*/
#define SINXOS_OPA_MAX 253  /*Opacities above this will fully cover*/

#define SINXOS_COLOR_FORMAT_GET_BPP(cf) (       \
                                            (cf) == SINXOS_COLOR_FORMAT_I1 ? 1 :        \
                                            (cf) == SINXOS_COLOR_FORMAT_A1 ? 1 :        \
                                            (cf) == SINXOS_COLOR_FORMAT_I2 ? 2 :        \
                                            (cf) == SINXOS_COLOR_FORMAT_A2 ? 2 :        \
                                            (cf) == SINXOS_COLOR_FORMAT_I4 ? 4 :        \
                                            (cf) == SINXOS_COLOR_FORMAT_A4 ? 4 :        \
                                            (cf) == SINXOS_COLOR_FORMAT_L8 ? 8 :        \
                                            (cf) == SINXOS_COLOR_FORMAT_A8 ? 8 :        \
                                            (cf) == SINXOS_COLOR_FORMAT_I8 ? 8 :        \
                                            (cf) == SINXOS_COLOR_FORMAT_RGB565 ? 16 :   \
                                            (cf) == SINXOS_COLOR_FORMAT_RGB565A8 ? 24 : \
                                            (cf) == SINXOS_COLOR_FORMAT_RGB888 ? 24 :   \
                                            (cf) == SINXOS_COLOR_FORMAT_ARGB8888 ? 32 : \
                                            (cf) == SINXOS_COLOR_FORMAT_XRGB8888 ? 32 : \
                                            0                                       \
                                    )

/**********************
 *      TYPEDEFS
 **********************/

typedef struct {
    uint8_t blue;
    uint8_t green;
    uint8_t red;
} sinxos_color_t;

typedef struct {
    uint16_t blue : 5;
    uint16_t green : 6;
    uint16_t red : 5;
} sinxos_color16_t;

typedef struct {
    uint8_t blue;
    uint8_t green;
    uint8_t red;
    uint8_t alpha;
} sinxos_color32_t;

typedef struct {
    uint16_t h;
    uint8_t s;
    uint8_t v;
} sinxos_color_hsv_t;

enum _sinxos_color_format_t {
    SINXOS_COLOR_FORMAT_UNKNOWN           = 0,

    SINXOS_COLOR_FORMAT_RAW               = 0x01,
    SINXOS_COLOR_FORMAT_RAW_ALPHA         = 0x02,

    /*<=1 byte (+alpha) formats*/
    SINXOS_COLOR_FORMAT_L8                = 0x06,
    SINXOS_COLOR_FORMAT_I1                = 0x07,
    SINXOS_COLOR_FORMAT_I2                = 0x08,
    SINXOS_COLOR_FORMAT_I4                = 0x09,
    SINXOS_COLOR_FORMAT_I8                = 0x0A,
    SINXOS_COLOR_FORMAT_A8                = 0x0E,

    /*2 byte (+alpha) formats*/
    SINXOS_COLOR_FORMAT_RGB565            = 0x12,
    SINXOS_COLOR_FORMAT_RGB565A8          = 0x14    /**< Color array followed by Alpha array*/,

    /*3 byte (+alpha) formats*/
    SINXOS_COLOR_FORMAT_RGB888            = 0x0F,
    SINXOS_COLOR_FORMAT_ARGB8888          = 0x10,
    SINXOS_COLOR_FORMAT_XRGB8888          = 0x11,

    /*Formats not supported by software renderer but kept here so GPU can use it*/
    SINXOS_COLOR_FORMAT_A1                = 0x0B,
    SINXOS_COLOR_FORMAT_A2                = 0x0C,
    SINXOS_COLOR_FORMAT_A4                = 0x0D,

    /* reference to https://wiki.videolan.org/YUV/ */
    /*YUV planar formats*/
    SINXOS_COLOR_FORMAT_YUV_START         = 0x20,
    SINXOS_COLOR_FORMAT_I420              = SINXOS_COLOR_FORMAT_YUV_START,  /*YUV420 planar(3 plane)*/
    SINXOS_COLOR_FORMAT_I422              = 0x21,  /*YUV422 planar(3 plane)*/
    SINXOS_COLOR_FORMAT_I444              = 0x22,  /*YUV444 planar(3 plane)*/
    SINXOS_COLOR_FORMAT_I400              = 0x23,  /*YUV400 no chroma channel*/
    SINXOS_COLOR_FORMAT_NV21              = 0x24,  /*YUV420 planar(2 plane), UV plane in 'V, U, V, U'*/
    SINXOS_COLOR_FORMAT_NV12              = 0x25,  /*YUV420 planar(2 plane), UV plane in 'U, V, U, V'*/

    /*YUV packed formats*/
    SINXOS_COLOR_FORMAT_YUY2              = 0x26,  /*YUV422 packed like 'Y U Y V'*/
    SINXOS_COLOR_FORMAT_UYVY              = 0x27,  /*YUV422 packed like 'U Y V Y'*/

    SINXOS_COLOR_FORMAT_YUV_END           = SINXOS_COLOR_FORMAT_UYVY,

    /*Color formats*/
#ifdef CONFIG_COLOR_DEPTH_8
    SINXOS_COLOR_FORMAT_NATIVE            = SINXOS_COLOR_FORMAT_L8,
#elif defined (CONFIG_COLOR_DEPTH_16)
    SINXOS_COLOR_FORMAT_NATIVE            = SINXOS_COLOR_FORMAT_RGB565,
    SINXOS_COLOR_FORMAT_NATIVE_WITH_ALPHA = SINXOS_COLOR_FORMAT_RGB565A8,
#elif defined (CONFIG_COLOR_DEPTH_24)
    SINXOS_COLOR_FORMAT_NATIVE            = SINXOS_COLOR_FORMAT_RGB888,
    SINXOS_COLOR_FORMAT_NATIVE_WITH_ALPHA = SINXOS_COLOR_FORMAT_ARGB8888,
#elif defined (CONFIG_COLOR_DEPTH_32)
    SINXOS_COLOR_FORMAT_NATIVE            = SINXOS_COLOR_FORMAT_XRGB8888,
    SINXOS_COLOR_FORMAT_NATIVE_WITH_ALPHA = SINXOS_COLOR_FORMAT_ARGB8888,
#endif
};

typedef uint8_t sinxos_color_format_t;

#define SINXOS_COLOR_FORMAT_IS_ALPHA_ONLY(cf) ((cf) >= SINXOS_COLOR_FORMAT_A1 && (cf) <= SINXOS_COLOR_FORMAT_A8)
#define SINXOS_COLOR_FORMAT_IS_INDEXED(cf) ((cf) >= SINXOS_COLOR_FORMAT_I1 && (cf) <= SINXOS_COLOR_FORMAT_I8)
#define SINXOS_COLOR_FORMAT_IS_YUV(cf)  ((cf) >= SINXOS_COLOR_FORMAT_YUV_START && (cf) <= SINXOS_COLOR_FORMAT_YUV_END)
#define SINXOS_COLOR_INDEXED_PALETTE_SIZE(cf) ((cf) == SINXOS_COLOR_FORMAT_I1 ? 2 :\
                                            (cf) == SINXOS_COLOR_FORMAT_I2 ? 4 :\
                                            (cf) == SINXOS_COLOR_FORMAT_I4 ? 16 :\
                                            (cf) == SINXOS_COLOR_FORMAT_I8 ? 256 : 0)

/**********************
 * MACROS
 **********************/

#define SINXOS_COLOR_MAKE(r8, g8, b8) {b8, g8, r8}
#define SINXOS_OPA_MIX2(a1, a2) (((int32_t)(a1) * (a2)) >> 8)
#define SINXOS_OPA_MIX3(a1, a2, a3) (((int32_t)(a1) * (a2) * (a3)) >> 16)

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Get the pixel size of a color format in bits, bpp
 * @param src_cf    a color format (`LV_COLOR_FORMAT_...`)
 * @return          the pixel size in bits
 */
uint8_t sinxos_color_format_get_bpp(sinxos_color_format_t cf);

/**
 * Get the pixel size of a color format in bytes
 * @param src_cf    a color format (`LV_COLOR_FORMAT_...`)
 * @return          the pixel size in bytes
 */
static inline uint8_t sinxos_color_format_get_size(sinxos_color_format_t cf)
{
    return (sinxos_color_format_get_bpp(cf) + 7) >> 3;
}

/**
 * Check if a color format has alpha channel or not
 * @param src_cf    a color format (`LV_COLOR_FORMAT_...`)
 * @return          true: has alpha channel; false: doesn't have alpha channel
 */
bool sinxos_color_format_has_alpha(sinxos_color_format_t src_cf);

/**
 * Create an ARGB8888 color from RGB888 + alpha
 * @param color     an RGB888 color
 * @param opa       the alpha value
 * @return          the ARGB8888 color
 */
sinxos_color32_t sinxos_color_to_32(sinxos_color_t color, sinxos_opa_t opa);

/**
 * Convert an RGB888 color to an integer
 * @param c     an RGB888 color
 * @return      `c` as an integer
 */
static inline uint32_t sinxos_color_to_int(sinxos_color_t c)
{
    uint8_t * tmp = (uint8_t *) &c;
    return tmp[0] + (tmp[1] << 8) + (tmp[2] << 16);
}

/**
 * Check if two RGB888 color are equal
 * @param c1    the first color
 * @param c2    the second color
 * @return      true: equal
 */
static inline bool sinxos_color_eq(sinxos_color_t c1, sinxos_color_t c2)
{
    return sinxos_color_to_int(c1) == sinxos_color_to_int(c2);
}

/**
 * Check if two ARGB8888 color are equal
 * @param c1    the first color
 * @param c2    the second color
 * @return      true: equal
 */
static inline bool sinxos_color32_eq(sinxos_color32_t c1, sinxos_color32_t c2)
{
    return *((uint32_t *)&c1) == *((uint32_t *)&c2);
}

/**
 * Create a color from 0x000000..0xffffff input
 * @param c     the hex input
 * @return      the color
 */
static inline sinxos_color_t sinxos_get_color_from_hex(uint32_t c)
{
    sinxos_color_t ret;
    ret.red = (c >> 16) & 0xff;
    ret.green = (c >> 8) & 0xff;
    ret.blue = (c >> 0) & 0xff;
    return ret;
}

/**
 * Create an RGB888 color
 * @param r     the red channel (0..255)
 * @param g     the green channel (0..255)
 * @param b     the blue channel (0..255)
 * @return      the color
 */
static inline sinxos_color_t sinxos_color_make(uint8_t r, uint8_t g, uint8_t b)
{
    sinxos_color_t ret;
    ret.red = r;
    ret.green = g;
    ret.blue = b;
    return ret;
}

static inline sinxos_color_t sinxos_color_make_from_rgb_string(char* rgb)
{
    strlist* rgblist = strsplit(rgb, ",");

    if(rgblist->size == 3)
    {
        int r = str2int(rgblist->data[0]);
        int g = str2int(rgblist->data[1]);
        int b = str2int(rgblist->data[2]);
        return sinxos_color_make(r, g, b);
    }
    else
    {
        SINXOS_LOG_WARN("Invalid RGB string: %s", rgb);
        return sinxos_color_make(0, 0, 0); // Return black color on error
    }
}

/**
 * Create an ARGB8888 color
 * @param r     the red channel (0..255)
 * @param g     the green channel (0..255)
 * @param b     the blue channel (0..255)
 * @param a     the alpha channel (0..255)
 * @return      the color
 */
static inline sinxos_color32_t sinxos_color32_make(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    sinxos_color32_t ret;
    ret.red = r;
    ret.green = g;
    ret.blue = b;
    ret.alpha = a;
    return ret;
}

/**
 * Create a color from 0x000..0xfff input
 * @param c     the hex input (e.g. 0x123 will be 0x112233)
 * @return      the color
 */
static inline sinxos_color_t sinxos_get_color_from_hex3(uint32_t c)
{
    return sinxos_color_make((uint8_t)(((c >> 4) & 0xF0) | ((c >> 8) & 0xF)), (uint8_t)((c & 0xF0) | ((c & 0xF0) >> 4)),
                            (uint8_t)((c & 0xF) | ((c & 0xF) << 4)));
}

/**
 * Convert am RGB888 color to RGB565 stored in `uint16_t`
 * @param color     and RGB888 color
 * @return          `color` as RGB565 on `uin16_t`
 */
uint16_t sinxos_color_to_u16(sinxos_color_t color);

/**
 * Convert am RGB888 color to XRGB8888 stored in `uint32_t`
 * @param color     and RGB888 color
 * @return          `color` as XRGB8888 on `uin32_t` (the alpha channel is always set to 0xFF)
 */
uint32_t sinxos_color_to_u32(sinxos_color_t color);

/**
 * Mix two RGB565 colors
 * @param c1        the first color (typically the foreground color)
 * @param c2        the second color  (typically the background color)
 * @param mix       0..255, or SINXOS_OPA_0/10/20...
 * @return          mix == 0: c2
 *                  mix == 255: c1
 *                  mix == 128: 0.5 x c1 + 0.5 x c2
 */
static inline uint16_t sinxos_color_16_16_mix(uint16_t c1, uint16_t c2, uint8_t mix)
{
    if(mix == 255) return c1;
    if(mix == 0) return c2;

    uint16_t ret;

    /* Source: https://stackoverflow.com/a/50012418/1999969*/
    mix = (uint32_t)((uint32_t)mix + 4) >> 3;

    /*0x7E0F81F = 0b00000111111000001111100000011111*/
    uint32_t bg = (uint32_t)(c2 | ((uint32_t)c2 << 16)) & 0x7E0F81F;
    uint32_t fg = (uint32_t)(c1 | ((uint32_t)c1 << 16)) & 0x7E0F81F;
    uint32_t result = ((((fg - bg) * mix) >> 5) + bg) & 0x7E0F81F;
    ret = (uint16_t)(result >> 16) | result;

    return ret;
}

/**
 * Mix white to a color
 * @param c     the base color
 * @param lvl   the intensity of white (0: no change, 255: fully white)
 * @return      the mixed color
 */
sinxos_color_t sinxos_color_lighten(sinxos_color_t c, sinxos_opa_t lvl);

/**
 * Mix black to a color
 * @param c     the base color
 * @param lvl   the intensity of black (0: no change, 255: fully black)
 * @return      the mixed color
 */
sinxos_color_t sinxos_color_darken(sinxos_color_t c, sinxos_opa_t lvl);

/**
 * Convert a HSV color to RGB
 * @param h hue [0..359]
 * @param s saturation [0..100]
 * @param v value [0..100]
 * @return the given RGB color in RGB (with CONFIG_COLOR_DEPTH depth)
 */
sinxos_color_t sinxos_color_hsv_to_rgb(uint16_t h, uint8_t s, uint8_t v);

/**
 * Convert a 32-bit RGB color to HSV
 * @param r8 8-bit red
 * @param g8 8-bit green
 * @param b8 8-bit blue
 * @return the given RGB color in HSV
 */
sinxos_color_hsv_t sinxos_color_rgb_to_hsv(uint8_t r8, uint8_t g8, uint8_t b8);

/**
 * Convert a color to HSV
 * @param color color
 * @return the given color in HSV
 */
sinxos_color_hsv_t sinxos_color_to_hsv(sinxos_color_t color);

/*Source: https://vuetifyjs.com/en/styles/colors/#material-colors*/

/**
 * A helper for white color
 * @return      a white color
 */
static inline sinxos_color_t sinxos_color_white(void)
{
    return sinxos_color_make(0xff, 0xff, 0xff);
}

/**
 * A helper for black color
 * @return      a black color
 */
static inline sinxos_color_t sinxos_color_black(void)
{
    return sinxos_color_make(0x00, 0x00, 0x00);
}

static inline void sinxos_color_premultiply(sinxos_color32_t * c)
{
    c->red = SINXOS_OPA_MIX2(c->red, c->alpha);
    c->green = SINXOS_OPA_MIX2(c->green, c->alpha);
    c->blue = SINXOS_OPA_MIX2(c->blue, c->alpha);
}

static inline void sinxos_color16_premultiply(sinxos_color16_t * c, sinxos_opa_t a)
{
    c->red = SINXOS_OPA_MIX2(c->red, a);
    c->green = SINXOS_OPA_MIX2(c->green, a);
    c->blue = SINXOS_OPA_MIX2(c->blue, a);
}


#include "sinxos-palette.h"
#include "sinxos-color-op.h"

 extern const sinxos_color_filter_dsc_t sinxos_color_filter_shade;

#ifdef __cplusplus
} /*extern "C"*/
#endif
