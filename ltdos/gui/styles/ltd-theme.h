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

#include "ltdos/gui/core/ltd-obj.h"


typedef void (*ltd_theme_apply_cb_t)(ltd_theme_t *, ltd_obj_t *);

struct _ltd_theme_t {
    ltd_theme_apply_cb_t apply_cb;
    ltd_theme_t * parent;   /**< Apply the current theme's style on top of this theme.*/
    void * user_data;
    ltd_display_t * disp;
    ltd_color_t color_primary;
    ltd_color_t color_secondary;
    const ltd_font_t * font_small;
    const ltd_font_t * font_normal;
    const ltd_font_t * font_large;
    uint32_t flags;                 /*Any custom flag used by the theme*/
};

/**********************
 *  GLOBAL PROTOTYPES
 **********************/

/**
 * Get the theme assigned to the display of the object
 * @param obj       pointer to a theme object
 * @return          the theme of the object's display (can be NULL)
 */
ltd_theme_t  * ltd_theme_get_from_obj(ltd_obj_t * obj);

/**
 * Apply the active theme on an object
 * @param obj pointer to an object
 */
void ltd_theme_apply(ltd_obj_t * obj);

/**
 * Set a base theme for a theme.
 * The styles from the base them will be added before the styles of the current theme.
 * Arbitrary long chain of themes can be created by setting base themes.
 * @param new_theme pointer to theme which base should be set
 * @param parent pointer to the base theme
 */
void ltd_theme_set_parent(ltd_theme_t * new_theme, ltd_theme_t * parent);

/**
 * Set an apply callback for a theme.
 * The apply callback is used to add styles to different objects
 * @param theme pointer to theme which callback should be set
 * @param apply_cb pointer to the callback
 */
void ltd_theme_set_apply_cb(ltd_theme_t * theme, ltd_theme_apply_cb_t apply_cb);

/**
 * Get the small font of the theme
 * @param obj pointer to an object
 * @return pointer to the font
 */
const ltd_font_t * ltd_theme_get_font_small(ltd_obj_t * obj);
/**
 * Get the normal font of the theme
 * @param obj pointer to an object
 * @return pointer to the font
 */
const ltd_font_t * ltd_theme_get_font_normal(ltd_obj_t * obj);

/**
 * Get the subtitle font of the theme
 * @param obj pointer to an object
 * @return pointer to the font
 */
const ltd_font_t * ltd_theme_get_font_large(ltd_obj_t * obj);

/**
 * Get the primary color of the theme
 * @param obj pointer to an object
 * @return the color
 */
ltd_color_t ltd_theme_get_color_primary(ltd_obj_t * obj);

/**
 * Get the secondary color of the theme
 * @param obj pointer to an object
 * @return the color
 */
ltd_color_t ltd_theme_get_color_secondary(ltd_obj_t * obj);



/*****************
 * DEFAULT THEME *
 *****************/

ltd_theme_t * ltd_theme_default_init(ltd_display_t * disp, ltd_color_t color_primary, ltd_color_t color_secondary, bool dark, const ltd_font_t * font);

/**
 * Get default theme
 * @return a pointer to default theme, or NULL if this is not initialized
 */
ltd_theme_t * ltd_theme_default_get(void);

/**
 * Check if default theme is initialized
 * @return true if default theme is initialized, false otherwise
 */
bool ltd_theme_default_is_inited(void);

/**
 * Deinitialize the default theme
 */
void ltd_theme_default_deinit(void);


#ifdef __cplusplus
} /*extern "C"*/
#endif
