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

#include "sinxos/assert.h"
#include "sinxos/gui/core/misc/cache/sinxos-image-cache.h"
#include "sinxos/gui/sinxos-gui-global.h"


#define img_cache_p (SINXOS_GLOBAL_DEFAULT()->img_cache)


void sinxos_image_cache_drop(const void * src)
{
#if CONFIG_DEFAULT_CACHE_SIZE > 0
    if(src == NULL) {
        sinxos_cache_drop_all(img_cache_p, NULL);
        return;
    }

    sinxos_image_cache_data_t search_key = {
        .src = src,
        .src_type = sinxos_image_src_get_type(src),
    };

    sinxos_cache_drop(img_cache_p, &search_key, NULL);
#endif
}
