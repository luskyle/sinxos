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


#include "sinxos/stdbool.h"
#include "sinxos/gui/core/ltd-obj.h"
#include "sinxos/gui/core/ltd-display.h"

/**
 * Initialize the screen refresh subsystem
 */
void ltd_refresh_init(void);

/**
 * Deinitialize the screen refresh subsystem
 */
void ltd_refresh_deinit(void);

/**
 * Redraw the invalidated areas now.
 * Normally the redrawing is periodically executed in `ltd_timer_handler` but a long blocking process
 * can prevent the call of `ltd_timer_handler`. In this case if the GUI is updated in the process
 * (e.g. progress bar) this function can be called when the screen should be updated.
 * @param disp pointer to display to refresh. NULL to refresh all displays.
 */
void ltd_refr_now(ltd_display_t * disp);

/**
 * Redrawn on object an all its children using the passed draw context
 * @param layer pointer to a layer where to draw.
 * @param obj   the start object from the redraw should start
 */
void ltd_obj_redraw(ltd_layer_t * layer, ltd_obj_t * obj);

/**
 * Invalidate an area on display to redraw it
 * @param area_p pointer to area which should be invalidated (NULL: delete the invalidated areas)
 * @param disp pointer to display where the area should be invalidated (NULL can be used if there is
 * only one display)
 */
void ltd_invalid_area(ltd_display_t * disp, const ltd_area_t * area_p);

/**
 * Get the display which is being refreshed
 * @return the display being refreshed
 */
ltd_display_t * ltd_refresh_get_display(void);

/**
 * Set the display which is being refreshed
 * @param disp the display being refreshed
 */
void ltd_refresh_set_display(ltd_display_t * disp);

/**
 * Called periodically to handle the refreshing
 * @param timer pointer to the timer itself
 */
void ltd_display_refresh_timer(ltd_timer_t * timer);


#ifdef __cplusplus
} /*extern "C"*/
#endif
