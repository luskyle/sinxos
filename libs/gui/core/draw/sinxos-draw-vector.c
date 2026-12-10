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

#include "sinxos/gui/core/draw/sinxos-draw-vector.h"

#ifdef CONFIG_USE_VECTOR_GRAPHIC

#include "sinxos/sinxos-ll.h"
#include "sinxos/string.h"
#include "sinxos/stdbool.h"
#include "sinxos/math/math.h"


#ifndef M_PI
    #define M_PI 3.1415926f
#endif

#define CHECK_AND_RESIZE_PATH_CONTAINER(P, N) \
    do { \
        if ((sinxos_array_size(&(P)->ops) + (N)) > sinxos_array_capacity(&(P)->ops)) { \
            sinxos_array_resize(&(P)->ops, ((P)->ops.capacity << 1)); \
        } \
        if ((sinxos_array_size(&(P)->points) + (N)) > sinxos_array_capacity(&(P)->points)) { \
            sinxos_array_resize(&(P)->points, ((P)->points.capacity << 1)); \
        } \
    } while(0)

/**********************
*      TYPEDEFS
 **********************/

typedef struct {
    sinxos_vector_path_t * path;
    sinxos_vector_draw_dsc_t dsc;
} sinxos_vector_draw_task;

/**********************
*  STATIC PROTOTYPES
 **********************/

static bool _is_identity_or_translation(const sinxos_matrix_t * matrix)
{
    return (matrix->m[0][0] == 1.0f &&
            matrix->m[0][1] == 0.0f &&
            matrix->m[1][0] == 0.0f &&
            matrix->m[1][1] == 1.0f &&
            matrix->m[2][0] == 0.0f &&
            matrix->m[2][1] == 0.0f &&
            matrix->m[2][2] == 1.0f);
}

static void _multiply_matrix(sinxos_matrix_t * matrix, const sinxos_matrix_t * mul)
{
    /*TODO: use NEON to optimize this function on ARM architecture.*/
    sinxos_matrix_t tmp;

    for(int y = 0; y < 3; y++) {
        for(int x = 0; x < 3; x++) {
            tmp.m[y][x] = (matrix->m[y][0] * mul->m[0][x])
                          + (matrix->m[y][1] * mul->m[1][x])
                          + (matrix->m[y][2] * mul->m[2][x]);
        }
    }

    memcpy(matrix, &tmp, sizeof(sinxos_matrix_t));
}

static void _copy_draw_dsc(sinxos_vector_draw_dsc_t * dst, const sinxos_vector_draw_dsc_t * src)
{
    dst->fill_dsc.style = src->fill_dsc.style;
    dst->fill_dsc.color = src->fill_dsc.color;
    dst->fill_dsc.opa = src->fill_dsc.opa;
    dst->fill_dsc.fill_rule = src->fill_dsc.fill_rule;
    dst->fill_dsc.gradient.style = src->fill_dsc.gradient.style;
    dst->fill_dsc.gradient.cx = src->fill_dsc.gradient.cx;
    dst->fill_dsc.gradient.cy = src->fill_dsc.gradient.cy;
    dst->fill_dsc.gradient.cr = src->fill_dsc.gradient.cr;
    dst->fill_dsc.gradient.spread = src->fill_dsc.gradient.spread;
    memcpy(&(dst->fill_dsc.gradient.grad), &(src->fill_dsc.gradient.grad), sizeof(sinxos_grad_dsc_t));
    memcpy(&(dst->fill_dsc.img_dsc), &(src->fill_dsc.img_dsc), sizeof(sinxos_draw_image_dsc_t));
    memcpy(&(dst->fill_dsc.matrix), &(src->fill_dsc.matrix), sizeof(sinxos_matrix_t));

    dst->stroke_dsc.style = src->stroke_dsc.style;
    dst->stroke_dsc.color = src->stroke_dsc.color;
    dst->stroke_dsc.opa = src->stroke_dsc.opa;
    dst->stroke_dsc.width = src->stroke_dsc.width;
    dst->stroke_dsc.cap = src->stroke_dsc.cap;
    dst->stroke_dsc.join = src->stroke_dsc.join;
    dst->stroke_dsc.miter_limit = src->stroke_dsc.miter_limit;
    sinxos_array_copy(&(dst->stroke_dsc.dash_pattern), &(src->stroke_dsc.dash_pattern));
    dst->stroke_dsc.gradient.style = src->stroke_dsc.gradient.style;
    dst->stroke_dsc.gradient.cx = src->stroke_dsc.gradient.cx;
    dst->stroke_dsc.gradient.cy = src->stroke_dsc.gradient.cy;
    dst->stroke_dsc.gradient.cr = src->stroke_dsc.gradient.cr;
    dst->stroke_dsc.gradient.spread = src->fill_dsc.gradient.spread;
    memcpy(&(dst->stroke_dsc.gradient.grad), &(src->stroke_dsc.gradient.grad), sizeof(sinxos_grad_dsc_t));
    memcpy(&(dst->stroke_dsc.matrix), &(src->stroke_dsc.matrix), sizeof(sinxos_matrix_t));

    dst->blend_mode = src->blend_mode;
    memcpy(&(dst->matrix), &(src->matrix), sizeof(sinxos_matrix_t));
    sinxos_area_copy(&(dst->scissor_area), &(src->scissor_area));
}
/**********************
*   GLOBAL FUNCTIONS
 **********************/

/* matrix functions */
void sinxos_matrix_identity(sinxos_matrix_t * matrix)
{
    matrix->m[0][0] = 1.0f;
    matrix->m[0][1] = 0.0f;
    matrix->m[0][2] = 0.0f;
    matrix->m[1][0] = 0.0f;
    matrix->m[1][1] = 1.0f;
    matrix->m[1][2] = 0.0f;
    matrix->m[2][0] = 0.0f;
    matrix->m[2][1] = 0.0f;
    matrix->m[2][2] = 1.0f;
}

void sinxos_matrix_translate(sinxos_matrix_t * matrix, float dx, float dy)
{
    if(_is_identity_or_translation(matrix)) {
        /*optimization for matrix translation.*/
        matrix->m[0][2] += dx;
        matrix->m[1][2] += dy;
        return;
    }

    sinxos_matrix_t tlm = {{
            {1.0f, 0.0f, dx},
            {0.0f, 1.0f, dy},
            {0.0f, 0.0f, 1.0f},
        }
    };

    _multiply_matrix(matrix, &tlm);
}

void sinxos_matrix_scale(sinxos_matrix_t * matrix, float scale_x, float scale_y)
{
    sinxos_matrix_t scm = {{
            {scale_x, 0.0f, 0.0f},
            {0.0f, scale_y, 0.0f},
            {0.0f, 0.0f, 1.0f},
        }
    };

    _multiply_matrix(matrix, &scm);
}

void sinxos_matrix_rotate(sinxos_matrix_t * matrix, float degree)
{
    float radian = degree / 180.0f * (float)M_PI;
    float cos_r = cosf(radian);
    float sin_r = sinf(radian);

    sinxos_matrix_t rtm = {{
            {cos_r, -sin_r, 0.0f},
            {sin_r, cos_r, 0.0f},
            {0.0f, 0.0f, 1.0f},
        }
    };

    _multiply_matrix(matrix, &rtm);
}

void sinxos_matrix_skew(sinxos_matrix_t * matrix, float skew_x, float skew_y)
{
    float rskew_x = skew_x / 180.0f * (float)M_PI;
    float rskew_y = skew_y / 180.0f * (float)M_PI;
    float tan_x = tanf(rskew_x);
    float tan_y = tanf(rskew_y);

    sinxos_matrix_t skm = {{
            {1.0f, tan_x, 0.0f},
            {tan_y, 1.0f, 0.0f},
            {0.0f, 0.0f, 1.0f},
        }
    };

    _multiply_matrix(matrix, &skm);
}

void sinxos_matrix_multiply(sinxos_matrix_t * matrix, const sinxos_matrix_t * m)
{
    _multiply_matrix(matrix, m);
}

/* path functions */
sinxos_vector_path_t * sinxos_vector_path_create(sinxos_vector_path_quality_t quality)
{
    sinxos_vector_path_t * path = malloc(sizeof(sinxos_vector_path_t));
    assert(path);
    memset(path, 0, sizeof(sinxos_vector_path_t));
    path->quality = quality;
    sinxos_array_init(&path->ops, 8, sizeof(uint8_t));
    sinxos_array_init(&path->points, 8, sizeof(sinxos_fpoint_t));
    return path;
}

void sinxos_vector_path_copy(sinxos_vector_path_t * target_path, const sinxos_vector_path_t * path)
{
    target_path->quality = path->quality;
    sinxos_array_copy(&target_path->ops, &path->ops);
    sinxos_array_copy(&target_path->points, &path->points);
}

void sinxos_vector_path_clear(sinxos_vector_path_t * path)
{
    sinxos_array_clear(&path->ops);
    sinxos_array_clear(&path->points);
}

void sinxos_vector_path_delete(sinxos_vector_path_t * path)
{
    sinxos_array_deinit(&path->ops);
    sinxos_array_deinit(&path->points);
    free(path);
}

void sinxos_vector_path_move_to(sinxos_vector_path_t * path, const sinxos_fpoint_t * p)
{
    CHECK_AND_RESIZE_PATH_CONTAINER(path, 1);

    uint8_t op = SINXOS_VECTOR_PATH_OP_MOVE_TO;
    sinxos_array_push_back(&path->ops, &op);
    sinxos_array_push_back(&path->points, p);
}

void sinxos_vector_path_line_to(sinxos_vector_path_t * path, const sinxos_fpoint_t * p)
{
    if(sinxos_array_is_empty(&path->ops)) {
        /*first op must be move_to*/
        return;
    }

    CHECK_AND_RESIZE_PATH_CONTAINER(path, 1);

    uint8_t op = SINXOS_VECTOR_PATH_OP_LINE_TO;
    sinxos_array_push_back(&path->ops, &op);
    sinxos_array_push_back(&path->points, p);
}

void sinxos_vector_path_quad_to(sinxos_vector_path_t * path, const sinxos_fpoint_t * p1, const sinxos_fpoint_t * p2)
{
    if(sinxos_array_is_empty(&path->ops)) {
        /*first op must be move_to*/
        return;
    }

    CHECK_AND_RESIZE_PATH_CONTAINER(path, 2);

    uint8_t op = SINXOS_VECTOR_PATH_OP_QUAD_TO;
    sinxos_array_push_back(&path->ops, &op);
    sinxos_array_push_back(&path->points, p1);
    sinxos_array_push_back(&path->points, p2);
}

void sinxos_vector_path_cubic_to(sinxos_vector_path_t * path, const sinxos_fpoint_t * p1, const sinxos_fpoint_t * p2,
                             const sinxos_fpoint_t * p3)
{
    if(sinxos_array_is_empty(&path->ops)) {
        /*first op must be move_to*/
        return;
    }

    CHECK_AND_RESIZE_PATH_CONTAINER(path, 3);

    uint8_t op = SINXOS_VECTOR_PATH_OP_CUBIC_TO;
    sinxos_array_push_back(&path->ops, &op);
    sinxos_array_push_back(&path->points, p1);
    sinxos_array_push_back(&path->points, p2);
    sinxos_array_push_back(&path->points, p3);
}

void sinxos_vector_path_close(sinxos_vector_path_t * path)
{
    if(sinxos_array_is_empty(&path->ops)) {
        /*first op must be move_to*/
        return;
    }

    CHECK_AND_RESIZE_PATH_CONTAINER(path, 1);

    uint8_t op = SINXOS_VECTOR_PATH_OP_CLOSE;
    sinxos_array_push_back(&path->ops, &op);
}

void sinxos_vector_path_append_rect(sinxos_vector_path_t * path, const sinxos_area_t * rect, float rx, float ry)
{
    float x = rect->x1;
    float y = rect->y1;
    float w = (float)sinxos_area_get_width(rect);
    float h = (float)sinxos_area_get_height(rect);

    float hw = w * 0.5f;
    float hh = h * 0.5f;

    if(rx > hw) rx = hw;
    if(ry > hh) ry = hh;

    if(rx == 0 && ry == 0) {
        sinxos_fpoint_t pt = {x, y};
        sinxos_vector_path_move_to(path, &pt);
        pt.x += w;
        sinxos_vector_path_line_to(path, &pt);
        pt.y += h;
        sinxos_vector_path_line_to(path, &pt);
        pt.x -= w;
        sinxos_vector_path_line_to(path, &pt);
        sinxos_vector_path_close(path);
    }
    else if(rx == hw && ry == hh) {
        sinxos_fpoint_t pt = {x + w * 0.5f, y + h * 0.5f};
        sinxos_vector_path_append_circle(path, &pt, rx, ry);
    }
    else {
        float hrx = rx * 0.5f;
        float hry = ry * 0.5f;
        sinxos_fpoint_t pt, pt2, pt3;

        pt.x = x + rx;
        pt.y = y;
        sinxos_vector_path_move_to(path, &pt);

        pt.x = x + w - rx;
        pt.y = y;
        sinxos_vector_path_line_to(path, &pt);

        pt.x = x + w - rx + hrx;
        pt.y = y;
        pt2.x = x + w;
        pt2.y = y + ry - hry;
        pt3.x = x + w;
        pt3.y = y + ry;
        sinxos_vector_path_cubic_to(path, &pt, &pt2, &pt3);

        pt.x = x + w;
        pt.y = y + h - ry;
        sinxos_vector_path_line_to(path, &pt);

        pt.x = x + w;
        pt.y = y + h - ry + hry;
        pt2.x = x + w - rx + hrx;
        pt2.y = y + h;
        pt3.x = x + w - rx;
        pt3.y = y + h;
        sinxos_vector_path_cubic_to(path, &pt, &pt2, &pt3);

        pt.x = x + rx;
        pt.y = y + h;
        sinxos_vector_path_line_to(path, &pt);

        pt.x = x + rx - hrx;
        pt.y = y + h;
        pt2.x = x;
        pt2.y = y + h - ry + hry;
        pt3.x = x;
        pt3.y = y + h - ry;
        sinxos_vector_path_cubic_to(path, &pt, &pt2, &pt3);

        pt.x = x;
        pt.y = y + ry;
        sinxos_vector_path_line_to(path, &pt);

        pt.x = x;
        pt.y = y + ry - hry;
        pt2.x = x + rx - hrx;
        pt2.y = y;
        pt3.x = x + rx;
        pt3.y = y;
        sinxos_vector_path_cubic_to(path, &pt, &pt2, &pt3);
        sinxos_vector_path_close(path);
    }
}

void sinxos_vector_path_append_circle(sinxos_vector_path_t * path, const sinxos_fpoint_t * c, float rx, float ry)
{
    float krx = rx * 0.552284f;
    float kry = ry * 0.552284f;
    float cx = c->x;
    float cy = c->y;

    sinxos_fpoint_t pt, pt2, pt3;
    pt.x = cx;
    pt.y = cy - ry;
    sinxos_vector_path_move_to(path, &pt);

    pt.x = cx + krx;
    pt.y = cy - ry;
    pt2.x = cx + rx;
    pt2.y = cy - kry;
    pt3.x = cx + rx;
    pt3.y = cy;
    sinxos_vector_path_cubic_to(path, &pt, &pt2, &pt3);

    pt.x = cx + rx;
    pt.y = cy + kry;
    pt2.x = cx + krx;
    pt2.y = cy + ry;
    pt3.x = cx;
    pt3.y = cy + ry;
    sinxos_vector_path_cubic_to(path, &pt, &pt2, &pt3);

    pt.x = cx - krx;
    pt.y = cy + ry;
    pt2.x = cx - rx;
    pt2.y = cy + kry;
    pt3.x = cx - rx;
    pt3.y = cy;
    sinxos_vector_path_cubic_to(path, &pt, &pt2, &pt3);

    pt.x = cx - rx;
    pt.y = cy - kry;
    pt2.x = cx - krx;
    pt2.y = cy - ry;
    pt3.x = cx;
    pt3.y = cy - ry;
    sinxos_vector_path_cubic_to(path, &pt, &pt2, &pt3);

    sinxos_vector_path_close(path);
}

void sinxos_vector_path_append_path(sinxos_vector_path_t * path, const sinxos_vector_path_t * subpath)
{
    uint32_t ops_size = sinxos_array_size(&path->ops);
    uint32_t nops_size = sinxos_array_size(&subpath->ops);
    uint32_t point_size = sinxos_array_size(&path->points);
    uint32_t npoint_size = sinxos_array_size(&subpath->points);

    sinxos_array_concat(&path->ops, &subpath->ops);
    path->ops.size = ops_size + nops_size;

    sinxos_array_concat(&path->points, &subpath->points);
    path->points.size = point_size + npoint_size;
}

/* draw dsc functions */

sinxos_vector_dsc_t * sinxos_vector_dsc_create(sinxos_layer_t * layer)
{
    sinxos_vector_dsc_t * dsc = malloc(sizeof(sinxos_vector_dsc_t));
    assert(dsc);
    memset(dsc, 0, sizeof(sinxos_vector_dsc_t));

    dsc->layer = layer;

    sinxos_vector_fill_dsc_t * fill_dsc = &(dsc->current_dsc.fill_dsc);
    fill_dsc->style = SINXOS_VECTOR_DRAW_STYLE_SOLID;
    fill_dsc->color = sinxos_color_to_32(sinxos_color_black(), 0xFF);
    fill_dsc->opa = SINXOS_OPA_COVER;
    fill_dsc->fill_rule = SINXOS_VECTOR_FILL_NONZERO;
    sinxos_matrix_identity(&(fill_dsc->matrix)); /*identity matrix*/

    sinxos_vector_stroke_dsc_t * stroke_dsc = &(dsc->current_dsc.stroke_dsc);
    stroke_dsc->style = SINXOS_VECTOR_DRAW_STYLE_SOLID;
    stroke_dsc->color = sinxos_color_to_32(sinxos_color_black(), 0xFF);
    stroke_dsc->opa = SINXOS_OPA_0; /*default no stroke*/
    stroke_dsc->width = 1.0f;
    stroke_dsc->cap = SINXOS_VECTOR_STROKE_CAP_BUTT;
    stroke_dsc->join = SINXOS_VECTOR_STROKE_JOIN_MITER;
    stroke_dsc->miter_limit = 4.0f;
    sinxos_matrix_identity(&(stroke_dsc->matrix)); /*identity matrix*/

    dsc->current_dsc.blend_mode = SINXOS_VECTOR_BLEND_SRC_OVER;
    dsc->current_dsc.scissor_area = layer->_clip_area;
    sinxos_matrix_identity(&(dsc->current_dsc.matrix)); /*identity matrix*/
    dsc->tasks.task_list = NULL;
    return dsc;
}

void sinxos_vector_dsc_delete(sinxos_vector_dsc_t * dsc)
{
    if(dsc->tasks.task_list) {
        sinxos_ll_t * task_list = dsc->tasks.task_list;
        _sinxos_vector_for_each_destroy_tasks(task_list, NULL, NULL);
        dsc->tasks.task_list = NULL;
    }
    sinxos_array_deinit(&(dsc->current_dsc.stroke_dsc.dash_pattern));
    free(dsc);
}

void sinxos_vector_dsc_set_blend_mode(sinxos_vector_dsc_t * dsc, sinxos_vector_blend_t blend)
{
    dsc->current_dsc.blend_mode = blend;
}

void sinxos_vector_dsc_set_transform(sinxos_vector_dsc_t * dsc, const sinxos_matrix_t * matrix)
{
    memcpy(&(dsc->current_dsc.matrix), matrix, sizeof(sinxos_matrix_t));
}

void sinxos_vector_dsc_set_fill_color(sinxos_vector_dsc_t * dsc, sinxos_color_t color)
{
    dsc->current_dsc.fill_dsc.style = SINXOS_VECTOR_DRAW_STYLE_SOLID;
    dsc->current_dsc.fill_dsc.color = sinxos_color_to_32(color, 0xFF);
}

void sinxos_vector_dsc_set_fill_color32(sinxos_vector_dsc_t * dsc, sinxos_color32_t color)
{
    dsc->current_dsc.fill_dsc.style = SINXOS_VECTOR_DRAW_STYLE_SOLID;
    dsc->current_dsc.fill_dsc.color = color;
}

void sinxos_vector_dsc_set_fill_opa(sinxos_vector_dsc_t * dsc, sinxos_opa_t opa)
{
    dsc->current_dsc.fill_dsc.opa = opa;
}

void sinxos_vector_dsc_set_fill_rule(sinxos_vector_dsc_t * dsc, sinxos_vector_fill_t rule)
{
    dsc->current_dsc.fill_dsc.fill_rule = rule;
}

void sinxos_vector_dsc_set_fill_image(sinxos_vector_dsc_t * dsc, const sinxos_draw_image_dsc_t * img_dsc)
{
    dsc->current_dsc.fill_dsc.style = SINXOS_VECTOR_DRAW_STYLE_PATTERN;
    memcpy(&(dsc->current_dsc.fill_dsc.img_dsc), img_dsc, sizeof(sinxos_draw_image_dsc_t));
}

void sinxos_vector_dsc_set_fill_linear_gradient(sinxos_vector_dsc_t * dsc, const sinxos_grad_dsc_t * grad,
                                            sinxos_vector_gradient_spread_t spread)
{
    dsc->current_dsc.fill_dsc.style = SINXOS_VECTOR_DRAW_STYLE_GRADIENT;
    dsc->current_dsc.fill_dsc.gradient.style = SINXOS_VECTOR_GRADIENT_STYLE_LINEAR;
    dsc->current_dsc.fill_dsc.gradient.spread = spread;
    memcpy(&(dsc->current_dsc.fill_dsc.gradient.grad), grad, sizeof(sinxos_grad_dsc_t));
}

void sinxos_vector_dsc_set_fill_radial_gradient(sinxos_vector_dsc_t * dsc, const sinxos_grad_dsc_t * grad, float cx, float cy,
                                            float radius, sinxos_vector_gradient_spread_t spread)
{
    dsc->current_dsc.fill_dsc.style = SINXOS_VECTOR_DRAW_STYLE_GRADIENT;
    dsc->current_dsc.fill_dsc.gradient.style = SINXOS_VECTOR_GRADIENT_STYLE_RADIAL;
    dsc->current_dsc.fill_dsc.gradient.cx = cx;
    dsc->current_dsc.fill_dsc.gradient.cy = cy;
    dsc->current_dsc.fill_dsc.gradient.cr = radius;
    dsc->current_dsc.fill_dsc.gradient.spread = spread;
    memcpy(&(dsc->current_dsc.fill_dsc.gradient.grad), grad, sizeof(sinxos_grad_dsc_t));
}

void sinxos_vector_dsc_set_fill_transform(sinxos_vector_dsc_t * dsc, const sinxos_matrix_t * matrix)
{
    memcpy(&(dsc->current_dsc.fill_dsc.matrix), matrix, sizeof(sinxos_matrix_t));
}

void sinxos_vector_dsc_set_stroke_transform(sinxos_vector_dsc_t * dsc, const sinxos_matrix_t * matrix)
{
    memcpy(&(dsc->current_dsc.stroke_dsc.matrix), matrix, sizeof(sinxos_matrix_t));
}

void sinxos_vector_dsc_set_stroke_color32(sinxos_vector_dsc_t * dsc, sinxos_color32_t color)
{
    dsc->current_dsc.stroke_dsc.style = SINXOS_VECTOR_DRAW_STYLE_SOLID;
    dsc->current_dsc.stroke_dsc.color = color;
}

void sinxos_vector_dsc_set_stroke_color(sinxos_vector_dsc_t * dsc, sinxos_color_t color)
{
    dsc->current_dsc.stroke_dsc.style = SINXOS_VECTOR_DRAW_STYLE_SOLID;
    dsc->current_dsc.stroke_dsc.color = sinxos_color_to_32(color, 0xFF);
}

void sinxos_vector_dsc_set_stroke_opa(sinxos_vector_dsc_t * dsc, sinxos_opa_t opa)
{
    dsc->current_dsc.stroke_dsc.opa = opa;
}

void sinxos_vector_dsc_set_stroke_width(sinxos_vector_dsc_t * dsc, float width)
{
    dsc->current_dsc.stroke_dsc.width = width;
}

void sinxos_vector_dsc_set_stroke_dash(sinxos_vector_dsc_t * dsc, float * dash_pattern, uint16_t dash_count)
{
    sinxos_array_t * dash_array = &(dsc->current_dsc.stroke_dsc.dash_pattern);
    if(dash_pattern) {
        sinxos_array_clear(dash_array);
        if(sinxos_array_capacity(dash_array) == 0) {
            sinxos_array_init(dash_array, dash_count, sizeof(float));
        }
        else {
            sinxos_array_resize(dash_array, dash_count);
        }
        for(uint16_t i = 0; i < dash_count; i++) {
            sinxos_array_push_back(dash_array, &dash_pattern[i]);
        }
    }
    else {   /*clear dash*/
        sinxos_array_clear(dash_array);
    }
}

void sinxos_vector_dsc_set_stroke_cap(sinxos_vector_dsc_t * dsc, sinxos_vector_stroke_cap_t cap)
{
    dsc->current_dsc.stroke_dsc.cap = cap;
}

void sinxos_vector_dsc_set_stroke_join(sinxos_vector_dsc_t * dsc, sinxos_vector_stroke_join_t join)
{
    dsc->current_dsc.stroke_dsc.join = join;
}

void sinxos_vector_dsc_set_stroke_miter_limit(sinxos_vector_dsc_t * dsc, uint16_t miter_limit)
{
    dsc->current_dsc.stroke_dsc.miter_limit = miter_limit;
}

void sinxos_vector_dsc_set_stroke_linear_gradient(sinxos_vector_dsc_t * dsc, const sinxos_grad_dsc_t * grad,
                                              sinxos_vector_gradient_spread_t spread)
{
    dsc->current_dsc.stroke_dsc.style = SINXOS_VECTOR_DRAW_STYLE_GRADIENT;
    dsc->current_dsc.stroke_dsc.gradient.style = SINXOS_VECTOR_GRADIENT_STYLE_LINEAR;
    dsc->current_dsc.stroke_dsc.gradient.spread = spread;
    memcpy(&(dsc->current_dsc.stroke_dsc.gradient.grad), grad, sizeof(sinxos_grad_dsc_t));
}

void sinxos_vector_dsc_set_stroke_radial_gradient(sinxos_vector_dsc_t * dsc, const sinxos_grad_dsc_t * grad, float cx, float cy,
                                              float radius, sinxos_vector_gradient_spread_t spread)
{
    dsc->current_dsc.stroke_dsc.style = SINXOS_VECTOR_DRAW_STYLE_GRADIENT;
    dsc->current_dsc.stroke_dsc.gradient.style = SINXOS_VECTOR_GRADIENT_STYLE_RADIAL;
    dsc->current_dsc.stroke_dsc.gradient.cx = cx;
    dsc->current_dsc.stroke_dsc.gradient.cy = cy;
    dsc->current_dsc.stroke_dsc.gradient.cr = radius;
    dsc->current_dsc.stroke_dsc.gradient.spread = spread;
    memcpy(&(dsc->current_dsc.stroke_dsc.gradient.grad), grad, sizeof(sinxos_grad_dsc_t));
}

/* draw functions */
void sinxos_vector_dsc_add_path(sinxos_vector_dsc_t * dsc, const sinxos_vector_path_t * path)
{
    sinxos_area_t rect;
    if(!_sinxos_area_intersect(&rect, &(dsc->layer->_clip_area), &(dsc->current_dsc.scissor_area))) {
        return;
    }

    if(dsc->current_dsc.fill_dsc.opa == 0
       && dsc->current_dsc.stroke_dsc.opa == 0) {
        return;
    }

    if(!dsc->tasks.task_list) {
        dsc->tasks.task_list = malloc(sizeof(sinxos_ll_t));
        assert(dsc->tasks.task_list);
        sinxos_ll_init(dsc->tasks.task_list, sizeof(sinxos_vector_draw_task));
    }

    sinxos_vector_draw_task * new_task = (sinxos_vector_draw_task *)sinxos_ll_ins_tail(dsc->tasks.task_list);
    memset(new_task, 0, sizeof(sinxos_vector_draw_task));

    new_task->path = sinxos_vector_path_create(0);

    _copy_draw_dsc(&(new_task->dsc), &(dsc->current_dsc));
    sinxos_vector_path_copy(new_task->path, path);
    new_task->dsc.scissor_area = rect;
}

void sinxos_vector_clear_area(sinxos_vector_dsc_t * dsc, const sinxos_area_t * rect)
{
    sinxos_area_t r;
    if(!_sinxos_area_intersect(&r, &(dsc->layer->_clip_area), &(dsc->current_dsc.scissor_area))) {
        return;
    }

    if(!dsc->tasks.task_list) {
        dsc->tasks.task_list = malloc(sizeof(sinxos_ll_t));
        assert(dsc->tasks.task_list);
        sinxos_ll_init(dsc->tasks.task_list, sizeof(sinxos_vector_draw_task));
    }

    sinxos_vector_draw_task * new_task = (sinxos_vector_draw_task *)sinxos_ll_ins_tail(dsc->tasks.task_list);
    memset(new_task, 0, sizeof(sinxos_vector_draw_task));

    new_task->dsc.fill_dsc.color = dsc->current_dsc.fill_dsc.color;
    sinxos_area_copy(&(new_task->dsc.scissor_area), rect);
}

void sinxos_draw_vector(sinxos_vector_dsc_t * dsc)
{
    if(!dsc->tasks.task_list) {
        return;
    }

    sinxos_layer_t * layer = dsc->layer;

    sinxos_draw_task_t * t = sinxos_draw_add_task(layer, &(layer->_clip_area));
    t->type = SINXOS_DRAW_TASK_TYPE_VECTOR;
    t->draw_dsc = malloc(sizeof(sinxos_draw_vector_task_dsc_t));
    memcpy(t->draw_dsc, &(dsc->tasks), sizeof(sinxos_draw_vector_task_dsc_t));
    sinxos_draw_finalize_task_creation(layer, t);
    dsc->tasks.task_list = NULL;
}

/* draw dsc transform */
void sinxos_vector_dsc_identity(sinxos_vector_dsc_t * dsc)
{
    sinxos_matrix_identity(&(dsc->current_dsc.matrix)); /*identity matrix*/
}

void sinxos_vector_dsc_scale(sinxos_vector_dsc_t * dsc, float scale_x, float scale_y)
{
    sinxos_matrix_scale(&(dsc->current_dsc.matrix), scale_x, scale_y);
}

void sinxos_vector_dsc_rotate(sinxos_vector_dsc_t * dsc, float degree)
{
    sinxos_matrix_rotate(&(dsc->current_dsc.matrix), degree);
}

void sinxos_vector_dsc_translate(sinxos_vector_dsc_t * dsc, float tx, float ty)
{
    sinxos_matrix_translate(&(dsc->current_dsc.matrix), tx, ty);
}

void sinxos_vector_dsc_skew(sinxos_vector_dsc_t * dsc, float skew_x, float skew_y)
{
    sinxos_matrix_skew(&(dsc->current_dsc.matrix), skew_x, skew_y);
}

void _sinxos_vector_for_each_destroy_tasks(sinxos_ll_t * task_list, vector_draw_task_cb cb, void * data)
{
    sinxos_vector_draw_task * task = sinxos_ll_get_head(task_list);
    sinxos_vector_draw_task * next_task = NULL;

    while(task != NULL) {
        next_task = sinxos_ll_get_next(task_list, task);
        sinxos_ll_remove(task_list, task);

        if(cb) {
            cb(data, task->path, &(task->dsc));
        }

        if(task->path) {
            sinxos_vector_path_delete(task->path);
        }
        sinxos_array_deinit(&(task->dsc.stroke_dsc.dash_pattern));

        free(task);
        task = next_task;
    }
    free(task_list);
}
#endif /* CONFIG_USE_VECTOR_GRAPHIC */
