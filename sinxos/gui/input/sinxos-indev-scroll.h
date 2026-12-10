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

#include "sinxos/gui/core/sinxos-obj.h"


/**
 * Handle scrolling. Called by LVGL during input device processing
 * @param indev      pointer to an input device
 */
void _sinxos_indev_scroll_handler(sinxos_indev_t * indev);

/**
 * Handle throwing after scrolling. Called by LVGL during input device processing
 * @param indev      pointer to an input device
 */
void _sinxos_indev_scroll_throw_handler(sinxos_indev_t * indev);

/**
 * Predict where would a scroll throw end
 * @param indev     pointer to an input device
 * @param dir `     SINXOS_DIR_VER` or `SINXOS_DIR_HOR`
 * @return          the difference compared to the current position when the throw would be finished
 */
int32_t sinxos_indev_scroll_throw_predict(sinxos_indev_t * indev, sinxos_dir_t dir);

/**
 * Get the distance of the nearest snap point
 * @param obj       the object on which snap points should be found
 * @param p         save the distance of the found snap point there
 */
void sinxos_indev_scroll_get_snap_dist(sinxos_obj_t * obj, sinxos_point_t * p);


#ifdef __cplusplus
} /*extern "C"*/
#endif
