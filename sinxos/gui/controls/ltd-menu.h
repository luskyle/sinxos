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
#include "sinxos/gui/core/ltd-obj.h"


enum _ltd_menu_mode_header_t {
    LTD_MENU_HEADER_TOP_FIXED, /* Header is positioned at the top */
    LTD_MENU_HEADER_TOP_UNFIXED, /* Header is positioned at the top and can be scrolled out of view*/
    LTD_MENU_HEADER_BOTTOM_FIXED /* Header is positioned at the bottom */
};

typedef uint8_t ltd_menu_mode_header_t;

enum _ltd_menu_mode_root_back_button_t {
    LTD_MENU_ROOT_BACK_BUTTON_DISABLED,
    LTD_MENU_ROOT_BACK_BUTTON_ENABLED
};

typedef uint8_t ltd_menu_mode_root_back_button_t;

typedef struct ltd_menu_load_page_event_data_t
{
    ltd_obj_t * menu;
    ltd_obj_t * page;
} ltd_menu_load_page_event_data_t;

typedef struct {
    ltd_obj_t * page;
} ltd_menu_history_t;

typedef struct {
    ltd_obj_t obj;
    ltd_obj_t * storage; /* a pointer to obj that is the parent of all pages not displayed */
    ltd_obj_t * main;
    ltd_obj_t * main_page;
    ltd_obj_t * main_header;
    ltd_obj_t *
    main_header_back_btn; /* a pointer to obj that on click triggers back btn event handler, can be same as 'main_header' */
    ltd_obj_t * main_header_title;
    ltd_obj_t * sidebar;
    ltd_obj_t * sidebar_page;
    ltd_obj_t * sidebar_header;
    ltd_obj_t *
    sidebar_header_back_btn; /* a pointer to obj that on click triggers back btn event handler, can be same as 'sidebar_header' */
    ltd_obj_t * sidebar_header_title;
    ltd_obj_t * selected_tab;
    ltd_ll_t history_ll;
    uint8_t cur_depth;
    uint8_t prev_depth;
    uint8_t sidebar_generated : 1;
    ltd_menu_mode_header_t mode_header : 2;
    ltd_menu_mode_root_back_button_t mode_root_back_btn : 1;
} ltd_menu_t;

typedef struct {
    ltd_obj_t obj;
    char  *  title;
    bool     static_title;
} ltd_menu_page_t;

 extern const ltd_obj_class_t ltd_menu_class;
 extern const ltd_obj_class_t ltd_menu_page_class;
 extern const ltd_obj_class_t ltd_menu_cont_class;
 extern const ltd_obj_class_t ltd_menu_section_class;
 extern const ltd_obj_class_t ltd_menu_separator_class;
 extern const ltd_obj_class_t ltd_menu_sidebar_cont_class;
 extern const ltd_obj_class_t ltd_menu_main_cont_class;
 extern const ltd_obj_class_t ltd_menu_sidebar_header_cont_class;
 extern const ltd_obj_class_t ltd_menu_main_header_cont_class;
/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create a menu object
 * @param parent    pointer to an object, it will be the parent of the new menu
 * @return          pointer to the created menu
 */
ltd_obj_t * ltd_menu_create(ltd_obj_t * parent);

/**
 * Create a menu page object
 * @param parent    pointer to menu object
 * @param title     pointer to text for title in header (NULL to not display title)
 * @return          pointer to the created menu page
 */
ltd_obj_t * ltd_menu_page_create(ltd_obj_t * parent, char const * const title);

/**
 * Create a menu cont object
 * @param parent    pointer to an object, it will be the parent of the new menu cont object
 * @return          pointer to the created menu cont
 */
ltd_obj_t * ltd_menu_cont_create(ltd_obj_t * parent);

/**
 * Create a menu section object
 * @param parent    pointer to an object, it will be the parent of the new menu section object
 * @return          pointer to the created menu section
 */
ltd_obj_t * ltd_menu_section_create(ltd_obj_t * parent);

/**
 * Create a menu separator object
 * @param parent    pointer to an object, it will be the parent of the new menu separator object
 * @return          pointer to the created menu separator
 */
ltd_obj_t * ltd_menu_separator_create(ltd_obj_t * parent);
/*=====================
 * Setter functions
 *====================*/
/**
 * Set menu page to display in main
 * @param obj       pointer to the menu
 * @param page      pointer to the menu page to set (NULL to clear main and clear menu history)
 */
void ltd_menu_set_page(ltd_obj_t * obj, ltd_obj_t * page);

/**
 * Set menu page title
 * @param page      pointer to the menu page
 * @param title     pointer to text for title in header (NULL to not display title)
 */
void ltd_menu_set_page_title(ltd_obj_t * page, char const * const title);

/**
 * Set menu page title with a static text. It will not be saved by the label so the 'text' variable
 * has to be 'alive' while the page exists.
 * @param page      pointer to the menu page
 * @param title     pointer to text for title in header (NULL to not display title)
 */
void ltd_menu_set_page_title_static(ltd_obj_t * page, char const * const title);

/**
 * Set menu page to display in sidebar
 * @param obj       pointer to the menu
 * @param page      pointer to the menu page to set (NULL to clear sidebar)
 */
void ltd_menu_set_sidebar_page(ltd_obj_t * obj, ltd_obj_t * page);

/**
 * Set the how the header should behave and its position
 * @param obj       pointer to a menu
 * @param mode      LTD_MENU_HEADER_TOP_FIXED/TOP_UNFIXED/BOTTOM_FIXED
 */
void ltd_menu_set_mode_header(ltd_obj_t * obj, ltd_menu_mode_header_t mode);

/**
 * Set whether back button should appear at root
 * @param obj       pointer to a menu
 * @param mode      LTD_MENU_ROOT_BACK_BUTTON_DISABLED/ENABLED
 */
void ltd_menu_set_mode_root_back_button(ltd_obj_t * obj, ltd_menu_mode_root_back_button_t mode);

/**
 * Add menu to the menu item
 * @param menu      pointer to the menu
 * @param obj       pointer to the obj
 * @param page      pointer to the page to load when obj is clicked
 */
void ltd_menu_set_load_page_event(ltd_obj_t * menu, ltd_obj_t * obj, ltd_obj_t * page);

/*=====================
 * Getter functions
 *====================*/
/**
* Get a pointer to menu page that is currently displayed in main
* @param obj        pointer to the menu
* @return           pointer to current page
*/
ltd_obj_t * ltd_menu_get_cur_main_page(ltd_obj_t * obj);

/**
* Get a pointer to menu page that is currently displayed in sidebar
* @param obj        pointer to the menu
* @return           pointer to current page
*/
ltd_obj_t * ltd_menu_get_cur_sidebar_page(ltd_obj_t * obj);

/**
* Get a pointer to main header obj
* @param obj        pointer to the menu
* @return           pointer to main header obj
*/
ltd_obj_t * ltd_menu_get_main_header(ltd_obj_t * obj);

/**
* Get a pointer to main header back btn obj
* @param obj        pointer to the menu
* @return           pointer to main header back btn obj
*/
ltd_obj_t * ltd_menu_get_main_header_back_button(ltd_obj_t * obj);

/**
* Get a pointer to sidebar header obj
* @param obj        pointer to the menu
* @return           pointer to sidebar header obj
*/
ltd_obj_t * ltd_menu_get_sidebar_header(ltd_obj_t * obj);

/**
* Get a pointer to sidebar header obj
* @param obj        pointer to the menu
* @return           pointer to sidebar header back btn obj
*/
ltd_obj_t * ltd_menu_get_sidebar_header_back_button(ltd_obj_t * obj);

/**
 * Check if an obj is a root back btn
 * @param menu      pointer to the menu
 * @param obj       pointer to the back button
 * @return          true if it is a root back btn
 */
bool ltd_menu_back_button_is_root(ltd_obj_t * menu, ltd_obj_t * obj);

/**
 * Clear menu history
 * @param obj       pointer to the menu
 */
void ltd_menu_clear_history(ltd_obj_t * obj);


#ifdef __cplusplus
} /*extern "C"*/
#endif
