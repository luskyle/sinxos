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
#include "sinxos/gui/core/draw/ltd-draw.h"
#include "sinxos/ltd-array.h"
#include "sinxos/gui/core/draw/ltd-draw-image.h"

#ifdef CONFIG_USE_VECTOR_GRAPHIC

enum {
    LTD_VECTOR_FILL_NONZERO = 0,
    LTD_VECTOR_FILL_EVENODD,
};
typedef uint8_t ltd_vector_fill_t;

enum {
    LTD_VECTOR_STROKE_CAP_BUTT = 0,
    LTD_VECTOR_STROKE_CAP_SQUARE,
    LTD_VECTOR_STROKE_CAP_ROUND,
};
typedef uint8_t ltd_vector_stroke_cap_t;

enum {
    LTD_VECTOR_STROKE_JOIN_MITER = 0,
    LTD_VECTOR_STROKE_JOIN_BEVEL,
    LTD_VECTOR_STROKE_JOIN_ROUND,
};
typedef uint8_t ltd_vector_stroke_join_t;

enum {
    LTD_VECTOR_PATH_QUALITY_MEDIUM = 0, /* default*/
    LTD_VECTOR_PATH_QUALITY_HIGH,
    LTD_VECTOR_PATH_QUALITY_LOW,
};
typedef uint8_t ltd_vector_path_quality_t;

enum {
    LTD_VECTOR_BLEND_SRC_OVER = 0,
    LTD_VECTOR_BLEND_SRC_IN,
    LTD_VECTOR_BLEND_DST_OVER,
    LTD_VECTOR_BLEND_DST_IN,
    LTD_VECTOR_BLEND_SCREEN,
    LTD_VECTOR_BLEND_MULTIPLY,
    LTD_VECTOR_BLEND_ADDITIVE,
    LTD_VECTOR_BLEND_SUBTRACTIVE,
};
typedef uint8_t ltd_vector_blend_t;

enum {
    LTD_VECTOR_PATH_OP_MOVE_TO = 0,
    LTD_VECTOR_PATH_OP_LINE_TO,
    LTD_VECTOR_PATH_OP_QUAD_TO,
    LTD_VECTOR_PATH_OP_CUBIC_TO,
    LTD_VECTOR_PATH_OP_CLOSE,
};
typedef uint8_t ltd_vector_path_op_t;

enum {
    LTD_VECTOR_DRAW_STYLE_SOLID = 0,
    LTD_VECTOR_DRAW_STYLE_PATTERN,
    LTD_VECTOR_DRAW_STYLE_GRADIENT,
};
typedef uint8_t ltd_vector_draw_style_t;

enum {
    LTD_VECTOR_GRADIENT_SPREAD_PAD = 0,
    LTD_VECTOR_GRADIENT_SPREAD_REPEAT,
    LTD_VECTOR_GRADIENT_SPREAD_REFLECT,
};
typedef uint8_t ltd_vector_gradient_spread_t;

enum {
    LTD_VECTOR_GRADIENT_STYLE_LINEAR = 0,
    LTD_VECTOR_GRADIENT_STYLE_RADIAL,
};
typedef uint8_t ltd_vector_gradient_style_t;

typedef struct {
    float x;
    float y;
} ltd_fpoint_t;

typedef struct {
    float m[3][3];
} ltd_matrix_t;

typedef struct {
    ltd_vector_path_quality_t quality;
    ltd_array_t ops;
    ltd_array_t points;
} ltd_vector_path_t;

typedef struct {
    ltd_vector_gradient_style_t style;
    ltd_grad_dsc_t grad;
    float cx;
    float cy;
    float cr;
    ltd_vector_gradient_spread_t spread;
} ltd_vector_gradient_t;

typedef struct _ltd_vector_fill_dsc_t{
    ltd_vector_draw_style_t style;
    ltd_color32_t color;
    ltd_opa_t opa;
    ltd_vector_fill_t fill_rule;
    ltd_draw_image_dsc_t img_dsc;
    ltd_vector_gradient_t gradient;
    ltd_matrix_t matrix;
} ltd_vector_fill_dsc_t;

typedef struct {
    ltd_vector_draw_style_t style;
    ltd_color32_t color;
    ltd_opa_t opa;
    float width;
    ltd_array_t dash_pattern;
    ltd_vector_stroke_cap_t cap;
    ltd_vector_stroke_join_t join;
    uint16_t miter_limit;
    ltd_vector_gradient_t gradient;
    ltd_matrix_t matrix;
} ltd_vector_stroke_dsc_t;

typedef struct {
    ltd_vector_fill_dsc_t fill_dsc;
    ltd_vector_stroke_dsc_t stroke_dsc;
    ltd_matrix_t matrix;
    ltd_vector_blend_t blend_mode;
    ltd_area_t scissor_area;
} ltd_vector_draw_dsc_t;

typedef struct {
    ltd_draw_dsc_base_t base;
    ltd_ll_t * task_list; /*draw task list.*/
} ltd_draw_vector_task_dsc_t;

typedef struct {
    ltd_layer_t * layer;
    ltd_vector_draw_dsc_t current_dsc;
    /* private data */
    ltd_draw_vector_task_dsc_t tasks;
} ltd_vector_dsc_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Set matrix to identity matrix
 * @param matrix           pointer to a matrix
 */
void ltd_matrix_identity(ltd_matrix_t * matrix);

/**
 * Translate the matrix to new position
 * @param matrix           pointer to a matrix
 * @param tx               the amount of translate in x direction
 * @param tx               the amount of translate in y direction
 */
void ltd_matrix_translate(ltd_matrix_t * matrix, float tx, float ty);

/**
 * Change the scale factor of the matrix
 * @param matrix           pointer to a matrix
 * @param scale_x          the scale factor for the X direction
 * @param scale_y          the scale factor for the Y direction
 */
void ltd_matrix_scale(ltd_matrix_t * matrix, float scale_x, float scale_y);

/**
 * Rotate the matrix with origin
 * @param matrix           pointer to a matrix
 * @param degree           angle to rotate
 */
void ltd_matrix_rotate(ltd_matrix_t * matrix, float degree);

/**
 * Change the skew factor of the matrix
 * @param matrix           pointer to a matrix
 * @param skew_x           the skew factor for x direction
 * @param skew_y           the skew factor for y direction
 */
void ltd_matrix_skew(ltd_matrix_t * matrix, float skew_x, float skew_y);

/**
 * Multiply two matrix and store the result to the first one
 * @param matrix           pointer to a matrix
 * @param matrix2          pointer to another matrix
 */
void ltd_matrix_multiply(ltd_matrix_t * matrix, const ltd_matrix_t * matrix2);

/**
 * Create a vector graphic path object
 * @param quality       the quality hint of path
 * @return              pointer to the created path object
 */
ltd_vector_path_t * ltd_vector_path_create(ltd_vector_path_quality_t quality);

/**
 * Copy a path data to another
 * @param target_path       pointer to a path
 * @param path              pointer to source path
 */
void ltd_vector_path_copy(ltd_vector_path_t * target_path, const ltd_vector_path_t * path);

/**
 * Clear path data
 * @param path              pointer to a path
 */
void ltd_vector_path_clear(ltd_vector_path_t * path);

/**
 * Delete the graphic path object
 * @param path              pointer to a path
 */
void ltd_vector_path_delete(ltd_vector_path_t * path);

/**
 * Begin a new sub path and set a point to path
 * @param path              pointer to a path
 * @param p                 pointer to a `ltd_fpoint_t` variable
 */
void ltd_vector_path_move_to(ltd_vector_path_t * path, const ltd_fpoint_t * p);

/**
 * Add a line to the path from last point to the point
 * @param path              pointer to a path
 * @param p                 pointer to a `ltd_fpoint_t` variable
 */
void ltd_vector_path_line_to(ltd_vector_path_t * path, const ltd_fpoint_t * p);

/**
 * Add a quadratic bezier line to the path from last point to the point
 * @param path              pointer to a path
 * @param p1                pointer to a `ltd_fpoint_t` variable for control point
 * @param p2                pointer to a `ltd_fpoint_t` variable for end point
 */
void ltd_vector_path_quad_to(ltd_vector_path_t * path, const ltd_fpoint_t * p1, const ltd_fpoint_t * p2);

/**
 * Add a cubic bezier line to the path from last point to the point
 * @param path              pointer to a path
 * @param p1                pointer to a `ltd_fpoint_t` variable for first control point
 * @param p2                pointer to a `ltd_fpoint_t` variable for second control point
 * @param p3                pointer to a `ltd_fpoint_t` variable for end point
 */
void ltd_vector_path_cubic_to(ltd_vector_path_t * path, const ltd_fpoint_t * p1, const ltd_fpoint_t * p2, const ltd_fpoint_t * p3);

/**
 * Close the sub path
 * @param path              pointer to a path
 */
void ltd_vector_path_close(ltd_vector_path_t * path);

/**
 * Add a rectangle to the path
 * @param path              pointer to a path
 * @param rect              pointer to a `ltd_area_t` variable
 * @param rx                the horizontal radius for rounded rectangle
 * @param ry                the vertical radius for rounded rectangle
 */
void ltd_vector_path_append_rect(ltd_vector_path_t * path, const ltd_area_t * rect, float rx, float ry);

/**
 * Add a circle to the path
 * @param path              pointer to a path
 * @param c                 pointer to a `ltd_fpoint_t` variable for center of the circle
 * @param rx                the horizontal radius for circle
 * @param ry                the vertical radius for circle
 */
void ltd_vector_path_append_circle(ltd_vector_path_t * path, const ltd_fpoint_t * c, float rx, float ry);

/**
 * Add an sub path to the path
 * @param path              pointer to a path
 * @param subpath           pointer to another path which will be added
 */
void ltd_vector_path_append_path(ltd_vector_path_t * path, const ltd_vector_path_t * subpath);

/**
 * Create a vector graphic descriptor
 * @param layer         pointer to a layer
 * @return              pointer to the created descriptor
 */
ltd_vector_dsc_t * ltd_vector_dsc_create(ltd_layer_t * layer);

/**
 * Delete the vector graphic descriptor
 * @param dsc              pointer to a vector graphic descriptor
 */
void ltd_vector_dsc_delete(ltd_vector_dsc_t * dsc);

/**
 * Set a matrix to current transformation matrix
 * @param dsc              pointer to a vector graphic descriptor
 * @param matrix           pointer to a matrix
 */
void ltd_vector_dsc_set_transform(ltd_vector_dsc_t * dsc, const ltd_matrix_t * matrix);

/**
 * Set blend mode for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param blend            the blend mode to be set in `ltd_vector_blend_t`
 */
void ltd_vector_dsc_set_blend_mode(ltd_vector_dsc_t * dsc, ltd_vector_blend_t blend);

/**
 * Set fill color for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param color            the color to be set in ltd_color32_t format
 */
void ltd_vector_dsc_set_fill_color32(ltd_vector_dsc_t * dsc, ltd_color32_t color);

/**
 * Set fill color for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param color            the color to be set in ltd_color_t format
 */
void ltd_vector_dsc_set_fill_color(ltd_vector_dsc_t * dsc, ltd_color_t color);

/**
 * Set fill opacity for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param opa              the opacity to be set in ltd_opa_t format
 */
void ltd_vector_dsc_set_fill_opa(ltd_vector_dsc_t * dsc, ltd_opa_t opa);

/**
 * Set fill rule for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param rule             the fill rule to be set in ltd_vector_fill_t format
 */
void ltd_vector_dsc_set_fill_rule(ltd_vector_dsc_t * dsc, ltd_vector_fill_t rule);

/**
 * Set fill image for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param img_dsc          pointer to a `ltd_draw_image_dsc_t` variable
 */
void ltd_vector_dsc_set_fill_image(ltd_vector_dsc_t * dsc, const ltd_draw_image_dsc_t * img_dsc);

/**
 * Set fill linear gradient for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param grad             pointer to a `ltd_grad_dsc_t` variable
 * @param spread           the gradient spread to be set in ltd_vector_gradient_spread_t format
 */
void ltd_vector_dsc_set_fill_linear_gradient(ltd_vector_dsc_t * dsc, const ltd_grad_dsc_t * grad, ltd_vector_gradient_spread_t spread);

/**
 * Set fill radial gradient for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param grad             pointer to a `ltd_grad_dsc_t` variable
 * @param cx               the x for center of the circle
 * @param cy               the y for center of the circle
 * @param radius           the radius for circle
 * @param spread           the gradient spread to be set in ltd_vector_gradient_spread_t format
 */
void ltd_vector_dsc_set_fill_radial_gradient(ltd_vector_dsc_t * dsc, const ltd_grad_dsc_t * grad, float cx, float cy, float radius, ltd_vector_gradient_spread_t spread);

/**
 * Set a matrix to current fill transformation matrix
 * @param dsc              pointer to a vector graphic descriptor
 * @param matrix           pointer to a matrix
 */
void ltd_vector_dsc_set_fill_transform(ltd_vector_dsc_t * dsc, const ltd_matrix_t * matrix);

/**
 * Set stroke color for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param color            the color to be set in ltd_color32_t format
 */
void ltd_vector_dsc_set_stroke_color32(ltd_vector_dsc_t * dsc, ltd_color32_t color);

/**
 * Set stroke color for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param color            the color to be set in ltd_color_t format
 */
void ltd_vector_dsc_set_stroke_color(ltd_vector_dsc_t * dsc, ltd_color_t color);

/**
 * Set stroke opacity for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param opa              the opacity to be set in ltd_opa_t format
 */
void ltd_vector_dsc_set_stroke_opa(ltd_vector_dsc_t * dsc, ltd_opa_t opa);

/**
 * Set stroke line width for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param width            the stroke line width
 */
void ltd_vector_dsc_set_stroke_width(ltd_vector_dsc_t * dsc, float width);

/**
 * Set stroke line dash pattern for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param dash_pattern     an array of values that specify the segments of dash line
 * @param dash_count       the length of dash pattern array
 */
void ltd_vector_dsc_set_stroke_dash(ltd_vector_dsc_t * dsc, float * dash_pattern, uint16_t dash_count);

/**
 * Set stroke line cap style for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param cap              the line cap to be set in ltd_vector_stroke_cap_t format
 */
void ltd_vector_dsc_set_stroke_cap(ltd_vector_dsc_t * dsc, ltd_vector_stroke_cap_t cap);

/**
 * Set stroke line join style for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param join             the line join to be set in ltd_vector_stroke_join_t format
 */
void ltd_vector_dsc_set_stroke_join(ltd_vector_dsc_t * dsc, ltd_vector_stroke_join_t join);

/**
 * Set stroke miter limit for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param miter_limit      the stroke miter_limit
 */
void ltd_vector_dsc_set_stroke_miter_limit(ltd_vector_dsc_t * dsc, uint16_t miter_limit);

/**
 * Set stroke linear gradient for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param grad             pointer to a `ltd_grad_dsc_t` variable
 * @param spread           the gradient spread to be set in ltd_vector_gradient_spread_t format
 */
void ltd_vector_dsc_set_stroke_linear_gradient(ltd_vector_dsc_t * dsc, const ltd_grad_dsc_t * grad, ltd_vector_gradient_spread_t spread);
/**
 * Set stroke radial gradient for descriptor
 * @param dsc              pointer to a vector graphic descriptor
 * @param grad             pointer to a `ltd_grad_dsc_t` variable
 * @param cx               the x for center of the circle
 * @param cy               the y for center of the circle
 * @param radius           the radius for circle
 * @param spread           the gradient spread to be set in ltd_vector_gradient_spread_t format
 */
void ltd_vector_dsc_set_stroke_radial_gradient(ltd_vector_dsc_t * dsc, const ltd_grad_dsc_t * grad, float cx, float cy, float radius, ltd_vector_gradient_spread_t spread);
/**
 * Set a matrix to current stroke transformation matrix
 * @param dsc              pointer to a vector graphic descriptor
 * @param matrix           pointer to a matrix
 */
void ltd_vector_dsc_set_stroke_transform(ltd_vector_dsc_t * dsc, const ltd_matrix_t * matrix);

/**
 * Set current transformation matrix to identity matrix
 * @param dsc           pointer to a vector graphic descriptor
 */
void ltd_vector_dsc_identity(ltd_vector_dsc_t * dsc);

/**
 * Change the scale factor of current transformation matrix
 * @param dsc           pointer to a vector graphic descriptor
 * @param scale_x       the scale factor for the X direction
 * @param scale_y       the scale factor for the Y direction
 */
void ltd_vector_dsc_scale(ltd_vector_dsc_t * dsc, float scale_x, float scale_y);

/**
 * Rotate current transformation matrix with origin
 * @param dsc           pointer to a vector graphic descriptor
 * @param degree        angle to rotate
 */
void ltd_vector_dsc_rotate(ltd_vector_dsc_t * dsc, float degree);

/**
 * Translate current transformation matrix to new position
 * @param dsc           pointer to a vector graphic descriptor
 * @param tx            the amount of translate in x direction
 * @param tx            the amount of translate in y direction
 */
void ltd_vector_dsc_translate(ltd_vector_dsc_t * dsc, float tx, float ty);

/**
 * Change the skew factor of current transformation matrix
 * @param dsc           pointer to a vector graphic descriptor
 * @param skew_x        the skew factor for x direction
 * @param skew_y        the skew factor for y direction
 */
void ltd_vector_dsc_skew(ltd_vector_dsc_t * dsc, float skew_x, float skew_y);

/**
 * Add a graphic path to the draw list
 * @param dsc           pointer to a vector graphic descriptor
 * @param path          pointer to a path
 */
void ltd_vector_dsc_add_path(ltd_vector_dsc_t * dsc, const ltd_vector_path_t * path);

/**
 * Clear a rectangle area use current fill color
 * @param dsc           pointer to a vector graphic descriptor
 * @param rect          the area to clear in the buffer
 */
void ltd_vector_clear_area(ltd_vector_dsc_t * dsc, const ltd_area_t * rect);

/**
 * Draw all the vector graphic paths
 * @param dsc           pointer to a vector graphic descriptor
 */
void ltd_draw_vector(ltd_vector_dsc_t * dsc);

/* Traverser for task list */
typedef void (*vector_draw_task_cb)(void * ctx, const ltd_vector_path_t * path, const ltd_vector_draw_dsc_t * dsc);

void _ltd_vector_for_each_destroy_tasks(ltd_ll_t * task_list, vector_draw_task_cb cb, void * data);

#endif /* CONFIG_USE_VECTOR_GRAPHIC */

#ifdef __cplusplus
} /* extern "C" */
#endif
