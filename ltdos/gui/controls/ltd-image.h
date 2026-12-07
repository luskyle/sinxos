/*************************************************************************************
* 
* LGPL Licence
* 
* Copyright (C) 2024-2029 luzhanhui, BOE. All right reserved.
*
* leetide-ext-gui is free software: you can redistribute it and/or modify 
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
* with leetide-ext-gui. If not, see <https://www.gnu.org/licenses/>.
*
*************************************************************************************/

#pragma once

#ifdef __cplusplus
extern "C" {
#endif


#include "ltdos/gui/ltd-gui.h"
#include "ltdos/gui/core/ltd-obj.h"
#include "ltdos/fs/fs.h"


/**
 * Data of image
 */
typedef struct {
    ltd_obj_t obj;
    const void * src;   /**< Image source: Pointer to an array or a file or a symbol*/
    ltd_point_t offset;
    int32_t w;          /**< Width of the image (Handled by the library)*/
    int32_t h;          /**< Height of the image (Handled by the library)*/
    uint32_t rotation;    /**< Rotation angle of the image*/
    uint32_t scale_x;      /**< 256 means no zoom, 512 double size, 128 half size*/
    uint32_t scale_y;      /**< 256 means no zoom, 512 double size, 128 half size*/
    ltd_point_t pivot;     /**< Rotation center of the image*/
    uint32_t src_type : 2;  /**< See: ltd_image_src_t*/
    uint32_t cf : 5;        /**< Color format from `ltd_color_format_t`*/
    uint32_t antialias : 1; /**< Apply anti-aliasing in transformations (rotate, zoom)*/
    uint32_t align: 4;   /**< Image size mode when image size and object size is different. See `ltd_image_align_t`*/
    uint32_t blend_mode: 4;   /**< Element of `ltd_blend_mode_t`*/
} ltd_image_t;

extern const ltd_obj_class_t ltd_image_class;

/**
 * Image size mode, when image size and object size is different
 */
enum _ltd_image_align_t {
    LTD_IMAGE_ALIGN_DEFAULT = 0,
    LTD_IMAGE_ALIGN_TOP_LEFT,
    LTD_IMAGE_ALIGN_TOP_MID,
    LTD_IMAGE_ALIGN_TOP_RIGHT,
    LTD_IMAGE_ALIGN_BOTTOM_LEFT,
    LTD_IMAGE_ALIGN_BOTTOM_MID,
    LTD_IMAGE_ALIGN_BOTTOM_RIGHT,
    LTD_IMAGE_ALIGN_LEFT_MID,
    LTD_IMAGE_ALIGN_RIGHT_MID,
    LTD_IMAGE_ALIGN_CENTER,
    LTD_IMAGE_ALIGN_AUTO_TRANSFORM,
    LTD_IMAGE_ALIGN_STRETCH,
    LTD_IMAGE_ALIGN_TILE,
};

enum _ltd_image_fill_t {
    LTD_IMAGE_FILL_NONE = 0,
    LTD_IMAGE_FILL_STRETCH,
    LTD_IMAGE_FILL_FILL,
    LTD_IMAGE_FILL_CENTER
};

typedef uint8_t ltd_image_align_t;

#ifdef CONFIG_USE_OBJ_PROPERTY
enum {
    LTD_PROPERTY_ID(IMAGE, SRC,        LTD_PROPERTY_TYPE_IMGSRC,    0),
    LTD_PROPERTY_ID(IMAGE, OFFSET_X,   LTD_PROPERTY_TYPE_INT,       1),
    LTD_PROPERTY_ID(IMAGE, OFFSET_Y,   LTD_PROPERTY_TYPE_INT,       2),
    LTD_PROPERTY_ID(IMAGE, ROTATION,   LTD_PROPERTY_TYPE_INT,       3),
    LTD_PROPERTY_ID(IMAGE, PIVOT,      LTD_PROPERTY_TYPE_POINTER,   4),
    LTD_PROPERTY_ID(IMAGE, SCALE,      LTD_PROPERTY_TYPE_INT,       5),
    LTD_PROPERTY_ID(IMAGE, SCALE_X,    LTD_PROPERTY_TYPE_INT,       6),
    LTD_PROPERTY_ID(IMAGE, SCALE_Y,    LTD_PROPERTY_TYPE_INT,       7),
    LTD_PROPERTY_ID(IMAGE, BLEND_MODE, LTD_PROPERTY_TYPE_INT,       8),
    LTD_PROPERTY_ID(IMAGE, ANTIALIAS,  LTD_PROPERTY_TYPE_INT,       9),
    LTD_PROPERTY_ID(IMAGE, ALIGN,      LTD_PROPERTY_TYPE_INT,       10),
    LTD_PROPERTY_IMAGE_END,
};
#endif

ltd_obj_t* ltd_image_create(ltd_obj_t* parent, const char* src);

/**
 * @param mode  fill/stretch/center/none
 */
void ltd_image_set_size(ltd_obj_t* image, int w, int h, const char* mode);

void ltd_image_set_scale(ltd_obj_t* image, double scale);


#ifdef __cplusplus
} /*extern "C"*/
#endif