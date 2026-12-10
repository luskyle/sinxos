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

#include "sinxos/gui/core/draw/ltd-draw-image.h"
#include "sinxos/math/math.h"
#include "sinxos/log/ltd-log.h"
#include "sinxos/string.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/ltd-display.h"
#include "sinxos/gui/core/ltd-gui-refresh.h"


static void img_decode_and_draw(ltd_draw_unit_t * draw_unit, const ltd_draw_image_dsc_t * draw_dsc,
                                ltd_image_decoder_dsc_t * decoder_dsc, ltd_area_t * relative_decoded_area,
                                const ltd_area_t * img_area, const ltd_area_t * clipped_img_area,
                                ltd_draw_image_core_cb draw_core_cb);


void ltd_draw_image_dsc_init(ltd_draw_image_dsc_t * dsc)
{
    memset(dsc, 0, sizeof(ltd_draw_image_dsc_t));
    dsc->recolor = ltd_color_black();
    dsc->opa = LTD_OPA_COVER;
    dsc->scale_x = LTD_SCALE_NONE;
    dsc->scale_y = LTD_SCALE_NONE;
    dsc->antialias = CONFIG_COLOR_DEPTH > 8 ? 1 : 0;
    dsc->base.dsc_size = sizeof(ltd_draw_image_dsc_t);
}

void ltd_draw_layer(ltd_layer_t * layer, const ltd_draw_image_dsc_t * dsc, const ltd_area_t * coords)
{
    ltd_draw_task_t * t = ltd_draw_add_task(layer, coords);

    t->draw_dsc = malloc(sizeof(*dsc));
    memcpy(t->draw_dsc, dsc, sizeof(*dsc));
    t->type = LTD_DRAW_TASK_TYPE_LAYER;
    t->state = LTD_DRAW_TASK_STATE_WAITING;

    _ltd_image_buf_get_transformed_area(&t->_real_area, ltd_area_get_width(coords), ltd_area_get_height(coords),
                                        dsc->rotation, dsc->scale_x, dsc->scale_y, &dsc->pivot);
    ltd_area_move(&t->_real_area, coords->x1, coords->y1);

    ltd_layer_t * layer_to_draw = (ltd_layer_t *)dsc->src;
    layer_to_draw->all_tasks_added = true;

    ltd_draw_finalize_task_creation(layer, t);
}

void ltd_draw_image(ltd_layer_t * layer, const ltd_draw_image_dsc_t * dsc, const ltd_area_t * coords)
{
    if(dsc->src == NULL) {
        LTD_LOG_WARN("Image draw: src is NULL");
        return;
    }
    if(dsc->opa <= LTD_OPA_MIN) return;

    ;

    ltd_draw_image_dsc_t * new_image_dsc = malloc(sizeof(*dsc));
    memcpy(new_image_dsc, dsc, sizeof(*dsc));
    bool res = ltd_image_decoder_get_info(new_image_dsc->src, &new_image_dsc->header);
    if(res != true) {
        LTD_LOG_WARN("Couldn't get info about the image");
        free(new_image_dsc);
        return;
    }

    ltd_draw_task_t * t = ltd_draw_add_task(layer, coords);
    t->draw_dsc = new_image_dsc;
    t->type = LTD_DRAW_TASK_TYPE_IMAGE;

    _ltd_image_buf_get_transformed_area(&t->_real_area, ltd_area_get_width(coords), ltd_area_get_height(coords),
                                        dsc->rotation, dsc->scale_x, dsc->scale_y, &dsc->pivot);
    ltd_area_move(&t->_real_area, coords->x1, coords->y1);

    ltd_draw_finalize_task_creation(layer, t);
    ;
}

ltd_image_src_t ltd_image_src_get_type(const void * src)
{
    if(src == NULL) return LTD_IMAGE_SRC_UNKNOWN;
    const uint8_t * u8_p = src;

    /*The first byte shows the type of the image source*/
    if(u8_p[0] >= 0x20 && u8_p[0] <= 0x7F) {
        return LTD_IMAGE_SRC_FILE; /*If it's an ASCII character then it's file name*/
    }
    else if(u8_p[0] >= 0x80) {
        return LTD_IMAGE_SRC_SYMBOL; /*Symbols begins after 0x7F*/
    }
    else {
        return LTD_IMAGE_SRC_VARIABLE; /*`ltd_image_dsc_t` is draw to the first byte < 0x20*/
    }
}

void _ltd_draw_image_normal_helper(ltd_draw_unit_t * draw_unit, const ltd_draw_image_dsc_t * draw_dsc,
                                  const ltd_area_t * coords, ltd_draw_image_core_cb draw_core_cb)
{
    if(draw_core_cb == NULL) {
        LTD_LOG_WARN("draw_core_cb is NULL");
        return;
    }

    ltd_area_t draw_area;
    ltd_area_copy(&draw_area, coords);
    if(draw_dsc->rotation || draw_dsc->scale_x != LTD_SCALE_NONE || draw_dsc->scale_y != LTD_SCALE_NONE) {
        int32_t w = ltd_area_get_width(coords);
        int32_t h = ltd_area_get_height(coords);

        _ltd_image_buf_get_transformed_area(&draw_area, w, h, draw_dsc->rotation, draw_dsc->scale_x, draw_dsc->scale_y,
                                           &draw_dsc->pivot);

        draw_area.x1 += coords->x1;
        draw_area.y1 += coords->y1;
        draw_area.x2 += coords->x1;
        draw_area.y2 += coords->y1;
    }

    ltd_area_t clipped_img_area;
    if(!_ltd_area_intersect(&clipped_img_area, &draw_area, draw_unit->clip_area)) {
        return;
    }

    ltd_image_decoder_dsc_t decoder_dsc;
    bool res = ltd_image_decoder_open(&decoder_dsc, draw_dsc->src, NULL);
    if(res != true) {
        LTD_LOG_ERROR("Failed to open image");
        return;
    }

    img_decode_and_draw(draw_unit, draw_dsc, &decoder_dsc, NULL, coords, &clipped_img_area, draw_core_cb);

    ltd_image_decoder_close(&decoder_dsc);
}

void _ltd_draw_image_tiled_helper(ltd_draw_unit_t * draw_unit, const ltd_draw_image_dsc_t * draw_dsc,
                                 const ltd_area_t * coords, ltd_draw_image_core_cb draw_core_cb)
{
    if(draw_core_cb == NULL) {
        LTD_LOG_WARN("draw_core_cb is NULL");
        return;
    }

    ltd_image_decoder_dsc_t decoder_dsc;
    bool res = ltd_image_decoder_open(&decoder_dsc, draw_dsc->src, NULL);
    if(res != true) {
        LTD_LOG_ERROR("Failed to open image");
        return;
    }

    int32_t img_w = draw_dsc->header.w;
    int32_t img_h = draw_dsc->header.h;

    ltd_area_t tile_area = *coords;
    ltd_area_set_width(&tile_area, img_w);
    ltd_area_set_height(&tile_area, img_h);

    int32_t tile_x_start = tile_area.x1;

    ltd_area_t relative_decoded_area = {
        .x1 = LTD_COORD_MIN,
        .y1 = LTD_COORD_MIN,
        .x2 = LTD_COORD_MIN,
        .y2 = LTD_COORD_MIN,
    };

    while(tile_area.y1 <= draw_unit->clip_area->y2) {
        while(tile_area.x1 <= draw_unit->clip_area->x2) {

            ltd_area_t clipped_img_area;
            if(_ltd_area_intersect(&clipped_img_area, &tile_area, draw_unit->clip_area)) {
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

    ltd_image_decoder_close(&decoder_dsc);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void img_decode_and_draw(ltd_draw_unit_t * draw_unit, const ltd_draw_image_dsc_t * draw_dsc,
                                ltd_image_decoder_dsc_t * decoder_dsc, ltd_area_t * relative_decoded_area,
                                const ltd_area_t * img_area, const ltd_area_t * clipped_img_area,
                                ltd_draw_image_core_cb draw_core_cb)
{
    ltd_draw_image_sup_t sup;
    sup.alpha_color = draw_dsc->recolor;
    sup.palette = decoder_dsc->palette;
    sup.palette_size = decoder_dsc->palette_size;

    /*The whole image is available, just draw it*/
    if(decoder_dsc->decoded && (relative_decoded_area == NULL || relative_decoded_area->x1 == LTD_COORD_MIN)) {
        draw_core_cb(draw_unit, draw_dsc, decoder_dsc, &sup, img_area, clipped_img_area);
    }
    /*Draw in smaller pieces*/
    else {
        ltd_area_t relative_full_area_to_decode = *clipped_img_area;
        ltd_area_move(&relative_full_area_to_decode, -img_area->x1, -img_area->y1);
        ltd_area_t tmp;
        if(relative_decoded_area == NULL) relative_decoded_area = &tmp;
        relative_decoded_area->x1 = LTD_COORD_MIN;
        relative_decoded_area->y1 = LTD_COORD_MIN;
        relative_decoded_area->x2 = LTD_COORD_MIN;
        relative_decoded_area->y2 = LTD_COORD_MIN;
        bool res = true;

        while(res == true) {
            res = ltd_image_decoder_get_area(decoder_dsc, &relative_full_area_to_decode, relative_decoded_area);

            ltd_area_t absolute_decoded_area = *relative_decoded_area;
            ltd_area_move(&absolute_decoded_area, img_area->x1, img_area->y1);
            if(res == true) {
                /*Limit draw area to the current decoded area and draw the image*/
                ltd_area_t clipped_img_area_sub;
                if(_ltd_area_intersect(&clipped_img_area_sub, clipped_img_area, &absolute_decoded_area)) {
                    draw_core_cb(draw_unit, draw_dsc, decoder_dsc, &sup,
                                 &absolute_decoded_area, &clipped_img_area_sub);
                }
            }
        }
    }
}
