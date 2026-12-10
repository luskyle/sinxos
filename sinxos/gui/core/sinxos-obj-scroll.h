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


#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/core/misc/sinxos-area.h"
#include "sinxos/gui/core/misc/sinxos-anim.h"
#include "sinxos/gui/core/misc/sinxos-gui-types.h"


/*Can't include lv_obj.h because it includes this header file*/

/** Scrollbar modes: shows when should the scrollbars be visible*/
enum _sinxos_scrollbar_mode_t {
    SINXOS_SCROLLBAR_MODE_OFF,      /**< Never show scrollbars*/
    SINXOS_SCROLLBAR_MODE_ON,       /**< Always show scrollbars*/
    SINXOS_SCROLLBAR_MODE_ACTIVE,   /**< Show scroll bars when object is being scrolled*/
    SINXOS_SCROLLBAR_MODE_AUTO,     /**< Show scroll bars when the content is large enough to be scrolled*/
};

typedef uint8_t sinxos_scrollbar_mode_t;

/** Scroll span align options. Tells where to align the snappable children when scroll stops.*/
enum _sinxos_scroll_snap_t {
    SINXOS_SCROLL_SNAP_NONE,    /**< Do not align, leave where it is*/
    SINXOS_SCROLL_SNAP_START,   /**< Align to the left/top*/
    SINXOS_SCROLL_SNAP_END,     /**< Align to the right/bottom*/
    SINXOS_SCROLL_SNAP_CENTER   /**< Align to the center*/
};

typedef uint8_t sinxos_scroll_snap_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/*=====================
 * Setter functions
 *====================*/

/**
 * Set how the scrollbars should behave.
 * @param obj       pointer to an object
 * @param mode      LV_SCROLL_MODE_ON/OFF/AUTO/ACTIVE
 */
void sinxos_obj_set_scrollbar_mode(sinxos_obj_t * obj, sinxos_scrollbar_mode_t mode);

/**
 * Set the object in which directions can be scrolled
 * @param obj       pointer to an object
 * @param dir       the allow scroll directions. An element or OR-ed values of `sinxos_dir_t`
 */
void sinxos_obj_set_scroll_dir(sinxos_obj_t * obj, sinxos_dir_t dir);

/**
 * Set where to snap the children when scrolling ends horizontally
 * @param obj       pointer to an object
 * @param align     the snap align to set from `sinxos_scroll_snap_t`
 */
void sinxos_obj_set_scroll_snap_x(sinxos_obj_t * obj, sinxos_scroll_snap_t align);

/**
 * Set where to snap the children when scrolling ends vertically
 * @param obj       pointer to an object
 * @param align     the snap align to set from `sinxos_scroll_snap_t`
 */
void sinxos_obj_set_scroll_snap_y(sinxos_obj_t * obj, sinxos_scroll_snap_t align);

/*=====================
 * Getter functions
 *====================*/

/**
 * Get the current scroll mode (when to hide the scrollbars)
 * @param obj       pointer to an object
 * @return          the current scroll mode from `sinxos_scrollbar_mode_t`
 */
sinxos_scrollbar_mode_t sinxos_obj_get_scrollbar_mode(const sinxos_obj_t * obj);

/**
 * Get the object in which directions can be scrolled
 * @param obj       pointer to an object
 * @param dir       the allow scroll directions. An element or OR-ed values of `sinxos_dir_t`
 */
sinxos_dir_t sinxos_obj_get_scroll_dir(const sinxos_obj_t * obj);

/**
 * Get where to snap the children when scrolling ends horizontally
 * @param obj       pointer to an object
 * @return          the current snap align from `sinxos_scroll_snap_t`
 */
sinxos_scroll_snap_t sinxos_obj_get_scroll_snap_x(const sinxos_obj_t * obj);

/**
 * Get where to snap the children when scrolling ends vertically
 * @param  obj      pointer to an object
 * @return          the current snap align from `sinxos_scroll_snap_t`
 */
sinxos_scroll_snap_t sinxos_obj_get_scroll_snap_y(const sinxos_obj_t * obj);

/**
 * Get current X scroll position.
 * @param obj       pointer to an object
 * @return          the current scroll position from the left edge.
 *                  If the object is not scrolled return 0
 *                  If scrolled return > 0
 *                  If scrolled in (elastic scroll) return < 0
 */
int32_t sinxos_obj_get_scroll_x(const sinxos_obj_t * obj);

/**
 * Get current Y scroll position.
 * @param obj       pointer to an object
 * @return          the current scroll position from the top edge.
 *                  If the object is not scrolled return 0
 *                  If scrolled return > 0
 *                  If scrolled inside return < 0
 */
int32_t sinxos_obj_get_scroll_y(const sinxos_obj_t * obj);

/**
 * Return the height of the area above the object.
 * That is the number of pixels the object can be scrolled down.
 * Normally positive but can be negative when scrolled inside.
 * @param obj       pointer to an object
 * @return          the scrollable area above the object in pixels
 */
int32_t sinxos_obj_get_scroll_top(sinxos_obj_t * obj);

/**
 * Return the height of the area below the object.
 * That is the number of pixels the object can be scrolled down.
 * Normally positive but can be negative when scrolled inside.
 * @param obj       pointer to an object
 * @return          the scrollable area below the object in pixels
 */
int32_t sinxos_obj_get_scroll_bottom(sinxos_obj_t * obj);

/**
 * Return the width of the area on the left the object.
 * That is the number of pixels the object can be scrolled down.
 * Normally positive but can be negative when scrolled inside.
 * @param obj       pointer to an object
 * @return          the scrollable area on the left the object in pixels
 */
int32_t sinxos_obj_get_scroll_left(sinxos_obj_t * obj);

/**
 * Return the width of the area on the right the object.
 * That is the number of pixels the object can be scrolled down.
 * Normally positive but can be negative when scrolled inside.
 * @param obj       pointer to an object
 * @return          the scrollable area on the right the object in pixels
 */
int32_t sinxos_obj_get_scroll_right(sinxos_obj_t * obj);

/**
 * Get the X and Y coordinates where the scrolling will end for this object if a scrolling animation is in progress.
 * If no scrolling animation, give the current `x` or `y` scroll position.
 * @param obj       pointer to an object
 * @param end       pointer to store the result
 */
void sinxos_obj_get_scroll_end(sinxos_obj_t * obj, sinxos_point_t * end);

/*=====================
 * Other functions
 *====================*/

/**
 * Scroll by a given amount of pixels
 * @param obj       pointer to an object to scroll
 * @param x         pixels to scroll horizontally
 * @param y         pixels to scroll vertically
 * @param anim_en   SINXOS_ANIM_ON: scroll with animation; SINXOS_ANIM_OFF: scroll immediately
 * @note            > 0 value means scroll right/bottom (show the more content on the right/bottom)
 * @note            e.g. dy = -20 means scroll down 20 px
 */
void sinxos_obj_scroll_by(sinxos_obj_t * obj, int32_t x, int32_t y, sinxos_anim_enable_t anim_en);

/**
 * Scroll by a given amount of pixels.
 * `dx` and `dy` will be limited internally to allow scrolling only on the content area.
 * @param obj       pointer to an object to scroll
 * @param dx        pixels to scroll horizontally
 * @param dy        pixels to scroll vertically
 * @param anim_en   SINXOS_ANIM_ON: scroll with animation; SINXOS_ANIM_OFF: scroll immediately
 * @note            e.g. dy = -20 means scroll down 20 px
 */
void sinxos_obj_scroll_by_bounded(sinxos_obj_t * obj, int32_t dx, int32_t dy, sinxos_anim_enable_t anim_en);

/**
 * Scroll to a given coordinate on an object.
 * `x` and `y` will be limited internally to allow scrolling only on the content area.
 * @param obj       pointer to an object to scroll
 * @param x         pixels to scroll horizontally
 * @param y         pixels to scroll vertically
 * @param anim_en   SINXOS_ANIM_ON: scroll with animation; SINXOS_ANIM_OFF: scroll immediately
 */
void sinxos_obj_scroll_to(sinxos_obj_t * obj, int32_t x, int32_t y, sinxos_anim_enable_t anim_en);

/**
 * Scroll to a given X coordinate on an object.
 * `x` will be limited internally to allow scrolling only on the content area.
 * @param obj       pointer to an object to scroll
 * @param x         pixels to scroll horizontally
 * @param anim_en   SINXOS_ANIM_ON: scroll with animation; SINXOS_ANIM_OFF: scroll immediately
 */
void sinxos_obj_scroll_to_x(sinxos_obj_t * obj, int32_t x, sinxos_anim_enable_t anim_en);

/**
 * Scroll to a given Y coordinate on an object
 * `y` will be limited internally to allow scrolling only on the content area.
 * @param obj       pointer to an object to scroll
 * @param y         pixels to scroll vertically
 * @param anim_en   SINXOS_ANIM_ON: scroll with animation; SINXOS_ANIM_OFF: scroll immediately
 */
void sinxos_obj_scroll_to_y(sinxos_obj_t * obj, int32_t y, sinxos_anim_enable_t anim_en);

/**
 * Scroll to an object until it becomes visible on its parent
 * @param obj       pointer to an object to scroll into view
 * @param anim_en   SINXOS_ANIM_ON: scroll with animation; SINXOS_ANIM_OFF: scroll immediately
 */
void sinxos_obj_scroll_to_view(sinxos_obj_t * obj, sinxos_anim_enable_t anim_en);

/**
 * Scroll to an object until it becomes visible on its parent.
 * Do the same on the parent's parent, and so on.
 * Therefore the object will be scrolled into view even it has nested scrollable parents
 * @param obj       pointer to an object to scroll into view
 * @param anim_en   SINXOS_ANIM_ON: scroll with animation; SINXOS_ANIM_OFF: scroll immediately
 */
void sinxos_obj_scroll_to_view_recursive(sinxos_obj_t * obj, sinxos_anim_enable_t anim_en);

/**
 * Low level function to scroll by given x and y coordinates.
 * `GUI_EVENT_SCROLL` is sent.
 * @param obj       pointer to an object to scroll
 * @param x         pixels to scroll horizontally
 * @param y         pixels to scroll vertically
 * @return          `false`: to object was deleted in `GUI_EVENT_SCROLL`;
 *                  `true`: if the object is still valid
 */
bool _sinxos_obj_scroll_by_raw(sinxos_obj_t * obj, int32_t x, int32_t y);

/**
 * Tell whether an object is being scrolled or not at this moment
 * @param obj   pointer to an object
 * @return      true: `obj` is being scrolled
 */
bool sinxos_obj_is_scrolling(const sinxos_obj_t * obj);

/**
 * Check the children of `obj` and scroll `obj` to fulfill the scroll_snap settings
 * @param obj       an object whose children needs to checked and snapped
 * @param anim_en   SINXOS_ANIM_ON/OFF
 */
void sinxos_obj_update_snap(sinxos_obj_t * obj, sinxos_anim_enable_t anim_en);

/**
 * Get the area of the scrollbars
 * @param obj   pointer to an object
 * @param hor   pointer to store the area of the horizontal scrollbar
 * @param ver   pointer to store the area of the vertical  scrollbar
 */
void sinxos_obj_get_scrollbar_area(sinxos_obj_t * obj, sinxos_area_t * hor, sinxos_area_t * ver);

/**
 * Invalidate the area of the scrollbars
 * @param obj       pointer to an object
 */
void sinxos_obj_scrollbar_invalidate(sinxos_obj_t * obj);

/**
 * Checks if the content is scrolled "in" and adjusts it to a normal position.
 * @param obj       pointer to an object
 * @param anim_en   SINXOS_ANIM_ON/OFF
 */
void sinxos_obj_readjust_scroll(sinxos_obj_t * obj, sinxos_anim_enable_t anim_en);

#ifdef __cplusplus
} /*extern "C"*/
#endif
