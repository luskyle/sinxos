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

#include "sinxos/gui/core/draw/sinxos-draw.h"


#ifdef CONFIG_USE_SW
#ifdef CONFIG_SW_COMPLEX

#include "sinxos/math/math.h"
#include "sinxos/log/sinxos-log.h"
#include "sinxos/string.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/draw/sw/sinxos-draw-sw.h"
#include "sinxos/gui/core/draw/sw/sinxos-draw-sw-mask.h"

void sinxos_draw_sw_mask_rect(sinxos_draw_unit_t * draw_unit, const sinxos_draw_mask_rect_dsc_t * dsc, const sinxos_area_t * coords)
{
    sinxos_area_t draw_area;
    if(!_sinxos_area_intersect(&draw_area, &dsc->area, draw_unit->clip_area)) {
        return;
    }

    sinxos_layer_t * target_layer = draw_unit->target_layer;
    sinxos_area_t * buf_area = &target_layer->buf_area;
    sinxos_area_t clear_area;

    void * draw_buf = target_layer->draw_buf;

    /*Clear the top part*/
    sinxos_area_set(&clear_area, draw_unit->clip_area->x1, draw_unit->clip_area->y1, draw_unit->clip_area->x2,
                dsc->area.y1 - 1);
    sinxos_area_move(&clear_area, -buf_area->x1, -buf_area->y1);
    sinxos_draw_buf_clear(draw_buf, &clear_area);

    /*Clear the bottom part*/
    sinxos_area_set(&clear_area, draw_unit->clip_area->x1, dsc->area.y2 + 1, draw_unit->clip_area->x2,
                draw_unit->clip_area->y2);
    sinxos_area_move(&clear_area, -buf_area->x1, -buf_area->y1);
    sinxos_draw_buf_clear(draw_buf, &clear_area);

    /*Clear the left part*/
    sinxos_area_set(&clear_area, draw_unit->clip_area->x1, dsc->area.y1, dsc->area.x1 - 1, dsc->area.y2);
    sinxos_area_move(&clear_area, -buf_area->x1, -buf_area->y1);
    sinxos_draw_buf_clear(draw_buf, &clear_area);

    /*Clear the right part*/
    sinxos_area_set(&clear_area, dsc->area.x2 + 1, dsc->area.y1, draw_unit->clip_area->x2, dsc->area.y2);
    sinxos_area_move(&clear_area, -buf_area->x1, -buf_area->y1);
    sinxos_draw_buf_clear(draw_buf, &clear_area);

    sinxos_draw_sw_mask_radius_param_t param;
    sinxos_draw_sw_mask_radius_init(&param, &dsc->area, dsc->radius, false);

    void * masks[2] = {0};
    masks[0] = &param;

    uint32_t area_w = sinxos_area_get_width(&draw_area);
    sinxos_opa_t * mask_buf = malloc(area_w);

    int32_t y;
    for(y = draw_area.y1; y <= draw_area.y2; y++) {
        memset(mask_buf, 0xff, area_w);
        sinxos_draw_sw_mask_res_t res = sinxos_draw_sw_mask_apply(masks, mask_buf, draw_area.x1, y, area_w);
        if(res == SINXOS_DRAW_SW_MASK_RES_FULL_COVER) continue;

        sinxos_color32_t * c32_buf = sinxos_draw_layer_go_to_xy(target_layer, draw_area.x1 - buf_area->x1,
                                                        y - buf_area->y1);

        if(res == SINXOS_DRAW_SW_MASK_RES_TRANSP) {
            memset(c32_buf, 0, area_w * sizeof(sinxos_color32_t));
        }
        else {
            uint32_t i;
            for(i = 0; i < area_w; i++) {
                if(mask_buf[i] != SINXOS_OPA_COVER) {
                    c32_buf[i].alpha = SINXOS_OPA_MIX2(c32_buf[i].alpha, mask_buf[i]);
                }
            }
        }
    }

    free(mask_buf);
    sinxos_draw_sw_mask_free_param(&param);
}


#endif /*CONFIG_SW_COMPLEX*/
#endif /*CONFIG_USE_SW*/
