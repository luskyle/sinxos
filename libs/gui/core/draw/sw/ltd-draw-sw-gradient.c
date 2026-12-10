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

#include "sinxos/gui/ltd-gui.h"
#include "sinxos/gui/core/misc/ltd-gui-types.h"
#include "sinxos/gui/core/draw/sw/ltd-draw-sw-gradient.h"

#ifdef CONFIG_USE_SW

#define GRAD_CM(r,g,b) ltd_color_make(r,g,b)
#define GRAD_CONV(t, x) t = x

#undef ALIGN
#if defined(CONFIG_ARCH_X86_64)
    #define ALIGN(X)    (((X) + 7) & ~7)
#else
    #define ALIGN(X)    (((X) + 3) & ~3)
#endif


typedef bool (*op_cache_t)(ltd_grad_t * c, void * ctx);
static ltd_grad_t * allocate_item(const ltd_grad_dsc_t * g, int32_t w, int32_t h);


static ltd_grad_t * allocate_item(const ltd_grad_dsc_t * g, int32_t w, int32_t h)
{
    int32_t size = g->dir == LTD_GRAD_DIR_HOR ? w : h;

    size_t req_size = ALIGN(sizeof(ltd_grad_t)) + ALIGN(size * sizeof(ltd_color_t)) + ALIGN(size * sizeof(ltd_opa_t));
    ltd_grad_t * item  = malloc(req_size);
    assert(item);
    if(item == NULL) return NULL;

    uint8_t * p = (uint8_t *)item;
    item->color_map = (ltd_color_t *)(p + ALIGN(sizeof(*item)));
    item->opa_map = (ltd_opa_t *)(p + ALIGN(sizeof(*item)) + ALIGN(size * sizeof(ltd_color_t)));
    item->size = size;
    return item;
}

/**********************
 *     FUNCTIONS
 **********************/

ltd_grad_t * ltd_gradient_get(const ltd_grad_dsc_t * g, int32_t w, int32_t h)
{
    /* No gradient, no cache */
    if(g->dir == LTD_GRAD_DIR_NONE) return NULL;

    /* Step 1: Search cache for the given key */
    ltd_grad_t * item = allocate_item(g, w, h);
    if(item == NULL) {
        LTD_LOG_WARN("Failed to allocate item for the gradient");
        return item;
    }

    /* Step 3: Fill it with the gradient, as expected */
    uint32_t i;
    for(i = 0; i < item->size; i++) {
        ltd_gradient_color_calculate(g, item->size, i, &item->color_map[i], &item->opa_map[i]);
    }
    return item;
}

void ltd_gradient_color_calculate(const ltd_grad_dsc_t * dsc, int32_t range,
                                                       int32_t frac, ltd_color_t * color_out, ltd_opa_t * opa_out)
{
    ltd_color_t tmp;
    /*Clip out-of-bounds first*/
    int32_t min = (dsc->stops[0].frac * range) >> 8;
    if(frac <= min) {
        GRAD_CONV(tmp, dsc->stops[0].color);
        *color_out = tmp;
        *opa_out = dsc->stops[0].opa;
        return;
    }

    int32_t max = (dsc->stops[dsc->stops_count - 1].frac * range) >> 8;
    if(frac >= max) {
        GRAD_CONV(tmp, dsc->stops[dsc->stops_count - 1].color);
        *color_out = tmp;
        *opa_out = dsc->stops[dsc->stops_count - 1].opa;
        return;
    }

    /*Find the 2 closest stop now*/
    int32_t d = 0;
    int32_t found_i = 0;
    for(uint8_t i = 1; i < dsc->stops_count; i++) {
        int32_t cur = (dsc->stops[i].frac * range) >> 8;
        if(frac <= cur) {
            found_i = i;
            break;
        }
    }

    assert(found_i != 0);

    ltd_color_t one, two;
    one = dsc->stops[found_i - 1].color;
    two = dsc->stops[found_i].color;
    min = (dsc->stops[found_i - 1].frac * range) >> 8;
    max = (dsc->stops[found_i].frac * range) >> 8;
    d = max - min;

    /*Then interpolate*/
    frac -= min;
    ltd_opa_t mix = (frac * 255) / d;
    ltd_opa_t imix = 255 - mix;

    *color_out = GRAD_CM(UDIV255(two.red * mix   + one.red * imix),
                         UDIV255(two.green * mix + one.green * imix),
                         UDIV255(two.blue * mix  + one.blue * imix));

    *opa_out = UDIV255(dsc->stops[found_i].opa * mix   + dsc->stops[found_i - 1].opa * imix);
}

void ltd_gradient_cleanup(ltd_grad_t * grad)
{
    free(grad);
}

#endif /*CONFIG_USE_SW*/
