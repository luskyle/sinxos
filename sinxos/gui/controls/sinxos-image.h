/*************************************************************************************
* 
* LGPL Licence
* 
* Copyright (C) 2024-2029 luzhanhui, BOE. All right reserved.
*
* sinxos-ext-gui is free software: you can redistribute it and/or modify
* it under the terms of the GNU Lesser General Public License as published by 
* the Free Software Foundation, either version 3 of the License, or 
* (at your option) any later version.
*
* This program is distributed in the hope that it will be useful, but
* WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY 
* or FITNESS FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License for 
* more details.
*
* You should have received a copy of the GNU Lesser General Public License along 
* with sinxos-ext-gui. If not, see <https://www.gnu.org/licenses/>.
*
*************************************************************************************/

#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/core/sinxos-obj.h"
#include "sinxos/fs/fs.h"


/**
 * Data of image
 */
typedef struct {
    sinxos_obj_t obj;
    const void * src;   /**< Image source: Pointer to an array or a file or a symbol*/
    sinxos_point_t offset;
    int32_t w;          /**< Width of the image (Handled by the library)*/
    int32_t h;          /**< Height of the image (Handled by the library)*/
    uint32_t rotation;    /**< Rotation angle of the image*/
    uint32_t scale_x;      /**< 256 means no zoom, 512 double size, 128 half size*/
    uint32_t scale_y;      /**< 256 means no zoom, 512 double size, 128 half size*/
    sinxos_point_t pivot;     /**< Rotation center of the image*/
    uint32_t src_type : 2;  /**< See: sinxos_image_src_t*/
    uint32_t cf : 5;        /**< Color format from `sinxos_color_format_t`*/
    uint32_t antialias : 1; /**< Apply anti-aliasing in transformations (rotate, zoom)*/
    uint32_t align: 4;   /**< Image size mode when image size and object size is different. See `sinxos_image_align_t`*/
    uint32_t blend_mode: 4;   /**< Element of `sinxos_blend_mode_t`*/
} sinxos_image_t;

extern const sinxos_obj_class_t sinxos_image_class;

/**
 * Image size mode, when image size and object size is different
 */
enum _sinxos_image_align_t {
    SINXOS_IMAGE_ALIGN_DEFAULT = 0,
    SINXOS_IMAGE_ALIGN_TOP_LEFT,
    SINXOS_IMAGE_ALIGN_TOP_MID,
    SINXOS_IMAGE_ALIGN_TOP_RIGHT,
    SINXOS_IMAGE_ALIGN_BOTTOM_LEFT,
    SINXOS_IMAGE_ALIGN_BOTTOM_MID,
    SINXOS_IMAGE_ALIGN_BOTTOM_RIGHT,
    SINXOS_IMAGE_ALIGN_LEFT_MID,
    SINXOS_IMAGE_ALIGN_RIGHT_MID,
    SINXOS_IMAGE_ALIGN_CENTER,
    SINXOS_IMAGE_ALIGN_AUTO_TRANSFORM,
    SINXOS_IMAGE_ALIGN_STRETCH,
    SINXOS_IMAGE_ALIGN_TILE,
};

enum _sinxos_image_fill_t {
    SINXOS_IMAGE_FILL_NONE = 0,
    SINXOS_IMAGE_FILL_STRETCH,
    SINXOS_IMAGE_FILL_FILL,
    SINXOS_IMAGE_FILL_CENTER
};

typedef uint8_t sinxos_image_align_t;

#ifdef CONFIG_USE_OBJ_PROPERTY
enum {
    SINXOS_PROPERTY_ID(IMAGE, SRC,        SINXOS_PROPERTY_TYPE_IMGSRC,    0),
    SINXOS_PROPERTY_ID(IMAGE, OFFSET_X,   SINXOS_PROPERTY_TYPE_INT,       1),
    SINXOS_PROPERTY_ID(IMAGE, OFFSET_Y,   SINXOS_PROPERTY_TYPE_INT,       2),
    SINXOS_PROPERTY_ID(IMAGE, ROTATION,   SINXOS_PROPERTY_TYPE_INT,       3),
    SINXOS_PROPERTY_ID(IMAGE, PIVOT,      SINXOS_PROPERTY_TYPE_POINTER,   4),
    SINXOS_PROPERTY_ID(IMAGE, SCALE,      SINXOS_PROPERTY_TYPE_INT,       5),
    SINXOS_PROPERTY_ID(IMAGE, SCALE_X,    SINXOS_PROPERTY_TYPE_INT,       6),
    SINXOS_PROPERTY_ID(IMAGE, SCALE_Y,    SINXOS_PROPERTY_TYPE_INT,       7),
    SINXOS_PROPERTY_ID(IMAGE, BLEND_MODE, SINXOS_PROPERTY_TYPE_INT,       8),
    SINXOS_PROPERTY_ID(IMAGE, ANTIALIAS,  SINXOS_PROPERTY_TYPE_INT,       9),
    SINXOS_PROPERTY_ID(IMAGE, ALIGN,      SINXOS_PROPERTY_TYPE_INT,       10),
    SINXOS_PROPERTY_IMAGE_END,
};
#endif

sinxos_obj_t* sinxos_image_create(sinxos_obj_t* parent, const char* src);

/**
 * @param mode  fill/stretch/center/none
 */
void sinxos_image_set_size(sinxos_obj_t* image, int w, int h, const char* mode);

void sinxos_image_set_scale(sinxos_obj_t* image, double scale);


#ifdef __cplusplus
} /*extern "C"*/
#endif