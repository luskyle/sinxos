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

#include "sinxos/stddef.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/draw/sinxos-image-buf.h"
#include "sinxos/gui/core/draw/sinxos-draw-image.h"
#include "sinxos/math/math.h"
#include "sinxos/log/sinxos-log.h"
#include "sinxos/string.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"


void sinxos_image_buf_set_palette(sinxos_image_dsc_t * dsc, uint8_t id, sinxos_color32_t c)
{
    if(dsc->header.cf < SINXOS_COLOR_FORMAT_I1  || dsc->header.cf > SINXOS_COLOR_FORMAT_I8) {
        SINXOS_LOG_WARN("Not indexed color format");
        return;
    }
    uint8_t * buf = (uint8_t *)dsc->data;
    memcpy(&buf[id * sizeof(c)], &c, sizeof(c));
}

void sinxos_image_buf_free(sinxos_image_dsc_t * dsc)
{
    if(dsc != NULL) {
        if(dsc->data != NULL)
            free((void *)dsc->data);

        free(dsc);
    }
}

void _sinxos_image_buf_get_transformed_area(sinxos_area_t * res, int32_t w, int32_t h, int32_t angle, uint16_t scale_x,
                                        uint16_t scale_y,
                                        const sinxos_point_t * pivot)
{
    if(angle == 0 && scale_x == SINXOS_SCALE_NONE && scale_y == SINXOS_SCALE_NONE) {
        res->x1 = 0;
        res->y1 = 0;
        res->x2 = w - 1;
        res->y2 = h - 1;
        return;
    }

    sinxos_point_t p[4] = {
        {0, 0},
        {w, 0},
        {0, h},
        {w, h},
    };
    sinxos_point_transform(&p[0], angle, scale_x, scale_y, pivot, true);
    sinxos_point_transform(&p[1], angle, scale_x, scale_y, pivot, true);
    sinxos_point_transform(&p[2], angle, scale_x, scale_y, pivot, true);
    sinxos_point_transform(&p[3], angle, scale_x, scale_y, pivot, true);
    res->x1 = MIN4(p[0].x, p[1].x, p[2].x, p[3].x);
    res->x2 = MAX4(p[0].x, p[1].x, p[2].x, p[3].x) - 1;
    res->y1 = MIN4(p[0].y, p[1].y, p[2].y, p[3].y);
    res->y2 = MAX4(p[0].y, p[1].y, p[2].y, p[3].y) - 1;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/
