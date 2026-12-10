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

#include "sinxos/gui/core/sinxos-obj.h"


typedef void (*sinxos_theme_apply_cb_t)(sinxos_theme_t *, sinxos_obj_t *);

struct _sinxos_theme_t {
    sinxos_theme_apply_cb_t apply_cb;
    sinxos_theme_t * parent;   /**< Apply the current theme's style on top of this theme.*/
    void * user_data;
    sinxos_display_t * disp;
    sinxos_color_t color_primary;
    sinxos_color_t color_secondary;
    const sinxos_font_t * font_small;
    const sinxos_font_t * font_normal;
    const sinxos_font_t * font_large;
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
sinxos_theme_t  * sinxos_theme_get_from_obj(sinxos_obj_t * obj);

/**
 * Apply the active theme on an object
 * @param obj pointer to an object
 */
void sinxos_theme_apply(sinxos_obj_t * obj);

/**
 * Set a base theme for a theme.
 * The styles from the base them will be added before the styles of the current theme.
 * Arbitrary long chain of themes can be created by setting base themes.
 * @param new_theme pointer to theme which base should be set
 * @param parent pointer to the base theme
 */
void sinxos_theme_set_parent(sinxos_theme_t * new_theme, sinxos_theme_t * parent);

/**
 * Set an apply callback for a theme.
 * The apply callback is used to add styles to different objects
 * @param theme pointer to theme which callback should be set
 * @param apply_cb pointer to the callback
 */
void sinxos_theme_set_apply_cb(sinxos_theme_t * theme, sinxos_theme_apply_cb_t apply_cb);

/**
 * Get the small font of the theme
 * @param obj pointer to an object
 * @return pointer to the font
 */
const sinxos_font_t * sinxos_theme_get_font_small(sinxos_obj_t * obj);
/**
 * Get the normal font of the theme
 * @param obj pointer to an object
 * @return pointer to the font
 */
const sinxos_font_t * sinxos_theme_get_font_normal(sinxos_obj_t * obj);

/**
 * Get the subtitle font of the theme
 * @param obj pointer to an object
 * @return pointer to the font
 */
const sinxos_font_t * sinxos_theme_get_font_large(sinxos_obj_t * obj);

/**
 * Get the primary color of the theme
 * @param obj pointer to an object
 * @return the color
 */
sinxos_color_t sinxos_theme_get_color_primary(sinxos_obj_t * obj);

/**
 * Get the secondary color of the theme
 * @param obj pointer to an object
 * @return the color
 */
sinxos_color_t sinxos_theme_get_color_secondary(sinxos_obj_t * obj);



/*****************
 * DEFAULT THEME *
 *****************/

sinxos_theme_t * sinxos_theme_default_init(sinxos_display_t * disp, sinxos_color_t color_primary, sinxos_color_t color_secondary, bool dark, const sinxos_font_t * font);

/**
 * Get default theme
 * @return a pointer to default theme, or NULL if this is not initialized
 */
sinxos_theme_t * sinxos_theme_default_get(void);

/**
 * Check if default theme is initialized
 * @return true if default theme is initialized, false otherwise
 */
bool sinxos_theme_default_is_inited(void);

/**
 * Deinitialize the default theme
 */
void sinxos_theme_default_deinit(void);


#ifdef __cplusplus
} /*extern "C"*/
#endif
