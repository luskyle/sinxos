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

#include "sinxos/gui/core/draw/sinxos-draw-image.h"
#include "sinxos/math/math.h"
#include "sinxos/log/sinxos-log.h"
#include "sinxos/string.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/sinxos-display.h"
#include "sinxos/gui/core/sinxos-gui-refresh.h"


static void img_decode_and_draw(sinxos_draw_unit_t * draw_unit, const sinxos_draw_image_dsc_t * draw_dsc,
                                sinxos_image_decoder_dsc_t * decoder_dsc, sinxos_area_t * relative_decoded_area,
                                const sinxos_area_t * img_area, const sinxos_area_t * clipped_img_area,
                                sinxos_draw_image_core_cb draw_core_cb);


void sinxos_draw_image_dsc_init(sinxos_draw_image_dsc_t * dsc)
{
    memset(dsc, 0, sizeof(sinxos_draw_image_dsc_t));
    dsc->recolor = sinxos_color_black();
    dsc->opa = SINXOS_OPA_COVER;
    dsc->scale_x = SINXOS_SCALE_NONE;
    dsc->scale_y = SINXOS_SCALE_NONE;
    dsc->antialias = CONFIG_COLOR_DEPTH > 8 ? 1 : 0;
    dsc->base.dsc_size = sizeof(sinxos_draw_image_dsc_t);
}

void sinxos_draw_layer(sinxos_layer_t * layer, const sinxos_draw_image_dsc_t * dsc, const sinxos_area_t * coords)
{
    sinxos_draw_task_t * t = sinxos_draw_add_task(layer, coords);

    t->draw_dsc = malloc(sizeof(*dsc));
    memcpy(t->draw_dsc, dsc, sizeof(*dsc));
    t->type = SINXOS_DRAW_TASK_TYPE_LAYER;
    t->state = SINXOS_DRAW_TASK_STATE_WAITING;

    _sinxos_image_buf_get_transformed_area(&t->_real_area, sinxos_area_get_width(coords), sinxos_area_get_height(coords),
                                        dsc->rotation, dsc->scale_x, dsc->scale_y, &dsc->pivot);
    sinxos_area_move(&t->_real_area, coords->x1, coords->y1);

    sinxos_layer_t * layer_to_draw = (sinxos_layer_t *)dsc->src;
    layer_to_draw->all_tasks_added = true;

    sinxos_draw_finalize_task_creation(layer, t);
}

void sinxos_draw_image(sinxos_layer_t * layer, const sinxos_draw_image_dsc_t * dsc, const sinxos_area_t * coords)
{
    if(dsc->src == NULL) {
        SINXOS_LOG_WARN("Image draw: src is NULL");
        return;
    }
    if(dsc->opa <= SINXOS_OPA_MIN) return;

    ;

    sinxos_draw_image_dsc_t * new_image_dsc = malloc(sizeof(*dsc));
    memcpy(new_image_dsc, dsc, sizeof(*dsc));
    bool res = sinxos_image_decoder_get_info(new_image_dsc->src, &new_image_dsc->header);
    if(res != true) {
        SINXOS_LOG_WARN("Couldn't get info about the image");
        free(new_image_dsc);
        return;
    }

    sinxos_draw_task_t * t = sinxos_draw_add_task(layer, coords);
    t->draw_dsc = new_image_dsc;
    t->type = SINXOS_DRAW_TASK_TYPE_IMAGE;

    _sinxos_image_buf_get_transformed_area(&t->_real_area, sinxos_area_get_width(coords), sinxos_area_get_height(coords),
                                        dsc->rotation, dsc->scale_x, dsc->scale_y, &dsc->pivot);
    sinxos_area_move(&t->_real_area, coords->x1, coords->y1);

    sinxos_draw_finalize_task_creation(layer, t);
    ;
}

sinxos_image_src_t sinxos_image_src_get_type(const void * src)
{
    if(src == NULL) return SINXOS_IMAGE_SRC_UNKNOWN;
    const uint8_t * u8_p = src;

    /*The first byte shows the type of the image source*/
    if(u8_p[0] >= 0x20 && u8_p[0] <= 0x7F) {
        return SINXOS_IMAGE_SRC_FILE; /*If it's an ASCII character then it's file name*/
    }
    else if(u8_p[0] >= 0x80) {
        return SINXOS_IMAGE_SRC_SYMBOL; /*Symbols begins after 0x7F*/
    }
    else {
        return SINXOS_IMAGE_SRC_VARIABLE; /*`sinxos_image_dsc_t` is draw to the first byte < 0x20*/
    }
}

void _sinxos_draw_image_normal_helper(sinxos_draw_unit_t * draw_unit, const sinxos_draw_image_dsc_t * draw_dsc,
                                  const sinxos_area_t * coords, sinxos_draw_image_core_cb draw_core_cb)
{
    if(draw_core_cb == NULL) {
        SINXOS_LOG_WARN("draw_core_cb is NULL");
        return;
    }

    sinxos_area_t draw_area;
    sinxos_area_copy(&draw_area, coords);
    if(draw_dsc->rotation || draw_dsc->scale_x != SINXOS_SCALE_NONE || draw_dsc->scale_y != SINXOS_SCALE_NONE) {
        int32_t w = sinxos_area_get_width(coords);
        int32_t h = sinxos_area_get_height(coords);

        _sinxos_image_buf_get_transformed_area(&draw_area, w, h, draw_dsc->rotation, draw_dsc->scale_x, draw_dsc->scale_y,
                                           &draw_dsc->pivot);

        draw_area.x1 += coords->x1;
        draw_area.y1 += coords->y1;
        draw_area.x2 += coords->x1;
        draw_area.y2 += coords->y1;
    }

    sinxos_area_t clipped_img_area;
    if(!_sinxos_area_intersect(&clipped_img_area, &draw_area, draw_unit->clip_area)) {
        return;
    }

    sinxos_image_decoder_dsc_t decoder_dsc;
    bool res = sinxos_image_decoder_open(&decoder_dsc, draw_dsc->src, NULL);
    if(res != true) {
        SINXOS_LOG_ERROR("Failed to open image");
        return;
    }

    img_decode_and_draw(draw_unit, draw_dsc, &decoder_dsc, NULL, coords, &clipped_img_area, draw_core_cb);

    sinxos_image_decoder_close(&decoder_dsc);
}

void _sinxos_draw_image_tiled_helper(sinxos_draw_unit_t * draw_unit, const sinxos_draw_image_dsc_t * draw_dsc,
                                 const sinxos_area_t * coords, sinxos_draw_image_core_cb draw_core_cb)
{
    if(draw_core_cb == NULL) {
        SINXOS_LOG_WARN("draw_core_cb is NULL");
        return;
    }

    sinxos_image_decoder_dsc_t decoder_dsc;
    bool res = sinxos_image_decoder_open(&decoder_dsc, draw_dsc->src, NULL);
    if(res != true) {
        SINXOS_LOG_ERROR("Failed to open image");
        return;
    }

    int32_t img_w = draw_dsc->header.w;
    int32_t img_h = draw_dsc->header.h;

    sinxos_area_t tile_area = *coords;
    sinxos_area_set_width(&tile_area, img_w);
    sinxos_area_set_height(&tile_area, img_h);

    int32_t tile_x_start = tile_area.x1;

    sinxos_area_t relative_decoded_area = {
        .x1 = SINXOS_COORD_MIN,
        .y1 = SINXOS_COORD_MIN,
        .x2 = SINXOS_COORD_MIN,
        .y2 = SINXOS_COORD_MIN,
    };

    while(tile_area.y1 <= draw_unit->clip_area->y2) {
        while(tile_area.x1 <= draw_unit->clip_area->x2) {

            sinxos_area_t clipped_img_area;
            if(_sinxos_area_intersect(&clipped_img_area, &tile_area, draw_unit->clip_area)) {
                img_decode_and_draw(draw_unit, draw_dsc, &decoder_dsc, &relative_decoded_area, &tile_area, &clipped_img_area,
                                    draw_core_cb);
            }

            tile_area.x1 += img_w;
            tile_area.x2 += img_w;
        }

        tile_area.y1 += img_h;
        tile_area.y2 += img_h;
        tile_area.x1 = tile_x_start;
        tile_area.x2 = tile_x_start + img_w - 1;
    }

    sinxos_image_decoder_close(&decoder_dsc);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void img_decode_and_draw(sinxos_draw_unit_t * draw_unit, const sinxos_draw_image_dsc_t * draw_dsc,
                                sinxos_image_decoder_dsc_t * decoder_dsc, sinxos_area_t * relative_decoded_area,
                                const sinxos_area_t * img_area, const sinxos_area_t * clipped_img_area,
                                sinxos_draw_image_core_cb draw_core_cb)
{
    sinxos_draw_image_sup_t sup;
    sup.alpha_color = draw_dsc->recolor;
    sup.palette = decoder_dsc->palette;
    sup.palette_size = decoder_dsc->palette_size;

    /*The whole image is available, just draw it*/
    if(decoder_dsc->decoded && (relative_decoded_area == NULL || relative_decoded_area->x1 == SINXOS_COORD_MIN)) {
        draw_core_cb(draw_unit, draw_dsc, decoder_dsc, &sup, img_area, clipped_img_area);
    }
    /*Draw in smaller pieces*/
    else {
        sinxos_area_t relative_full_area_to_decode = *clipped_img_area;
        sinxos_area_move(&relative_full_area_to_decode, -img_area->x1, -img_area->y1);
        sinxos_area_t tmp;
        if(relative_decoded_area == NULL) relative_decoded_area = &tmp;
        relative_decoded_area->x1 = SINXOS_COORD_MIN;
        relative_decoded_area->y1 = SINXOS_COORD_MIN;
        relative_decoded_area->x2 = SINXOS_COORD_MIN;
        relative_decoded_area->y2 = SINXOS_COORD_MIN;
        bool res = true;

        while(res == true) {
            res = sinxos_image_decoder_get_area(decoder_dsc, &relative_full_area_to_decode, relative_decoded_area);

            sinxos_area_t absolute_decoded_area = *relative_decoded_area;
            sinxos_area_move(&absolute_decoded_area, img_area->x1, img_area->y1);
            if(res == true) {
                /*Limit draw area to the current decoded area and draw the image*/
                sinxos_area_t clipped_img_area_sub;
                if(_sinxos_area_intersect(&clipped_img_area_sub, clipped_img_area, &absolute_decoded_area)) {
                    draw_core_cb(draw_unit, draw_dsc, decoder_dsc, &sup,
                                 &absolute_decoded_area, &clipped_img_area_sub);
                }
            }
        }
    }
}
