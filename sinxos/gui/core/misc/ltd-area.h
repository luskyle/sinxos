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
#include "sinxos/gui/core/misc/ltd-gui-types.h"

/**
 * Represents a point on the screen.
 */
typedef struct {
    int32_t x;
    int32_t y;
} ltd_point_t;

typedef struct {
    ltd_value_precise_t x;
    ltd_value_precise_t y;
} ltd_point_precise_t;

/** Represents an area of the screen.*/
typedef struct {
    int32_t x1;
    int32_t y1;
    int32_t x2;
    int32_t y2;
} ltd_area_t;

/** Alignments*/

enum _ltd_align_t {
    LTD_ALIGN_DEFAULT = 0,
    LTD_ALIGN_TOP_LEFT,
    LTD_ALIGN_TOP_MID,
    LTD_ALIGN_TOP_RIGHT,
    LTD_ALIGN_BOTTOM_LEFT,
    LTD_ALIGN_BOTTOM_MID,
    LTD_ALIGN_BOTTOM_RIGHT,
    LTD_ALIGN_LEFT_MID,
    LTD_ALIGN_RIGHT_MID,
    LTD_ALIGN_CENTER,

    LTD_ALIGN_OUT_TOP_LEFT,
    LTD_ALIGN_OUT_TOP_MID,
    LTD_ALIGN_OUT_TOP_RIGHT,
    LTD_ALIGN_OUT_BOTTOM_LEFT,
    LTD_ALIGN_OUT_BOTTOM_MID,
    LTD_ALIGN_OUT_BOTTOM_RIGHT,
    LTD_ALIGN_OUT_LEFT_TOP,
    LTD_ALIGN_OUT_LEFT_MID,
    LTD_ALIGN_OUT_LEFT_BOTTOM,
    LTD_ALIGN_OUT_RIGHT_TOP,
    LTD_ALIGN_OUT_RIGHT_MID,
    LTD_ALIGN_OUT_RIGHT_BOTTOM,
};

typedef uint8_t ltd_align_t;


enum _lv_dir_t {
    LTD_DIR_NONE     = 0x00,
    LTD_DIR_LEFT     = (1 << 0),
    LTD_DIR_RIGHT    = (1 << 1),
    LTD_DIR_TOP      = (1 << 2),
    LTD_DIR_BOTTOM   = (1 << 3),
    LTD_DIR_HOR      = LTD_DIR_LEFT | LTD_DIR_RIGHT,
    LTD_DIR_VER      = LTD_DIR_TOP | LTD_DIR_BOTTOM,
    LTD_DIR_ALL      = LTD_DIR_HOR | LTD_DIR_VER,
};

typedef uint8_t ltd_dir_t;


typedef struct  {
    int32_t angle_prev;
    int32_t sinma;
    int32_t cosma;
} ltd_area_transform_cache_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Initialize an area
 * @param area_p pointer to an area
 * @param x1 left coordinate of the area
 * @param y1 top coordinate of the area
 * @param x2 right coordinate of the area
 * @param y2 bottom coordinate of the area
 */
void ltd_area_set(ltd_area_t * area_p, int32_t x1, int32_t y1, int32_t x2, int32_t y2);

/**
 * Copy an area
 * @param dest pointer to the destination area
 * @param src pointer to the source area
 */
inline static void ltd_area_copy(ltd_area_t * dest, const ltd_area_t * src)
{
    dest->x1 = src->x1;
    dest->y1 = src->y1;
    dest->x2 = src->x2;
    dest->y2 = src->y2;
}

/**
 * Get the width of an area
 * @param area_p pointer to an area
 * @return the width of the area (if x1 == x2 -> width = 1)
 */
static inline int32_t ltd_area_get_width(const ltd_area_t * area_p)
{
    return (int32_t)(area_p->x2 - area_p->x1 + 1);
}

/**
 * Get the height of an area
 * @param area_p pointer to an area
 * @return the height of the area (if y1 == y2 -> height = 1)
 */
static inline int32_t ltd_area_get_height(const ltd_area_t * area_p)
{
    return (int32_t)(area_p->y2 - area_p->y1 + 1);
}

/**
 * Set the width of an area
 * @param area_p pointer to an area
 * @param w the new width of the area (w == 1 makes x1 == x2)
 */
void ltd_area_set_width(ltd_area_t * area_p, int32_t w);

/**
 * Set the height of an area
 * @param area_p pointer to an area
 * @param h the new height of the area (h == 1 makes y1 == y2)
 */
void ltd_area_set_height(ltd_area_t * area_p, int32_t h);

/**
 * Set the position of an area (width and height will be kept)
 * @param area_p pointer to an area
 * @param x the new x coordinate of the area
 * @param y the new y coordinate of the area
 */
void _ltd_area_set_pos(ltd_area_t * area_p, int32_t x, int32_t y);

/**
 * Return with area of an area (x * y)
 * @param area_p pointer to an area
 * @return size of area
 */
uint32_t ltd_area_get_size(const ltd_area_t * area_p);

void ltd_area_increase(ltd_area_t * area, int32_t w_extra, int32_t h_extra);

void ltd_area_move(ltd_area_t * area, int32_t x_ofs, int32_t y_ofs);

/**
 * Get the common parts of two areas
 * @param res_p pointer to an area, the result will be stored her
 * @param a1_p pointer to the first area
 * @param a2_p pointer to the second area
 * @return false: the two area has NO common parts, res_p is invalid
 */
bool _ltd_area_intersect(ltd_area_t * res_p, const ltd_area_t * a1_p, const ltd_area_t * a2_p);

/**
 * Get resulting sub areas after removing the common parts of two areas from the first area
 * @param res_p pointer to an array of areas with a count of 4, the resulting areas will be stored here
 * @param a1_p pointer to the first area
 * @param a2_p pointer to the second area
 * @return number of results (max 4) or -1 if no intersect
 */
int8_t _ltd_area_diff(ltd_area_t res_p[], const ltd_area_t * a1_p, const ltd_area_t * a2_p);

/**
 * Join two areas into a third which involves the other two
 * @param a_res_p pointer to an area, the result will be stored here
 * @param a1_p pointer to the first area
 * @param a2_p pointer to the second area
 */
void _ltd_area_join(ltd_area_t * a_res_p, const ltd_area_t * a1_p, const ltd_area_t * a2_p);

/**
 * Check if a point is on an area
 * @param a_p pointer to an area
 * @param p_p pointer to a point
 * @param radius radius of area (e.g. for rounded rectangle)
 * @return false:the point is out of the area
 */
bool _ltd_area_is_point_on(const ltd_area_t * a_p, const ltd_point_t * p_p, int32_t radius);

/**
 * Check if two area has common parts
 * @param a1_p pointer to an area.
 * @param a2_p pointer to an other area
 * @return false: a1_p and a2_p has no common parts
 */
bool _ltd_area_is_on(const ltd_area_t * a1_p, const ltd_area_t * a2_p);

/**
 * Check if an area is fully on an other
 * @param ain_p pointer to an area which could be in 'aholder_p'
 * @param aholder_p pointer to an area which could involve 'ain_p'
 * @param radius radius of `aholder_p` (e.g. for rounded rectangle)
 * @return true: `ain_p` is fully inside `aholder_p`
 */
bool _ltd_area_is_in(const ltd_area_t * ain_p, const ltd_area_t * aholder_p, int32_t radius);

/**
 * Check if an area is fully out of an other
 * @param aout_p pointer to an area which could be in 'aholder_p'
 * @param aholder_p pointer to an area which could involve 'ain_p'
 * @param radius radius of `aholder_p` (e.g. for rounded rectangle)
 * @return true: `aout_p` is fully outside `aholder_p`
 */
bool _ltd_area_is_out(const ltd_area_t * aout_p, const ltd_area_t * aholder_p, int32_t radius);

/**
 * Check if 2 area is the same
 * @param a pointer to an area
 * @param b pointer to another area
 */
bool _ltd_area_is_equal(const ltd_area_t * a, const ltd_area_t * b);

/**
 * Align an area to an other
 * @param base an area where the other will be aligned
 * @param to_align the area to align
 * @param align `LV_ALIGN_...`
 * @param ofs_x X offset
 * @param ofs_y Y offset
 */
void ltd_area_align(const ltd_area_t * base, ltd_area_t * to_align, ltd_align_t align, int32_t ofs_x, int32_t ofs_y);

void ltd_point_transform(ltd_point_t * p, int32_t angle, int32_t scale_x, int32_t scale_y, const ltd_point_t * pivot, bool zoom_first);

static inline ltd_point_t ltd_point_from_precise(const ltd_point_precise_t * p)
{
    ltd_point_t point = {
        (int32_t)p->x, (int32_t)p->y
    };

    return point;
}

static inline ltd_point_precise_t ltd_point_to_precise(const ltd_point_t * p)
{
    ltd_point_precise_t point = {
        (ltd_value_precise_t)p->x, (ltd_value_precise_t)p->y
    };

    return point;
}

static inline void ltd_point_set(ltd_point_t * p, int32_t x, int32_t y)
{
    p->x = x;
    p->y = y;
}

static inline void ltd_point_precise_set(ltd_point_precise_t * p, ltd_value_precise_t x, ltd_value_precise_t y)
{
    p->x = x;
    p->y = y;
}

static inline void ltd_point_swap(ltd_point_t * p1, ltd_point_t * p2)
{
    ltd_point_t tmp = *p1;
    *p1 = *p2;
    *p2 = tmp;
}

static inline void ltd_point_precise_swap(ltd_point_precise_t * p1, ltd_point_precise_t * p2)
{
    ltd_point_precise_t tmp = *p1;
    *p1 = *p2;
    *p2 = tmp;
}

/**********************
 *      MACROS
 **********************/

#define _LTD_COORD_TYPE_SHIFT    (29U)

#define _LTD_COORD_TYPE_MASK     (3 << _LTD_COORD_TYPE_SHIFT)
#define _LTD_COORD_TYPE(x)       ((x) & _LTD_COORD_TYPE_MASK)  /*Extract type specifiers*/
#define _LTD_COORD_PLAIN(x)      ((x) & ~_LTD_COORD_TYPE_MASK) /*Remove type specifiers*/

#define _LTD_COORD_TYPE_PX       (0 << _LTD_COORD_TYPE_SHIFT)
#define _LTD_COORD_TYPE_SPEC     (1 << _LTD_COORD_TYPE_SHIFT)
#define _LTD_COORD_TYPE_PX_NEG   (3 << _LTD_COORD_TYPE_SHIFT)

#define LTD_COORD_IS_PX(x)       (_LTD_COORD_TYPE(x) == _LTD_COORD_TYPE_PX || _LTD_COORD_TYPE(x) == _LTD_COORD_TYPE_PX_NEG)
#define LTD_COORD_IS_SPEC(x)     (_LTD_COORD_TYPE(x) == _LTD_COORD_TYPE_SPEC)

#define LTD_COORD_SET_SPEC(x)    ((x) | _LTD_COORD_TYPE_SPEC)

/*Special coordinates*/
#define LTD_PCT(x)               (x < 0 ? LTD_COORD_SET_SPEC(1000 - (x)) : LTD_COORD_SET_SPEC(x))
#define LTD_COORD_IS_PCT(x)      ((LTD_COORD_IS_SPEC(x) && _LTD_COORD_PLAIN(x) <= 2000))
#define LTD_COORD_GET_PCT(x)     (_LTD_COORD_PLAIN(x) > 1000 ? 1000 - _LTD_COORD_PLAIN(x) : _LTD_COORD_PLAIN(x))
#define LTD_SIZE_CONTENT         LTD_COORD_SET_SPEC(2001)

LTD_EXPORT_CONST_INT(LTD_SIZE_CONTENT);

/*Max coordinate value*/
#define LTD_COORD_MAX            ((1 << _LTD_COORD_TYPE_SHIFT) - 1)
#define LTD_COORD_MIN            (-LTD_COORD_MAX)

LTD_EXPORT_CONST_INT(LTD_COORD_MAX);
LTD_EXPORT_CONST_INT(LTD_COORD_MIN);

/**
 * Convert a percentage value to `int32_t`.
 * Percentage values are stored in special range
 * @param x the percentage (0..1000)
 * @return a coordinate that stores the percentage
 */
static inline int32_t ltd_pct(int32_t x)
{
    return LTD_PCT(x);
}

static inline int32_t ltd_pct_to_px(int32_t v, int32_t base)
{
    if(LTD_COORD_IS_PCT(v)) {
        return (LTD_COORD_GET_PCT(v) * base) / 100;
    }

    return v;
}

#ifdef __cplusplus
} /*extern "C"*/
#endif
