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


#include "sinxos/gui/core/misc/sinxos-gui-types.h"
#include "sinxos/gui/core/draw/sinxos-draw.h"

#include "sinxos/gui/core/draw/sinxos-draw-rect.h"
#include "sinxos/gui/core/draw/sinxos-draw-arc.h"
#include "sinxos/gui/core/draw/sinxos-draw-line.h"
#include "sinxos/gui/core/draw/sinxos-draw-image.h"
#include "sinxos/gui/core/draw/sinxos-draw-label.h"

typedef enum {
    SINXOS_LAYER_TYPE_NONE,
    SINXOS_LAYER_TYPE_SIMPLE,
    SINXOS_LAYER_TYPE_TRANSFORM,
} sinxos_layer_type_t;


/**
 * Initialize a rectangle draw descriptor from an object's styles in its current state
 * @param obj       pointer to an object
 * @param part      part of the object, e.g. `SINXOS_PART_MAIN`, `SINXOS_PART_SCROLLBAR`, `SINXOS_PART_KNOB`, etc
 * @param draw_dsc  the descriptor to initialize.
 *                  If an `..._opa` field is set to `SINXOS_OPA_TRANSP` the related properties won't be initialized.
 *                  Should be initialized with `sinxos_draw_rect_dsc_init(draw_dsc)`.
 * @note Only the relevant fields will be set.
 *       E.g. if `border width == 0` the other border properties won't be evaluated.
 */
void sinxos_obj_init_draw_rect_dsc(sinxos_obj_t * obj, uint32_t part, sinxos_draw_rect_dsc_t * draw_dsc);

/**
 * Initialize a label draw descriptor from an object's styles in its current state
 * @param obj       pointer to an object
 * @param part      part of the object, e.g. `SINXOS_PART_MAIN`, `SINXOS_PART_SCROLLBAR`, `SINXOS_PART_KNOB`, etc
 * @param draw_dsc  the descriptor to initialize.
 *                  If the `opa` field is set to or the property is equal to `SINXOS_OPA_TRANSP` the rest won't be initialized.
 *                  Should be initialized with `sinxos_draw_label_dsc_init(draw_dsc)`.
 */
void sinxos_obj_init_draw_label_dsc(sinxos_obj_t * obj, uint32_t part, sinxos_draw_label_dsc_t * draw_dsc);

/**
 * Initialize an image draw descriptor from an object's styles in its current state
 * @param obj       pointer to an object
 * @param part      part of the object, e.g. `SINXOS_PART_MAIN`, `SINXOS_PART_SCROLLBAR`, `SINXOS_PART_KNOB`, etc
 * @param draw_dsc  the descriptor to initialize.
 *                  Should be initialized with `sinxos_draw_image_dsc_init(draw_dsc)`.
 */
void sinxos_obj_init_draw_image_dsc(sinxos_obj_t * obj, uint32_t part, sinxos_draw_image_dsc_t * draw_dsc);

/**
 * Initialize a line draw descriptor from an object's styles in its current state
 * @param obj pointer to an object
 * @param part      part of the object, e.g. `SINXOS_PART_MAIN`, `SINXOS_PART_SCROLLBAR`, `SINXOS_PART_KNOB`, etc
 * @param draw_dsc  the descriptor to initialize.
 *                  Should be initialized with `sinxos_draw_line_dsc_init(draw_dsc)`.
 */
void sinxos_obj_init_draw_line_dsc(sinxos_obj_t * obj, uint32_t part, sinxos_draw_line_dsc_t * draw_dsc);

/**
 * Initialize an arc draw descriptor from an object's styles in its current state
 * @param obj       pointer to an object
 * @param part      part of the object, e.g. `SINXOS_PART_MAIN`, `SINXOS_PART_SCROLLBAR`, `SINXOS_PART_KNOB`, etc
 * @param draw_dsc  the descriptor to initialize.
 *                  Should be initialized with `sinxos_draw_arc_dsc_init(draw_dsc)`.
 */
void sinxos_obj_init_draw_arc_dsc(sinxos_obj_t * obj, uint32_t part, sinxos_draw_arc_dsc_t * draw_dsc);

/**
 * Get the required extra size (around the object's part) to draw shadow, outline, value etc.
 * @param obj       pointer to an object
 * @param part      part of the object
 * @return          the extra size required around the object
 */
int32_t sinxos_obj_calculate_ext_draw_size(sinxos_obj_t * obj, uint32_t part);

/**
 * Send a 'GUI_EVENT_REFR_EXT_DRAW_SIZE' Call the ancestor's event handler to the object to refresh the value of the extended draw size.
 * The result will be saved in `obj`.
 * @param obj       pointer to an object
 */
void sinxos_obj_refresh_ext_draw_size(sinxos_obj_t * obj);

/**
 * Get the extended draw area of an object.
 * @param obj       pointer to an object
 * @return          the size extended draw area around the real coordinates
 */
int32_t _sinxos_obj_get_ext_draw_size(const sinxos_obj_t * obj);

sinxos_layer_type_t _sinxos_obj_get_layer_type(const sinxos_obj_t * obj);


#ifdef __cplusplus
} /*extern "C"*/
#endif
