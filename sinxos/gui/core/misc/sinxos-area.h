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

/**
 * Represents a point on the screen.
 */
typedef struct {
    int32_t x;
    int32_t y;
} sinxos_point_t;

typedef struct {
    sinxos_value_precise_t x;
    sinxos_value_precise_t y;
} sinxos_point_precise_t;

/** Represents an area of the screen.*/
typedef struct {
    int32_t x1;
    int32_t y1;
    int32_t x2;
    int32_t y2;
} sinxos_area_t;

/** Alignments*/

enum _sinxos_align_t {
    SINXOS_ALIGN_DEFAULT = 0,
    SINXOS_ALIGN_TOP_LEFT,
    SINXOS_ALIGN_TOP_MID,
    SINXOS_ALIGN_TOP_RIGHT,
    SINXOS_ALIGN_BOTTOM_LEFT,
    SINXOS_ALIGN_BOTTOM_MID,
    SINXOS_ALIGN_BOTTOM_RIGHT,
    SINXOS_ALIGN_LEFT_MID,
    SINXOS_ALIGN_RIGHT_MID,
    SINXOS_ALIGN_CENTER,

    SINXOS_ALIGN_OUT_TOP_LEFT,
    SINXOS_ALIGN_OUT_TOP_MID,
    SINXOS_ALIGN_OUT_TOP_RIGHT,
    SINXOS_ALIGN_OUT_BOTTOM_LEFT,
    SINXOS_ALIGN_OUT_BOTTOM_MID,
    SINXOS_ALIGN_OUT_BOTTOM_RIGHT,
    SINXOS_ALIGN_OUT_LEFT_TOP,
    SINXOS_ALIGN_OUT_LEFT_MID,
    SINXOS_ALIGN_OUT_LEFT_BOTTOM,
    SINXOS_ALIGN_OUT_RIGHT_TOP,
    SINXOS_ALIGN_OUT_RIGHT_MID,
    SINXOS_ALIGN_OUT_RIGHT_BOTTOM,
};

typedef uint8_t sinxos_align_t;


enum _lv_dir_t {
    SINXOS_DIR_NONE     = 0x00,
    SINXOS_DIR_LEFT     = (1 << 0),
    SINXOS_DIR_RIGHT    = (1 << 1),
    SINXOS_DIR_TOP      = (1 << 2),
    SINXOS_DIR_BOTTOM   = (1 << 3),
    SINXOS_DIR_HOR      = SINXOS_DIR_LEFT | SINXOS_DIR_RIGHT,
    SINXOS_DIR_VER      = SINXOS_DIR_TOP | SINXOS_DIR_BOTTOM,
    SINXOS_DIR_ALL      = SINXOS_DIR_HOR | SINXOS_DIR_VER,
};

typedef uint8_t sinxos_dir_t;


typedef struct  {
    int32_t angle_prev;
    int32_t sinma;
    int32_t cosma;
} sinxos_area_transform_cache_t;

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
void sinxos_area_set(sinxos_area_t * area_p, int32_t x1, int32_t y1, int32_t x2, int32_t y2);

/**
 * Copy an area
 * @param dest pointer to the destination area
 * @param src pointer to the source area
 */
inline static void sinxos_area_copy(sinxos_area_t * dest, const sinxos_area_t * src)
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
static inline int32_t sinxos_area_get_width(const sinxos_area_t * area_p)
{
    return (int32_t)(area_p->x2 - area_p->x1 + 1);
}

/**
 * Get the height of an area
 * @param area_p pointer to an area
 * @return the height of the area (if y1 == y2 -> height = 1)
 */
static inline int32_t sinxos_area_get_height(const sinxos_area_t * area_p)
{
    return (int32_t)(area_p->y2 - area_p->y1 + 1);
}

/**
 * Set the width of an area
 * @param area_p pointer to an area
 * @param w the new width of the area (w == 1 makes x1 == x2)
 */
void sinxos_area_set_width(sinxos_area_t * area_p, int32_t w);

/**
 * Set the height of an area
 * @param area_p pointer to an area
 * @param h the new height of the area (h == 1 makes y1 == y2)
 */
void sinxos_area_set_height(sinxos_area_t * area_p, int32_t h);

/**
 * Set the position of an area (width and height will be kept)
 * @param area_p pointer to an area
 * @param x the new x coordinate of the area
 * @param y the new y coordinate of the area
 */
void _sinxos_area_set_pos(sinxos_area_t * area_p, int32_t x, int32_t y);

/**
 * Return with area of an area (x * y)
 * @param area_p pointer to an area
 * @return size of area
 */
uint32_t sinxos_area_get_size(const sinxos_area_t * area_p);

void sinxos_area_increase(sinxos_area_t * area, int32_t w_extra, int32_t h_extra);

void sinxos_area_move(sinxos_area_t * area, int32_t x_ofs, int32_t y_ofs);

/**
 * Get the common parts of two areas
 * @param res_p pointer to an area, the result will be stored her
 * @param a1_p pointer to the first area
 * @param a2_p pointer to the second area
 * @return false: the two area has NO common parts, res_p is invalid
 */
bool _sinxos_area_intersect(sinxos_area_t * res_p, const sinxos_area_t * a1_p, const sinxos_area_t * a2_p);

/**
 * Get resulting sub areas after removing the common parts of two areas from the first area
 * @param res_p pointer to an array of areas with a count of 4, the resulting areas will be stored here
 * @param a1_p pointer to the first area
 * @param a2_p pointer to the second area
 * @return number of results (max 4) or -1 if no intersect
 */
int8_t _sinxos_area_diff(sinxos_area_t res_p[], const sinxos_area_t * a1_p, const sinxos_area_t * a2_p);

/**
 * Join two areas into a third which involves the other two
 * @param a_res_p pointer to an area, the result will be stored here
 * @param a1_p pointer to the first area
 * @param a2_p pointer to the second area
 */
void _sinxos_area_join(sinxos_area_t * a_res_p, const sinxos_area_t * a1_p, const sinxos_area_t * a2_p);

/**
 * Check if a point is on an area
 * @param a_p pointer to an area
 * @param p_p pointer to a point
 * @param radius radius of area (e.g. for rounded rectangle)
 * @return false:the point is out of the area
 */
bool _sinxos_area_is_point_on(const sinxos_area_t * a_p, const sinxos_point_t * p_p, int32_t radius);

/**
 * Check if two area has common parts
 * @param a1_p pointer to an area.
 * @param a2_p pointer to an other area
 * @return false: a1_p and a2_p has no common parts
 */
bool _sinxos_area_is_on(const sinxos_area_t * a1_p, const sinxos_area_t * a2_p);

/**
 * Check if an area is fully on an other
 * @param ain_p pointer to an area which could be in 'aholder_p'
 * @param aholder_p pointer to an area which could involve 'ain_p'
 * @param radius radius of `aholder_p` (e.g. for rounded rectangle)
 * @return true: `ain_p` is fully inside `aholder_p`
 */
bool _sinxos_area_is_in(const sinxos_area_t * ain_p, const sinxos_area_t * aholder_p, int32_t radius);

/**
 * Check if an area is fully out of an other
 * @param aout_p pointer to an area which could be in 'aholder_p'
 * @param aholder_p pointer to an area which could involve 'ain_p'
 * @param radius radius of `aholder_p` (e.g. for rounded rectangle)
 * @return true: `aout_p` is fully outside `aholder_p`
 */
bool _sinxos_area_is_out(const sinxos_area_t * aout_p, const sinxos_area_t * aholder_p, int32_t radius);

/**
 * Check if 2 area is the same
 * @param a pointer to an area
 * @param b pointer to another area
 */
bool _sinxos_area_is_equal(const sinxos_area_t * a, const sinxos_area_t * b);

/**
 * Align an area to an other
 * @param base an area where the other will be aligned
 * @param to_align the area to align
 * @param align `LV_ALIGN_...`
 * @param ofs_x X offset
 * @param ofs_y Y offset
 */
void sinxos_area_align(const sinxos_area_t * base, sinxos_area_t * to_align, sinxos_align_t align, int32_t ofs_x, int32_t ofs_y);

void sinxos_point_transform(sinxos_point_t * p, int32_t angle, int32_t scale_x, int32_t scale_y, const sinxos_point_t * pivot, bool zoom_first);

static inline sinxos_point_t sinxos_point_from_precise(const sinxos_point_precise_t * p)
{
    sinxos_point_t point = {
        (int32_t)p->x, (int32_t)p->y
    };

    return point;
}

static inline sinxos_point_precise_t sinxos_point_to_precise(const sinxos_point_t * p)
{
    sinxos_point_precise_t point = {
        (sinxos_value_precise_t)p->x, (sinxos_value_precise_t)p->y
    };

    return point;
}

static inline void sinxos_point_set(sinxos_point_t * p, int32_t x, int32_t y)
{
    p->x = x;
    p->y = y;
}

static inline void sinxos_point_precise_set(sinxos_point_precise_t * p, sinxos_value_precise_t x, sinxos_value_precise_t y)
{
    p->x = x;
    p->y = y;
}

static inline void sinxos_point_swap(sinxos_point_t * p1, sinxos_point_t * p2)
{
    sinxos_point_t tmp = *p1;
    *p1 = *p2;
    *p2 = tmp;
}

static inline void sinxos_point_precise_swap(sinxos_point_precise_t * p1, sinxos_point_precise_t * p2)
{
    sinxos_point_precise_t tmp = *p1;
    *p1 = *p2;
    *p2 = tmp;
}

/**********************
 *      MACROS
 **********************/

#define _SINXOS_COORD_TYPE_SHIFT    (29U)

#define _SINXOS_COORD_TYPE_MASK     (3 << _SINXOS_COORD_TYPE_SHIFT)
#define _SINXOS_COORD_TYPE(x)       ((x) & _SINXOS_COORD_TYPE_MASK)  /*Extract type specifiers*/
#define _SINXOS_COORD_PLAIN(x)      ((x) & ~_SINXOS_COORD_TYPE_MASK) /*Remove type specifiers*/

#define _SINXOS_COORD_TYPE_PX       (0 << _SINXOS_COORD_TYPE_SHIFT)
#define _SINXOS_COORD_TYPE_SPEC     (1 << _SINXOS_COORD_TYPE_SHIFT)
#define _SINXOS_COORD_TYPE_PX_NEG   (3 << _SINXOS_COORD_TYPE_SHIFT)

#define SINXOS_COORD_IS_PX(x)       (_SINXOS_COORD_TYPE(x) == _SINXOS_COORD_TYPE_PX || _SINXOS_COORD_TYPE(x) == _SINXOS_COORD_TYPE_PX_NEG)
#define SINXOS_COORD_IS_SPEC(x)     (_SINXOS_COORD_TYPE(x) == _SINXOS_COORD_TYPE_SPEC)

#define SINXOS_COORD_SET_SPEC(x)    ((x) | _SINXOS_COORD_TYPE_SPEC)

/*Special coordinates*/
#define SINXOS_PCT(x)               (x < 0 ? SINXOS_COORD_SET_SPEC(1000 - (x)) : SINXOS_COORD_SET_SPEC(x))
#define SINXOS_COORD_IS_PCT(x)      ((SINXOS_COORD_IS_SPEC(x) && _SINXOS_COORD_PLAIN(x) <= 2000))
#define SINXOS_COORD_GET_PCT(x)     (_SINXOS_COORD_PLAIN(x) > 1000 ? 1000 - _SINXOS_COORD_PLAIN(x) : _SINXOS_COORD_PLAIN(x))
#define SINXOS_SIZE_CONTENT         SINXOS_COORD_SET_SPEC(2001)

SINXOS_EXPORT_CONST_INT(SINXOS_SIZE_CONTENT);

/*Max coordinate value*/
#define SINXOS_COORD_MAX            ((1 << _SINXOS_COORD_TYPE_SHIFT) - 1)
#define SINXOS_COORD_MIN            (-SINXOS_COORD_MAX)

SINXOS_EXPORT_CONST_INT(SINXOS_COORD_MAX);
SINXOS_EXPORT_CONST_INT(SINXOS_COORD_MIN);

/**
 * Convert a percentage value to `int32_t`.
 * Percentage values are stored in special range
 * @param x the percentage (0..1000)
 * @return a coordinate that stores the percentage
 */
static inline int32_t sinxos_pct(int32_t x)
{
    return SINXOS_PCT(x);
}

static inline int32_t sinxos_pct_to_px(int32_t v, int32_t base)
{
    if(SINXOS_COORD_IS_PCT(v)) {
        return (SINXOS_COORD_GET_PCT(v) * base) / 100;
    }

    return v;
}

#ifdef __cplusplus
} /*extern "C"*/
#endif
