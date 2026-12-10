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
#include "sinxos/math/math.h"
#include "sinxos/gui/core/misc/sinxos-area.h"
#include "sinxos/gui/core/misc/sinxos-color.h"


enum {
    SINXOS_DRAW_SW_MASK_RES_TRANSP,
    SINXOS_DRAW_SW_MASK_RES_FULL_COVER,
    SINXOS_DRAW_SW_MASK_RES_CHANGED,
    SINXOS_DRAW_SW_MASK_RES_UNKNOWN
};

typedef uint8_t sinxos_draw_sw_mask_res_t;

#ifdef CONFIG_SW_COMPLEX

enum {
    SINXOS_DRAW_SW_MASK_TYPE_LINE,
    SINXOS_DRAW_SW_MASK_TYPE_ANGLE,
    SINXOS_DRAW_SW_MASK_TYPE_RADIUS,
    SINXOS_DRAW_SW_MASK_TYPE_FADE,
    SINXOS_DRAW_SW_MASK_TYPE_MAP,
};

typedef uint8_t sinxos_draw_sw_mask_type_t;

enum {
    SINXOS_DRAW_SW_MASK_LINE_SIDE_LEFT = 0,
    SINXOS_DRAW_SW_MASK_LINE_SIDE_RIGHT,
    SINXOS_DRAW_SW_MASK_LINE_SIDE_TOP,
    SINXOS_DRAW_SW_MASK_LINE_SIDE_BOTTOM,
};

/**
 * A common callback type for every mask type.
 * Used internally by the library.
 */
typedef sinxos_draw_sw_mask_res_t (*sinxos_draw_sw_mask_xcb_t)(sinxos_opa_t * mask_buf, int32_t abs_x, int32_t abs_y, int32_t len, void* p);

typedef uint8_t sinxos_draw_sw_mask_line_side_t;

typedef struct {
    sinxos_draw_sw_mask_xcb_t cb;
    sinxos_draw_sw_mask_type_t type;
} _sinxos_draw_sw_mask_common_dsc_t;

typedef struct {
    /*The first element must be the common descriptor*/
    _sinxos_draw_sw_mask_common_dsc_t dsc;

    struct {
        /*First point*/
        sinxos_point_t p1;

        /*Second point*/
        sinxos_point_t p2;

        /*Which side to keep?*/
        sinxos_draw_sw_mask_line_side_t side : 2;
    } cfg;

    /*A point of the line*/
    sinxos_point_t origo;

    /*X / (1024*Y) steepness (X is 0..1023 range). What is the change of X in 1024 Y?*/
    int32_t xy_steep;

    /*Y / (1024*X) steepness (Y is 0..1023 range). What is the change of Y in 1024 X?*/
    int32_t yx_steep;

    /*Helper which stores yx_steep for flat lines and xy_steep for steep (non flat) lines*/
    int32_t steep;

    /*Steepness in 1 px in 0..255 range. Used only by flat lines.*/
    int32_t spx;

    /*1: It's a flat line? (Near to horizontal)*/
    uint8_t flat : 1;

    /*Invert the mask. The default is: Keep the left part.
     *It is used to select left/right/top/bottom*/
    uint8_t inv: 1;
} sinxos_draw_sw_mask_line_param_t;

typedef struct {
    /*The first element must be the common descriptor*/
    _sinxos_draw_sw_mask_common_dsc_t dsc;

    struct {
        sinxos_point_t vertex_p;
        int32_t start_angle;
        int32_t end_angle;
    } cfg;

    sinxos_draw_sw_mask_line_param_t start_line;
    sinxos_draw_sw_mask_line_param_t end_line;
    uint16_t delta_deg;
} sinxos_draw_sw_mask_angle_param_t;

typedef struct  {
    uint8_t * buf;
    sinxos_opa_t * cir_opa;         /*Opacity of values on the circumference of an 1/4 circle*/
    uint16_t * x_start_on_y;        /*The x coordinate of the circle for each y value*/
    uint16_t * opa_start_on_y;      /*The index of `cir_opa` for each y value*/
    int32_t life;               /*How many times the entry way used*/
    uint32_t used_cnt;          /*Like a semaphore to count the referencing masks*/
    int32_t radius;          /*The radius of the entry*/
} _sinxos_draw_sw_mask_radius_circle_dsc_t;

typedef _sinxos_draw_sw_mask_radius_circle_dsc_t _sinxos_draw_sw_mask_radius_circle_dsc_arr_t[CONFIG_DRAW_SW_CIRCLE_CACHE_SIZE];

typedef struct {
    /*The first element must be the common descriptor*/
    _sinxos_draw_sw_mask_common_dsc_t dsc;

    struct {
        sinxos_area_t rect;
        int32_t radius;
        /*Invert the mask. 0: Keep the pixels inside.*/
        uint8_t outer: 1;
    } cfg;

    _sinxos_draw_sw_mask_radius_circle_dsc_t * circle;
} sinxos_draw_sw_mask_radius_param_t;

typedef struct {
    /*The first element must be the common descriptor*/
    _sinxos_draw_sw_mask_common_dsc_t dsc;

    struct {
        sinxos_area_t coords;
        int32_t y_top;
        int32_t y_bottom;
        sinxos_opa_t opa_top;
        sinxos_opa_t opa_bottom;
    } cfg;

} sinxos_draw_sw_mask_fade_param_t;

typedef struct _sinxos_draw_sw_mask_map_param_t {
    /*The first element must be the common descriptor*/
    _sinxos_draw_sw_mask_common_dsc_t dsc;

    struct {
        sinxos_area_t coords;
        const sinxos_opa_t * map;
    } cfg;
} sinxos_draw_sw_mask_map_param_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

void sinxos_draw_sw_mask_init(void);

void sinxos_draw_sw_mask_deinit(void);

/**
 * Apply the added buffers on a line. Used internally by the library's drawing routines.
 * @param masks the masks list to apply, must be ended with NULL pointer in array.
 * @param mask_buf store the result mask here. Has to be `len` byte long. Should be initialized with `0xFF`.
 * @param abs_x absolute X coordinate where the line to calculate start
 * @param abs_y absolute Y coordinate where the line to calculate start
 * @param len length of the line to calculate (in pixel count)
 * @return One of these values:
 * - `LV_DRAW_MASK_RES_FULL_TRANSP`: the whole line is transparent. `mask_buf` is not set to zero
 * - `LV_DRAW_MASK_RES_FULL_COVER`: the whole line is fully visible. `mask_buf` is unchanged
 * - `LV_DRAW_MASK_RES_CHANGED`: `mask_buf` has changed, it shows the desired opacity of each pixel in the given line
 */
sinxos_draw_sw_mask_res_t sinxos_draw_sw_mask_apply(void * masks[], sinxos_opa_t * mask_buf, int32_t abs_x, int32_t abs_y, int32_t len);

/**
 * Free the data from the parameter.
 * It's called inside `lv_draw_sw_mask_remove_id` and `lv_draw_sw_mask_remove_custom`
 * Needs to be called only in special cases when the mask is not added by `lv_draw_mask_add`
 * and not removed by `lv_draw_mask_remove_id` or `lv_draw_mask_remove_custom`
 * @param p pointer to a mask parameter
 */
void sinxos_draw_sw_mask_free_param(void * p);

/**
 * Called by LVGL the rendering of a screen is ready to clean up
 * the temporal (cache) data of the masks
 */
void _sinxos_draw_sw_mask_cleanup(void);

/**
 *Initialize a line mask from two points.
 * @param param pointer to a `lv_draw_mask_param_t` to initialize
 * @param p1x X coordinate of the first point of the line
 * @param p1y Y coordinate of the first point of the line
 * @param p2x X coordinate of the second point of the line
 * @param p2y y coordinate of the second point of the line
 * @param side and element of `lv_draw_mask_line_side_t` to describe which side to keep.
 * With `LV_DRAW_MASK_LINE_SIDE_LEFT/RIGHT` and horizontal line all pixels are kept
 * With `LV_DRAW_MASK_LINE_SIDE_TOP/BOTTOM` and vertical line all pixels are kept
 */
void sinxos_draw_sw_mask_line_points_init(sinxos_draw_sw_mask_line_param_t * param, int32_t p1x, int32_t p1y, int32_t p2x, int32_t p2y, sinxos_draw_sw_mask_line_side_t side);

/**
 *Initialize a line mask from a point and an angle.
 * @param param pointer to a `lv_draw_mask_param_t` to initialize
 * @param px X coordinate of a point of the line
 * @param py X coordinate of a point of the line
 * @param angle right 0 deg, bottom: 90
 * @param side and element of `lv_draw_mask_line_side_t` to describe which side to keep.
 * With `LV_DRAW_MASK_LINE_SIDE_LEFT/RIGHT` and horizontal line all pixels are kept
 * With `LV_DRAW_MASK_LINE_SIDE_TOP/BOTTOM` and vertical line all pixels are kept
 */
void sinxos_draw_sw_mask_line_angle_init(sinxos_draw_sw_mask_line_param_t * param, int32_t p1x, int32_t py, int16_t angle, sinxos_draw_sw_mask_line_side_t side);

/**
 * Initialize an angle mask.
 * @param param pointer to a `lv_draw_mask_param_t` to initialize
 * @param vertex_x X coordinate of the angle vertex (absolute coordinates)
 * @param vertex_y Y coordinate of the angle vertex (absolute coordinates)
 * @param start_angle start angle in degrees. 0 deg on the right, 90 deg, on the bottom
 * @param end_angle end angle
 */
void sinxos_draw_sw_mask_angle_init(sinxos_draw_sw_mask_angle_param_t * param, int32_t vertex_x, int32_t vertex_y, int32_t start_angle, int32_t end_angle);

/**
 * Initialize a fade mask.
 * @param param pointer to an `lv_draw_mask_radius_param_t` to initialize
 * @param rect coordinates of the rectangle to affect (absolute coordinates)
 * @param radius radius of the rectangle
 * @param inv true: keep the pixels inside the rectangle; keep the pixels outside of the rectangle
 */
void sinxos_draw_sw_mask_radius_init(sinxos_draw_sw_mask_radius_param_t * param, const sinxos_area_t * rect, int32_t radius, bool inv);

/**
 * Initialize a fade mask.
 * @param param pointer to a `lv_draw_mask_param_t` to initialize
 * @param coords coordinates of the area to affect (absolute coordinates)
 * @param opa_top opacity on the top
 * @param y_top at which coordinate start to change to opacity to `opa_bottom`
 * @param opa_bottom opacity at the bottom
 * @param y_bottom at which coordinate reach `opa_bottom`.
 */
void sinxos_draw_sw_mask_fade_init(sinxos_draw_sw_mask_fade_param_t * param, const sinxos_area_t * coords, sinxos_opa_t opa_top, int32_t y_top, sinxos_opa_t opa_bottom, int32_t y_bottom);

/**
 * Initialize a map mask.
 * @param param pointer to a `lv_draw_mask_param_t` to initialize
 * @param coords coordinates of the map (absolute coordinates)
 * @param map array of bytes with the mask values
 */
void sinxos_draw_sw_mask_map_init(sinxos_draw_sw_mask_map_param_t * param, const sinxos_area_t * coords, const sinxos_opa_t * map);

#endif /*CONFIG_SW_COMPLEX*/


#ifdef __cplusplus
} /*extern "C"*/
#endif
