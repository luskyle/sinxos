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

#include "sinxos/gui/ltd-gui.h"
#include "kernel/core/ltd-timer.h"
#include "sinxos/gui/events/ltd-base-event.h"
#include "sinxos/gui/core/misc/ltd-gui-types.h"
#include "misc/ltd-color.h"
#include "draw/ltd-draw.h"


typedef enum {
    LTD_DISPLAY_ROTATION_0 = 0,
    LTD_DISPLAY_ROTATION_90,
    LTD_DISPLAY_ROTATION_180,
    LTD_DISPLAY_ROTATION_270
} ltd_display_rotation_t;


typedef enum {
    /**
     * Use the buffer(s) to render the screen is smaller parts.
     * This way the buffers can be smaller then the display to save RAM. At least 1/10 screen size buffer(s) are recommended.
     */
    LTD_DISPLAY_RENDER_MODE_PARTIAL,

    /**
     * The buffer(s) has to be screen sized and LVGL will render into the correct location of the buffer.
     * This way the buffer always contain the whole image. Only the changed ares will be updated.
     * With 2 buffers the buffers' content are kept in sync automatically and in flush_cb only address change is required.
     */
    LTD_DISPLAY_RENDER_MODE_DIRECT,

    /**
     * Always redraw the whole screen even if only one pixel has been changed.
     * With 2 buffers in flush_cb only and address change is required.
     */
    LTD_DISPLAY_RENDER_MODE_FULL,
} ltd_display_render_mode_t;

typedef enum {
    LTD_SCR_LOAD_ANIM_NONE,
    LTD_SCR_LOAD_ANIM_OVER_LEFT,
    LTD_SCR_LOAD_ANIM_OVER_RIGHT,
    LTD_SCR_LOAD_ANIM_OVER_TOP,
    LTD_SCR_LOAD_ANIM_OVER_BOTTOM,
    LTD_SCR_LOAD_ANIM_MOVE_LEFT,
    LTD_SCR_LOAD_ANIM_MOVE_RIGHT,
    LTD_SCR_LOAD_ANIM_MOVE_TOP,
    LTD_SCR_LOAD_ANIM_MOVE_BOTTOM,
    LTD_SCR_LOAD_ANIM_FADE_IN,
    LTD_SCR_LOAD_ANIM_FADE_ON = LTD_SCR_LOAD_ANIM_FADE_IN, /*For backward compatibility*/
    LTD_SCR_LOAD_ANIM_FADE_OUT,
    LTD_SCR_LOAD_ANIM_OUT_LEFT,
    LTD_SCR_LOAD_ANIM_OUT_RIGHT,
    LTD_SCR_LOAD_ANIM_OUT_TOP,
    LTD_SCR_LOAD_ANIM_OUT_BOTTOM,
} ltd_screen_load_anim_t;

typedef void (*ltd_display_flush_cb_t)(ltd_display_t * disp, const ltd_area_t * area, uint8_t * px_map);
typedef void (*ltd_display_flush_wait_cb_t)(ltd_display_t * disp);


/**
 * Create a new display with the given resolution
 * @param hor_res   horizontal resolution in pixels
 * @param ver_res   vertical resolution in pixels
 * @return          pointer to a display object or `NULL` on error
 */
ltd_display_t * ltd_display_create(int32_t hor_res, int32_t ver_res);

/**
 * Remove a display
 * @param disp      pointer to display
 */
void ltd_display_delete(ltd_display_t * disp);

/**
 * Set a default display. The new screens will be created on it by default.
 * @param disp      pointer to a display
 */
void ltd_display_set_default(ltd_display_t * disp);

/**
 * Get the default display
 * @return          pointer to the default display
 */
ltd_display_t * ltd_display_get_default(void);

/**
 * Get the next display.
 * @param disp      pointer to the current display. NULL to initialize.
 * @return          the next display or NULL if no more. Gives the first display when the parameter is NULL.
 */
ltd_display_t * ltd_display_get_next(ltd_display_t * disp);

/*---------------------
 * RESOLUTION
 *--------------------*/

/**
 * Sets the resolution of a display. `GUI_EVENT_RESOLUTION_CHANGED` event will be sent.
 * Here the native resolution of the device should be set. If the display will be rotated later with
 * `ltd_display_set_rotation` LVGL will swap the hor. and ver. resolution automatically.
 * @param disp      pointer to a display
 * @param hor_res   the new horizontal resolution
 * @param ver_res   the new vertical resolution
 */
void ltd_display_set_resolution(ltd_display_t * disp, int32_t hor_res, int32_t ver_res);

/**
 * It's not mandatory to use the whole display for LVGL, however in some cases physical resolution is important.
 * For example the touchpad still sees whole resolution and the values needs to be converted
 * to the active LVGL display area.
 * @param disp      pointer to a display
 * @param hor_res   the new physical horizontal resolution, or -1 to assume it's the same as the normal hor. res.
 * @param ver_res   the new physical vertical resolution, or -1 to assume it's the same as the normal hor. res.
 */
void ltd_display_set_physical_resolution(ltd_display_t * disp, int32_t hor_res, int32_t ver_res);

/**
 * If physical resolution is not the same as the normal resolution
 * the offset of the active display area can be set here.
 * @param disp      pointer to a display
 * @param x         X offset
 * @param y         Y offset
 */
void ltd_display_set_offset(ltd_display_t * disp, int32_t x, int32_t y);

/**
 * Set the rotation of this display. LVGL will swap the horizontal and vertical resolutions internally.
 * @param disp      pointer to a display (NULL to use the default display)
 * @param rotation  `LTD_DISPLAY_ROTATION_0/90/180/270`
 */
void ltd_display_set_rotation(ltd_display_t * disp, ltd_display_rotation_t rotation);

/**
 * Set the DPI (dot per inch) of the display.
 * dpi = sqrt(hor_res^2 + ver_res^2) / diagonal"
 * @param disp      pointer to a display
 * @param dpi       the new DPI
 */
void ltd_display_set_dpi(ltd_display_t * disp, int32_t dpi);

/**
 * Get the horizontal resolution of a display.
 * @param disp      pointer to a display (NULL to use the default display)
 * @return          the horizontal resolution of the display.
 */
int32_t ltd_display_get_horizontal_resolution(const ltd_display_t * disp);

/**
 * Get the vertical resolution of a display
 * @param disp      pointer to a display (NULL to use the default display)
 * @return          the vertical resolution of the display
 */
int32_t ltd_display_get_vertical_resolution(const ltd_display_t * disp);

/**
 * Get the physical horizontal resolution of a display
 * @param disp      pointer to a display (NULL to use the default display)
 * @return the      physical horizontal resolution of the display
 */
int32_t ltd_display_get_physical_horizontal_resolution(const ltd_display_t * disp);

/**
 * Get the physical vertical resolution of a display
 * @param disp      pointer to a display (NULL to use the default display)
 * @return          the physical vertical resolution of the display
 */
int32_t ltd_display_get_physical_vertical_resolution(const ltd_display_t * disp);

/**
 * Get the horizontal offset from the full / physical display
 * @param disp      pointer to a display (NULL to use the default display)
 * @return          the horizontal offset from the physical display
 */
int32_t ltd_display_get_offset_x(const ltd_display_t * disp);

/**
 * Get the vertical offset from the full / physical display
 * @param disp      pointer to a display (NULL to use the default display)
 * @return          the horizontal offset from the physical display
 */
int32_t ltd_display_get_offset_y(const ltd_display_t * disp);

/**
 * Get the current rotation of this display.
 * @param disp      pointer to a display (NULL to use the default display)
 * @return          the current rotation
 */
ltd_display_rotation_t ltd_display_get_rotation(ltd_display_t * disp);

/**
 * Get the DPI of the display
 * @param disp      pointer to a display (NULL to use the default display)
 * @return          dpi of the display
 */
int32_t ltd_display_get_dpi(const ltd_display_t * disp);

/*---------------------
 * BUFFERING
 *--------------------*/

/**
 * Set the buffers for a display, similarly to `ltd_display_set_draw_buffers`, but accept the raw buffer pointers.
 * @param disp              pointer to a display
 * @param buf1              first buffer
 * @param buf2              second buffer (can be `NULL`)
 * @param buf_size          buffer size in byte
 * @param render_mode       LTD_DISPLAY_RENDER_MODE_PARTIAL/DIRECT/FULL
 */
void ltd_display_set_buffers(ltd_display_t * disp, void * buf1, void * buf2, uint32_t buf_size, ltd_display_render_mode_t render_mode);

/**
 * Set the buffers for a display, accept a draw buffer pointer.
 * Normally use `ltd_display_set_buffers` is enough for most cases.
 * Use this function when an existing ltd_draw_buf_t is available.
 * @param disp              pointer to a display
 * @param buf1              first buffer
 * @param buf2              second buffer (can be `NULL`)
 */
void ltd_display_set_draw_buffers(ltd_display_t * disp, ltd_draw_buf_t * buf1, ltd_draw_buf_t * buf2);

/**
 * Set display render mode
 * @param disp              pointer to a display
 * @param render_mode       LTD_DISPLAY_RENDER_MODE_PARTIAL/DIRECT/FULL
 */
void ltd_display_set_render_mode(ltd_display_t * disp, ltd_display_render_mode_t render_mode);

/**
 * Set the flush callback which will be called to copy the rendered image to the display.
 * @param disp      pointer to a display
 * @param flush_cb  the flush callback (`px_map` contains the rendered image as raw pixel map and it should be copied to `area` on the display)
 */
void ltd_display_set_flush_cb(ltd_display_t * disp, ltd_display_flush_cb_t flush_cb);

/**
 * Set a callback to be used while LVGL is waiting flushing to be finished.
 * It can do any complex logic to wait, including semaphores, mutexes, polling flags, etc.
 * If not set the `disp->flushing` flag is used which can be cleared with `ltd_display_flush_ready()`
 * @param disp      pointer to a display
 * @param wait_cb   a callback to call while LVGL is waiting for flush ready.
 *                  If NULL `ltd_display_flush_ready()` can be used to signal that flushing is ready.
 */
void ltd_display_set_flush_wait_cb(ltd_display_t * disp, ltd_display_flush_wait_cb_t wait_cb);

/**
 * Set the color format of the display.
 * @param disp              pointer to a display
 * @param color_format      Possible values are
 *                          - LTD_COLOR_FORMAT_RGB565
 *                          - LTD_COLOR_FORMAT_RGB888
 *                          - LV_COLOR_FORMAT_XRGB888
 *                          - LV_COLOR_FORMAT_ARGB888
 *@note To change the endianness of the rendered image in case of RGB565 format
 *      (i.e. swap the 2 bytes) call `ltd_draw_sw_rgb565_swap` in the flush_cb
 */
void ltd_display_set_color_format(ltd_display_t * disp, ltd_color_format_t color_format);

/**
 * Get the color format of the display
 * @param disp              pointer to a display
 * @return                  the color format
 */
ltd_color_format_t ltd_display_get_color_format(ltd_display_t * disp);

/**
 * Enable anti-aliasing for the render engine
 * @param disp      pointer to a display
 * @param en        true/false
 */
void ltd_display_set_antialiasing(ltd_display_t * disp, bool en);

/**
 * Get if anti-aliasing is enabled for a display or not
 * @param disp      pointer to a display (NULL to use the default display)
 * @return          true/false
 */
bool ltd_display_get_antialiasing(ltd_display_t * disp);

/**
 * Call from the display driver when the flushing is finished
 * @param disp      pointer to display whose `flush_cb` was called
 */
void ltd_display_flush_ready(ltd_display_t * disp);

/**
 * Tell if it's the last area of the refreshing process.
 * Can be called from `flush_cb` to execute some special display refreshing if needed when all areas area flushed.
 * @param disp      pointer to display
 * @return          true: it's the last area to flush;
 *                  false: there are other areas too which will be refreshed soon
 */
bool ltd_display_flush_is_last(ltd_display_t * disp);


bool ltd_display_is_double_buffered(ltd_display_t * disp);

/*---------------------
 * SCREENS
 *--------------------*/

/**
 * Return a pointer to the active screen on a display
 * @param disp      pointer to display which active screen should be get.
 *                  (NULL to use the default screen)
 * @return          pointer to the active screen object (loaded by 'ltd_screen_load()')
 */
ltd_obj_t * ltd_display_get_screen_active(ltd_display_t * disp);

/**
 * Return with a pointer to the previous screen. Only used during screen transitions.
 * @param disp      pointer to display which previous screen should be get.
 *                  (NULL to use the default screen)
 * @return          pointer to the previous screen object or NULL if not used now
 */
ltd_obj_t * ltd_display_get_screen_prev(ltd_display_t * disp);

/**
 * Return the top layer. The top layer is the same on all screens and it is above the normal screen layer.
 * @param disp      pointer to display which top layer should be get. (NULL to use the default screen)
 * @return          pointer to the top layer object
 */
ltd_obj_t * ltd_display_get_layer_top(ltd_display_t * disp);

/**
 * Return the sys. layer. The system layer is the same on all screen and it is above the normal screen and the top layer.
 * @param disp      pointer to display which sys. layer should be retrieved. (NULL to use the default screen)
 * @return          pointer to the sys layer object
 */
ltd_obj_t * ltd_display_get_layer_sys(ltd_display_t * disp);

/**
 * Return the bottom layer. The bottom layer is the same on all screen and it is under the normal screen layer.
 * It's visible only if the the screen is transparent.
 * @param disp      pointer to display (NULL to use the default screen)
 * @return          pointer to the bottom layer object
 */
ltd_obj_t * ltd_display_get_layer_bottom(ltd_display_t * disp);

/**
 * Load a screen on the default display
 * @param scr       pointer to a screen
 */
void ltd_screen_load(struct _ltd_obj_t * scr);

/**
 * Switch screen with animation
 * @param scr       pointer to the new screen to load
 * @param anim_type type of the animation from `ltd_screen_load_anim_t`, e.g. `LTD_SCR_LOAD_ANIM_MOVE_LEFT`
 * @param time      time of the animation
 * @param delay     delay before the transition
 * @param auto_del  true: automatically delete the old screen
 */
void ltd_screen_load_anim(ltd_obj_t * scr, ltd_screen_load_anim_t anim_type, uint32_t time, uint32_t delay, bool auto_del);

/**
 * Get the active screen of the default display
 * @return          pointer to the active screen
 */
static inline ltd_obj_t * ltd_screen_active(void)
{
    return ltd_display_get_screen_active(ltd_display_get_default());
}

/**
 * Get the top layer  of the default display
 * @return          pointer to the top layer
 */
static inline ltd_obj_t * ltd_layer_top(void)
{
    return ltd_display_get_layer_top(ltd_display_get_default());
}

/**
 * Get the system layer  of the default display
 * @return          pointer to the sys layer
 */
static inline ltd_obj_t * ltd_layer_sys(void)
{
    return ltd_display_get_layer_sys(ltd_display_get_default());
}

/**
 * Get the bottom layer  of the default display
 * @return          pointer to the bottom layer
 */
static inline ltd_obj_t * ltd_layer_bottom(void)
{
    return ltd_display_get_layer_bottom(ltd_display_get_default());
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
void ltd_display_add_event_cb(ltd_display_t * disp, ltd_event_cb_t event_cb, ltd_gui_event_code_t filter, void * user_data);

/**
 * Get the number of event attached to a display
 * @param disp          pointer to a display
 * @return              number of events
 */
uint32_t ltd_display_get_event_count(ltd_display_t * disp);

/**
 * Get an event descriptor for an event
 * @param disp          pointer to a display
 * @param index         the index of the event
 * @return              the event descriptor
 */
ltd_event_t * ltd_display_get_event_dsc(ltd_display_t * disp, uint32_t index);

/**
 * Remove an event
 * @param disp          pointer to a display
 * @param index         the index of the event to remove
 * @return              true: and event was removed; false: no event was removed
 */
bool ltd_display_delete_event(ltd_display_t * disp, uint32_t index);

/**
 * Remove an event_cb with user_data
 * @param disp          pointer to a display
 * @param event_cb      the event_cb of the event to remove
 * @param user_data     user_data
 * @return              the count of the event removed
 */
uint32_t ltd_display_remove_event_cb_with_user_data(ltd_display_t * disp, ltd_event_cb_t event_cb, void * user_data);

/**
 * Send an event to a display
 * @param disp          pointer to a display
 * @param code          an event code. LTD_EVENT_...
 * @param param         optional param
 * @return              true: disp wasn't deleted in the event.
 */
bool ltd_display_send_event(ltd_display_t * disp, ltd_gui_event_code_t code, void * param);

/**
 * Set the theme of a display. If there are no user created widgets yet the screens' theme will be updated
 * @param disp      pointer to a display
 * @param th        pointer to a theme
 */
void ltd_display_set_theme(ltd_display_t * disp, ltd_theme_t * th);

/**
 * Get the theme of a display
 * @param disp      pointer to a display
 * @return          the display's theme (can be NULL)
 */
ltd_theme_t * ltd_display_get_theme(ltd_display_t * disp);

/**
 * Get elapsed time since last user activity on a display (e.g. click)
 * @param disp      pointer to a display (NULL to get the overall smallest inactivity)
 * @return          elapsed ticks (milliseconds) since the last activity
 */
uint32_t ltd_display_get_inactive_time(const ltd_display_t * disp);

/**
 * Manually trigger an activity on a display
 * @param disp      pointer to a display (NULL to use the default display)
 */
void ltd_display_trigger_activity(ltd_display_t * disp);

/**
 * Temporarily enable and disable the invalidation of the display.
 * @param disp      pointer to a display (NULL to use the default display)
 * @param en        true: enable invalidation; false: invalidation
 */
void ltd_display_enable_invalidation(ltd_display_t * disp, bool en);

/**
 * Get display invalidation is enabled.
 * @param disp      pointer to a display (NULL to use the default display)
 * @return return   true if invalidation is enabled
 */
bool ltd_display_is_invalidation_enabled(ltd_display_t * disp);

/**
 * Get a pointer to the screen refresher timer to
 * modify its parameters with `ltd_timer_...` functions.
 * @param disp      pointer to a display
 * @return          pointer to the display refresher timer. (NULL on error)
 */
ltd_timer_t * ltd_display_get_refr_timer(ltd_display_t * disp);

/**
 * Delete screen refresher timer
 * @param disp      pointer to a display
 */
void ltd_display_delete_refr_timer(ltd_display_t * disp);

void ltd_display_set_user_data(ltd_display_t * disp, void * user_data);

void ltd_display_set_driver_data(ltd_display_t * disp, void * driver_data);

void * ltd_display_get_user_data(ltd_display_t * disp);

void * ltd_display_get_driver_data(ltd_display_t * disp);


/*------------------------------------------------
 * To improve backward compatibility
 * Recommended only if you have one display
 *------------------------------------------------*/

#ifndef CONFIG_HOR_RES
/**
 * The horizontal resolution of the currently active display.
 */
#define CONFIG_HOR_RES ltd_display_get_horizontal_resolution(ltd_display_get_default())
#endif

#ifndef CONFIG_VER_RES
/**
 * The vertical resolution of the currently active display.
 */
#define CONFIG_VER_RES ltd_display_get_vertical_resolution(ltd_display_get_default())
#endif

/**
 * Same as Android's DIP. (Different name is chosen to avoid mistype between LV_DPI and LV_DIP)
 * 1 dip is 1 px on a 160 DPI screen
 * 1 dip is 2 px on a 320 DPI screen
 * https://stackoverflow.com/questions/2025282/what-is-the-difference-between-px-dip-dp-and-sp
 */
#define _LTD_DPX_CALC(dpi, n)   ((n) == 0 ? 0 :MAX2((( (dpi) * (n) + 80) / 160), 1)) /*+80 for rounding*/
#define LTD_DPX(n)   _LTD_DPX_CALC(ltd_display_get_dpi(NULL), n)

/**
 * Scale the given number of pixels (a distance or size) relative to a 160 DPI display
 * considering the DPI of the default display.
 * It ensures that e.g. `ltd_dpx(100)` will have the same physical size regardless to the
 * DPI of the display.
 * @param n     the number of pixels to scale
 * @return      `n x current_dpi/160`
 */
static inline int32_t ltd_dpx(int32_t n)
{
    return LTD_DPX(n);
}

/**
 * Scale the given number of pixels (a distance or size) relative to a 160 DPI display
 * considering the DPI of the given display.
 * It ensures that e.g. `ltd_dpx(100)` will have the same physical size regardless to the
 * DPI of the display.
 * @param disp   a display whose dpi should be considered
 * @param n     the number of pixels to scale
 * @return      `n x current_dpi/160`
 */
static inline int32_t ltd_display_dpx(const ltd_display_t * disp, int32_t n)
{
    return _LTD_DPX_CALC(ltd_display_get_dpi(disp), n);
}

#ifdef __cplusplus
} /*extern "C"*/
#endif
