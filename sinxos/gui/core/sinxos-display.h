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
#include "kernel/core/sinxos-timer.h"
#include "sinxos/gui/events/sinxos-base-event.h"
#include "sinxos/gui/core/misc/sinxos-gui-types.h"
#include "misc/sinxos-color.h"
#include "draw/sinxos-draw.h"


typedef enum {
    SINXOS_DISPLAY_ROTATION_0 = 0,
    SINXOS_DISPLAY_ROTATION_90,
    SINXOS_DISPLAY_ROTATION_180,
    SINXOS_DISPLAY_ROTATION_270
} sinxos_display_rotation_t;


typedef enum {
    /**
     * Use the buffer(s) to render the screen is smaller parts.
     * This way the buffers can be smaller then the display to save RAM. At least 1/10 screen size buffer(s) are recommended.
     */
    SINXOS_DISPLAY_RENDER_MODE_PARTIAL,

    /**
     * The buffer(s) has to be screen sized and LVGL will render into the correct location of the buffer.
     * This way the buffer always contain the whole image. Only the changed ares will be updated.
     * With 2 buffers the buffers' content are kept in sync automatically and in flush_cb only address change is required.
     */
    SINXOS_DISPLAY_RENDER_MODE_DIRECT,

    /**
     * Always redraw the whole screen even if only one pixel has been changed.
     * With 2 buffers in flush_cb only and address change is required.
     */
    SINXOS_DISPLAY_RENDER_MODE_FULL,
} sinxos_display_render_mode_t;

typedef enum {
    SINXOS_SCR_LOAD_ANIM_NONE,
    SINXOS_SCR_LOAD_ANIM_OVER_LEFT,
    SINXOS_SCR_LOAD_ANIM_OVER_RIGHT,
    SINXOS_SCR_LOAD_ANIM_OVER_TOP,
    SINXOS_SCR_LOAD_ANIM_OVER_BOTTOM,
    SINXOS_SCR_LOAD_ANIM_MOVE_LEFT,
    SINXOS_SCR_LOAD_ANIM_MOVE_RIGHT,
    SINXOS_SCR_LOAD_ANIM_MOVE_TOP,
    SINXOS_SCR_LOAD_ANIM_MOVE_BOTTOM,
    SINXOS_SCR_LOAD_ANIM_FADE_IN,
    SINXOS_SCR_LOAD_ANIM_FADE_ON = SINXOS_SCR_LOAD_ANIM_FADE_IN, /*For backward compatibility*/
    SINXOS_SCR_LOAD_ANIM_FADE_OUT,
    SINXOS_SCR_LOAD_ANIM_OUT_LEFT,
    SINXOS_SCR_LOAD_ANIM_OUT_RIGHT,
    SINXOS_SCR_LOAD_ANIM_OUT_TOP,
    SINXOS_SCR_LOAD_ANIM_OUT_BOTTOM,
} sinxos_screen_load_anim_t;

typedef void (*sinxos_display_flush_cb_t)(sinxos_display_t * disp, const sinxos_area_t * area, uint8_t * px_map);
typedef void (*sinxos_display_flush_wait_cb_t)(sinxos_display_t * disp);


/**
 * Create a new display with the given resolution
 * @param hor_res   horizontal resolution in pixels
 * @param ver_res   vertical resolution in pixels
 * @return          pointer to a display object or `NULL` on error
 */
sinxos_display_t * sinxos_display_create(int32_t hor_res, int32_t ver_res);

/**
 * Remove a display
 * @param disp      pointer to display
 */
void sinxos_display_delete(sinxos_display_t * disp);

/**
 * Set a default display. The new screens will be created on it by default.
 * @param disp      pointer to a display
 */
void sinxos_display_set_default(sinxos_display_t * disp);

/**
 * Get the default display
 * @return          pointer to the default display
 */
sinxos_display_t * sinxos_display_get_default(void);

/**
 * Get the next display.
 * @param disp      pointer to the current display. NULL to initialize.
 * @return          the next display or NULL if no more. Gives the first display when the parameter is NULL.
 */
sinxos_display_t * sinxos_display_get_next(sinxos_display_t * disp);

/*---------------------
 * RESOLUTION
 *--------------------*/

/**
 * Sets the resolution of a display. `GUI_EVENT_RESOLUTION_CHANGED` event will be sent.
 * Here the native resolution of the device should be set. If the display will be rotated later with
 * `sinxos_display_set_rotation` LVGL will swap the hor. and ver. resolution automatically.
 * @param disp      pointer to a display
 * @param hor_res   the new horizontal resolution
 * @param ver_res   the new vertical resolution
 */
void sinxos_display_set_resolution(sinxos_display_t * disp, int32_t hor_res, int32_t ver_res);

/**
 * It's not mandatory to use the whole display for LVGL, however in some cases physical resolution is important.
 * For example the touchpad still sees whole resolution and the values needs to be converted
 * to the active LVGL display area.
 * @param disp      pointer to a display
 * @param hor_res   the new physical horizontal resolution, or -1 to assume it's the same as the normal hor. res.
 * @param ver_res   the new physical vertical resolution, or -1 to assume it's the same as the normal hor. res.
 */
void sinxos_display_set_physical_resolution(sinxos_display_t * disp, int32_t hor_res, int32_t ver_res);

/**
 * If physical resolution is not the same as the normal resolution
 * the offset of the active display area can be set here.
 * @param disp      pointer to a display
 * @param x         X offset
 * @param y         Y offset
 */
void sinxos_display_set_offset(sinxos_display_t * disp, int32_t x, int32_t y);

/**
 * Set the rotation of this display. LVGL will swap the horizontal and vertical resolutions internally.
 * @param disp      pointer to a display (NULL to use the default display)
 * @param rotation  `SINXOS_DISPLAY_ROTATION_0/90/180/270`
 */
void sinxos_display_set_rotation(sinxos_display_t * disp, sinxos_display_rotation_t rotation);

/**
 * Set the DPI (dot per inch) of the display.
 * dpi = sqrt(hor_res^2 + ver_res^2) / diagonal"
 * @param disp      pointer to a display
 * @param dpi       the new DPI
 */
void sinxos_display_set_dpi(sinxos_display_t * disp, int32_t dpi);

/**
 * Get the horizontal resolution of a display.
 * @param disp      pointer to a display (NULL to use the default display)
 * @return          the horizontal resolution of the display.
 */
int32_t sinxos_display_get_horizontal_resolution(const sinxos_display_t * disp);

/**
 * Get the vertical resolution of a display
 * @param disp      pointer to a display (NULL to use the default display)
 * @return          the vertical resolution of the display
 */
int32_t sinxos_display_get_vertical_resolution(const sinxos_display_t * disp);

/**
 * Get the physical horizontal resolution of a display
 * @param disp      pointer to a display (NULL to use the default display)
 * @return the      physical horizontal resolution of the display
 */
int32_t sinxos_display_get_physical_horizontal_resolution(const sinxos_display_t * disp);

/**
 * Get the physical vertical resolution of a display
 * @param disp      pointer to a display (NULL to use the default display)
 * @return          the physical vertical resolution of the display
 */
int32_t sinxos_display_get_physical_vertical_resolution(const sinxos_display_t * disp);

/**
 * Get the horizontal offset from the full / physical display
 * @param disp      pointer to a display (NULL to use the default display)
 * @return          the horizontal offset from the physical display
 */
int32_t sinxos_display_get_offset_x(const sinxos_display_t * disp);

/**
 * Get the vertical offset from the full / physical display
 * @param disp      pointer to a display (NULL to use the default display)
 * @return          the horizontal offset from the physical display
 */
int32_t sinxos_display_get_offset_y(const sinxos_display_t * disp);

/**
 * Get the current rotation of this display.
 * @param disp      pointer to a display (NULL to use the default display)
 * @return          the current rotation
 */
sinxos_display_rotation_t sinxos_display_get_rotation(sinxos_display_t * disp);

/**
 * Get the DPI of the display
 * @param disp      pointer to a display (NULL to use the default display)
 * @return          dpi of the display
 */
int32_t sinxos_display_get_dpi(const sinxos_display_t * disp);

/*---------------------
 * BUFFERING
 *--------------------*/

/**
 * Set the buffers for a display, similarly to `sinxos_display_set_draw_buffers`, but accept the raw buffer pointers.
 * @param disp              pointer to a display
 * @param buf1              first buffer
 * @param buf2              second buffer (can be `NULL`)
 * @param buf_size          buffer size in byte
 * @param render_mode       SINXOS_DISPLAY_RENDER_MODE_PARTIAL/DIRECT/FULL
 */
void sinxos_display_set_buffers(sinxos_display_t * disp, void * buf1, void * buf2, uint32_t buf_size, sinxos_display_render_mode_t render_mode);

/**
 * Set the buffers for a display, accept a draw buffer pointer.
 * Normally use `sinxos_display_set_buffers` is enough for most cases.
 * Use this function when an existing sinxos_draw_buf_t is available.
 * @param disp              pointer to a display
 * @param buf1              first buffer
 * @param buf2              second buffer (can be `NULL`)
 */
void sinxos_display_set_draw_buffers(sinxos_display_t * disp, sinxos_draw_buf_t * buf1, sinxos_draw_buf_t * buf2);

/**
 * Set display render mode
 * @param disp              pointer to a display
 * @param render_mode       SINXOS_DISPLAY_RENDER_MODE_PARTIAL/DIRECT/FULL
 */
void sinxos_display_set_render_mode(sinxos_display_t * disp, sinxos_display_render_mode_t render_mode);

/**
 * Set the flush callback which will be called to copy the rendered image to the display.
 * @param disp      pointer to a display
 * @param flush_cb  the flush callback (`px_map` contains the rendered image as raw pixel map and it should be copied to `area` on the display)
 */
void sinxos_display_set_flush_cb(sinxos_display_t * disp, sinxos_display_flush_cb_t flush_cb);

/**
 * Set a callback to be used while LVGL is waiting flushing to be finished.
 * It can do any complex logic to wait, including semaphores, mutexes, polling flags, etc.
 * If not set the `disp->flushing` flag is used which can be cleared with `sinxos_display_flush_ready()`
 * @param disp      pointer to a display
 * @param wait_cb   a callback to call while LVGL is waiting for flush ready.
 *                  If NULL `sinxos_display_flush_ready()` can be used to signal that flushing is ready.
 */
void sinxos_display_set_flush_wait_cb(sinxos_display_t * disp, sinxos_display_flush_wait_cb_t wait_cb);

/**
 * Set the color format of the display.
 * @param disp              pointer to a display
 * @param color_format      Possible values are
 *                          - SINXOS_COLOR_FORMAT_RGB565
 *                          - SINXOS_COLOR_FORMAT_RGB888
 *                          - LV_COLOR_FORMAT_XRGB888
 *                          - LV_COLOR_FORMAT_ARGB888
 *@note To change the endianness of the rendered image in case of RGB565 format
 *      (i.e. swap the 2 bytes) call `sinxos_draw_sw_rgb565_swap` in the flush_cb
 */
void sinxos_display_set_color_format(sinxos_display_t * disp, sinxos_color_format_t color_format);

/**
 * Get the color format of the display
 * @param disp              pointer to a display
 * @return                  the color format
 */
sinxos_color_format_t sinxos_display_get_color_format(sinxos_display_t * disp);

/**
 * Enable anti-aliasing for the render engine
 * @param disp      pointer to a display
 * @param en        true/false
 */
void sinxos_display_set_antialiasing(sinxos_display_t * disp, bool en);

/**
 * Get if anti-aliasing is enabled for a display or not
 * @param disp      pointer to a display (NULL to use the default display)
 * @return          true/false
 */
bool sinxos_display_get_antialiasing(sinxos_display_t * disp);

/**
 * Call from the display driver when the flushing is finished
 * @param disp      pointer to display whose `flush_cb` was called
 */
void sinxos_display_flush_ready(sinxos_display_t * disp);

/**
 * Tell if it's the last area of the refreshing process.
 * Can be called from `flush_cb` to execute some special display refreshing if needed when all areas area flushed.
 * @param disp      pointer to display
 * @return          true: it's the last area to flush;
 *                  false: there are other areas too which will be refreshed soon
 */
bool sinxos_display_flush_is_last(sinxos_display_t * disp);


bool sinxos_display_is_double_buffered(sinxos_display_t * disp);

/*---------------------
 * SCREENS
 *--------------------*/

/**
 * Return a pointer to the active screen on a display
 * @param disp      pointer to display which active screen should be get.
 *                  (NULL to use the default screen)
 * @return          pointer to the active screen object (loaded by 'sinxos_screen_load()')
 */
sinxos_obj_t * sinxos_display_get_screen_active(sinxos_display_t * disp);

/**
 * Return with a pointer to the previous screen. Only used during screen transitions.
 * @param disp      pointer to display which previous screen should be get.
 *                  (NULL to use the default screen)
 * @return          pointer to the previous screen object or NULL if not used now
 */
sinxos_obj_t * sinxos_display_get_screen_prev(sinxos_display_t * disp);

/**
 * Return the top layer. The top layer is the same on all screens and it is above the normal screen layer.
 * @param disp      pointer to display which top layer should be get. (NULL to use the default screen)
 * @return          pointer to the top layer object
 */
sinxos_obj_t * sinxos_display_get_layer_top(sinxos_display_t * disp);

/**
 * Return the sys. layer. The system layer is the same on all screen and it is above the normal screen and the top layer.
 * @param disp      pointer to display which sys. layer should be retrieved. (NULL to use the default screen)
 * @return          pointer to the sys layer object
 */
sinxos_obj_t * sinxos_display_get_layer_sys(sinxos_display_t * disp);

/**
 * Return the bottom layer. The bottom layer is the same on all screen and it is under the normal screen layer.
 * It's visible only if the the screen is transparent.
 * @param disp      pointer to display (NULL to use the default screen)
 * @return          pointer to the bottom layer object
 */
sinxos_obj_t * sinxos_display_get_layer_bottom(sinxos_display_t * disp);

/**
 * Load a screen on the default display
 * @param scr       pointer to a screen
 */
void sinxos_screen_load(struct _sinxos_obj_t * scr);

/**
 * Switch screen with animation
 * @param scr       pointer to the new screen to load
 * @param anim_type type of the animation from `sinxos_screen_load_anim_t`, e.g. `SINXOS_SCR_LOAD_ANIM_MOVE_LEFT`
 * @param time      time of the animation
 * @param delay     delay before the transition
 * @param auto_del  true: automatically delete the old screen
 */
void sinxos_screen_load_anim(sinxos_obj_t * scr, sinxos_screen_load_anim_t anim_type, uint32_t time, uint32_t delay, bool auto_del);

/**
 * Get the active screen of the default display
 * @return          pointer to the active screen
 */
static inline sinxos_obj_t * sinxos_screen_active(void)
{
    return sinxos_display_get_screen_active(sinxos_display_get_default());
}

/**
 * Get the top layer  of the default display
 * @return          pointer to the top layer
 */
static inline sinxos_obj_t * sinxos_layer_top(void)
{
    return sinxos_display_get_layer_top(sinxos_display_get_default());
}

/**
 * Get the system layer  of the default display
 * @return          pointer to the sys layer
 */
static inline sinxos_obj_t * sinxos_layer_sys(void)
{
    return sinxos_display_get_layer_sys(sinxos_display_get_default());
}

/**
 * Get the bottom layer  of the default display
 * @return          pointer to the bottom layer
 */
static inline sinxos_obj_t * sinxos_layer_bottom(void)
{
    return sinxos_display_get_layer_bottom(sinxos_display_get_default());
}

/*---------------------
 * OTHERS
 *--------------------*/

/**
 * Add an event handler to the display
 * @param disp          pointer to a display
 * @param event_cb      an event callback
 * @param filter        event code to react or `GUI_EVENT_ALL`
 * @param user_data     optional user_data
 */
void sinxos_display_add_event_cb(sinxos_display_t * disp, sinxos_event_cb_t event_cb, sinxos_gui_event_code_t filter, void * user_data);

/**
 * Get the number of event attached to a display
 * @param disp          pointer to a display
 * @return              number of events
 */
uint32_t sinxos_display_get_event_count(sinxos_display_t * disp);

/**
 * Get an event descriptor for an event
 * @param disp          pointer to a display
 * @param index         the index of the event
 * @return              the event descriptor
 */
sinxos_event_t * sinxos_display_get_event_dsc(sinxos_display_t * disp, uint32_t index);

/**
 * Remove an event
 * @param disp          pointer to a display
 * @param index         the index of the event to remove
 * @return              true: and event was removed; false: no event was removed
 */
bool sinxos_display_delete_event(sinxos_display_t * disp, uint32_t index);

/**
 * Remove an event_cb with user_data
 * @param disp          pointer to a display
 * @param event_cb      the event_cb of the event to remove
 * @param user_data     user_data
 * @return              the count of the event removed
 */
uint32_t sinxos_display_remove_event_cb_with_user_data(sinxos_display_t * disp, sinxos_event_cb_t event_cb, void * user_data);

/**
 * Send an event to a display
 * @param disp          pointer to a display
 * @param code          an event code. SINXOS_EVENT_...
 * @param param         optional param
 * @return              true: disp wasn't deleted in the event.
 */
bool sinxos_display_send_event(sinxos_display_t * disp, sinxos_gui_event_code_t code, void * param);

/**
 * Set the theme of a display. If there are no user created widgets yet the screens' theme will be updated
 * @param disp      pointer to a display
 * @param th        pointer to a theme
 */
void sinxos_display_set_theme(sinxos_display_t * disp, sinxos_theme_t * th);

/**
 * Get the theme of a display
 * @param disp      pointer to a display
 * @return          the display's theme (can be NULL)
 */
sinxos_theme_t * sinxos_display_get_theme(sinxos_display_t * disp);

/**
 * Get elapsed time since last user activity on a display (e.g. click)
 * @param disp      pointer to a display (NULL to get the overall smallest inactivity)
 * @return          elapsed ticks (milliseconds) since the last activity
 */
uint32_t sinxos_display_get_inactive_time(const sinxos_display_t * disp);

/**
 * Manually trigger an activity on a display
 * @param disp      pointer to a display (NULL to use the default display)
 */
void sinxos_display_trigger_activity(sinxos_display_t * disp);

/**
 * Temporarily enable and disable the invalidation of the display.
 * @param disp      pointer to a display (NULL to use the default display)
 * @param en        true: enable invalidation; false: invalidation
 */
void sinxos_display_enable_invalidation(sinxos_display_t * disp, bool en);

/**
 * Get display invalidation is enabled.
 * @param disp      pointer to a display (NULL to use the default display)
 * @return return   true if invalidation is enabled
 */
bool sinxos_display_is_invalidation_enabled(sinxos_display_t * disp);

/**
 * Get a pointer to the screen refresher timer to
 * modify its parameters with `sinxos_timer_...` functions.
 * @param disp      pointer to a display
 * @return          pointer to the display refresher timer. (NULL on error)
 */
sinxos_timer_t * sinxos_display_get_refr_timer(sinxos_display_t * disp);

/**
 * Delete screen refresher timer
 * @param disp      pointer to a display
 */
void sinxos_display_delete_refr_timer(sinxos_display_t * disp);

void sinxos_display_set_user_data(sinxos_display_t * disp, void * user_data);

void sinxos_display_set_driver_data(sinxos_display_t * disp, void * driver_data);

void * sinxos_display_get_user_data(sinxos_display_t * disp);

void * sinxos_display_get_driver_data(sinxos_display_t * disp);


/*------------------------------------------------
 * To improve backward compatibility
 * Recommended only if you have one display
 *------------------------------------------------*/

#ifndef CONFIG_HOR_RES
/**
 * The horizontal resolution of the currently active display.
 */
#define CONFIG_HOR_RES sinxos_display_get_horizontal_resolution(sinxos_display_get_default())
#endif

#ifndef CONFIG_VER_RES
/**
 * The vertical resolution of the currently active display.
 */
#define CONFIG_VER_RES sinxos_display_get_vertical_resolution(sinxos_display_get_default())
#endif

/**
 * Same as Android's DIP. (Different name is chosen to avoid mistype between LV_DPI and LV_DIP)
 * 1 dip is 1 px on a 160 DPI screen
 * 1 dip is 2 px on a 320 DPI screen
 * https://stackoverflow.com/questions/2025282/what-is-the-difference-between-px-dip-dp-and-sp
 */
#define _SINXOS_DPX_CALC(dpi, n)   ((n) == 0 ? 0 :MAX2((( (dpi) * (n) + 80) / 160), 1)) /*+80 for rounding*/
#define SINXOS_DPX(n)   _SINXOS_DPX_CALC(sinxos_display_get_dpi(NULL), n)

/**
 * Scale the given number of pixels (a distance or size) relative to a 160 DPI display
 * considering the DPI of the default display.
 * It ensures that e.g. `sinxos_dpx(100)` will have the same physical size regardless to the
 * DPI of the display.
 * @param n     the number of pixels to scale
 * @return      `n x current_dpi/160`
 */
static inline int32_t sinxos_dpx(int32_t n)
{
    return SINXOS_DPX(n);
}

/**
 * Scale the given number of pixels (a distance or size) relative to a 160 DPI display
 * considering the DPI of the given display.
 * It ensures that e.g. `sinxos_dpx(100)` will have the same physical size regardless to the
 * DPI of the display.
 * @param disp   a display whose dpi should be considered
 * @param n     the number of pixels to scale
 * @return      `n x current_dpi/160`
 */
static inline int32_t sinxos_display_dpx(const sinxos_display_t * disp, int32_t n)
{
    return _SINXOS_DPX_CALC(sinxos_display_get_dpi(disp), n);
}

#ifdef __cplusplus
} /*extern "C"*/
#endif
