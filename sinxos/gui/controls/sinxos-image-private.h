#pragma once

#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/core/sinxos-obj.h"


void sinxos_image_set_scale_x(sinxos_obj_t * obj, double zoom);

void sinxos_image_set_scale_y(sinxos_obj_t * obj, double zoom);

void sinxos_image_set_offset_x(sinxos_obj_t * obj, int32_t x);

void sinxos_image_set_offset_y(sinxos_obj_t * obj, int32_t y);

/**
 * Get the source of the image
 * @param obj       pointer to an image object
 * @return          the image source (symbol, file name or ::lv-img_dsc_t for C arrays)
 */
const void * sinxos_image_get_src(sinxos_obj_t * obj);

/**
 * Get the offset's x attribute of the image object.
 * @param obj       pointer to an image
 * @return          offset X value.
 */
int32_t sinxos_image_get_offset_x(sinxos_obj_t * obj);

/**
 * Get the offset's y attribute of the image object.
 * @param obj       pointer to an image
 * @return          offset Y value.
 */
int32_t sinxos_image_get_offset_y(sinxos_obj_t * obj);

/**
 * Get the rotation of the image.
 * @param obj       pointer to an image object
 * @return          rotation in 0.1 degrees (0..3600)
 * @note            if image_align is `SINXOS_IMAGE_ALIGN_STRETCH` or  `LV_IMAGE_ALIGN_FIT`
 *                  rotation will be set to 0 automatically.
 */
int32_t sinxos_image_get_rotation(sinxos_obj_t * obj);

/**
 * Get the pivot (rotation center) of the image.
 * If pivot is set with SINXOS_PCT, convert it to px before return.
 * @param obj       pointer to an image object
 * @param pivot     store the rotation center here
 */
void sinxos_image_get_pivot(sinxos_obj_t * obj, sinxos_point_t * pivot);

/**
 * Get the zoom factor of the image.
 * @param obj       pointer to an image object
 * @return          zoom factor (256: no zoom)
 */
int32_t sinxos_image_get_scale(sinxos_obj_t * obj);

/**
 * Get the horizontal zoom factor of the image.
 * @param obj       pointer to an image object
 * @return          zoom factor (256: no zoom)
 */
int32_t sinxos_image_get_scale_x(sinxos_obj_t * obj);

/**
 * Get the vertical zoom factor of the image.
 * @param obj       pointer to an image object
 * @return          zoom factor (256: no zoom)
 */
int32_t sinxos_image_get_scale_y(sinxos_obj_t * obj);

/**
 * Get the current blend mode of the image
 * @param obj       pointer to an image object
 * @return          the current blend mode
 */
sinxos_blend_mode_t sinxos_image_get_blend_mode(sinxos_obj_t * obj);

/**
 * Get whether the transformations (rotate, zoom) are anti-aliased or not
 * @param obj       pointer to an image object
 * @return          true: anti-aliased; false: not anti-aliased
 */
bool sinxos_image_get_antialias(sinxos_obj_t * obj);

/**
 * Get the size mode of the image
 * @param obj       pointer to an image object
 * @return          element of @ref sinxos_image_align_t
 */
sinxos_image_align_t sinxos_image_get_align(sinxos_obj_t * obj);

/**
 * Set the image data to display on the object
 * @param obj       pointer to an image object
 * @param src       1) pointer to an ::sinxos_image_dsc_t descriptor (converted by LVGL's image converter) (e.g. &my_img) or
 *                  2) path to an image file (e.g. "S:/dir/img.bin")or
 *                  3) a SYMBOL (e.g. SINXOS_SYMBOL_OK)
 */
void sinxos_image_set_src(sinxos_obj_t * obj, const void * src);

/**
 * Set the rotation angle of the image.
 * The image will be rotated around the set pivot set by `sinxos_image_set_pivot()`
 * Note that indexed and alpha only images can't be transformed.
 * @param obj       pointer to an image object
 * @param angle     rotation in degree with 0.1 degree resolution (0..3600: clock wise)
 * @note            if image_align is `SINXOS_IMAGE_ALIGN_STRETCH` or `LV_IMAGE_ALIGN_FIT`
 *                  rotation will be set to 0 automatically.
 *
 */
void sinxos_image_set_rotation(sinxos_obj_t * obj, int32_t angle);

/**
 * Set the rotation center of the image.
 * The image will be rotated around this point.
 * x, y can be set with value of SINXOS_PCT, sinxos_image_get_pivot will return the true pixel coordinate of pivot in this case.
 * @param obj       pointer to an image object
 * @param x         rotation center x of the image
 * @param y         rotation center y of the image
 */
void sinxos_image_set_pivot(sinxos_obj_t * obj, int32_t x, int32_t y);

/**
 * Set pivot similar to get_pivot
 */
static inline void _sinxos_image_set_pivot(sinxos_obj_t * obj, sinxos_point_t * pivot)
{
    sinxos_image_set_pivot(obj, pivot->x, pivot->y);
}

/**
 * Set the blend mode of an image.
 * @param obj           pointer to an image object
 * @param blend_mode    the new blend mode
 */
void sinxos_image_set_blend_mode(sinxos_obj_t * obj, sinxos_blend_mode_t blend_mode);

/**
 * Enable/disable anti-aliasing for the transformations (rotate, zoom) or not.
 * The quality is better with anti-aliasing looks better but slower.
 * @param obj       pointer to an image object
 * @param antialias true: anti-aliased; false: not anti-aliased
 */
void sinxos_image_set_antialias(sinxos_obj_t * obj, bool antialias);

/**
 * Set the image object size mode.
 * @param obj       pointer to an image object
 * @param align     the new align mode.
 * @note            if image_align is `SINXOS_IMAGE_ALIGN_STRETCH` or `LV_IMAGE_ALIGN_FIT`
 *                  rotation, scale and pivot will be overwritten and controlled internally.
 */
void sinxos_image_set_align(sinxos_obj_t * obj, sinxos_image_align_t align);
