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


typedef enum {
    LTD_EXPLORER_SORT_NONE,
    LTD_EXPLORER_SORT_KIND,
} ltd_file_explorer_sort_t;

#ifdef CONFIG_FILE_EXPLORER_QUICK_ACCESS
typedef enum {
    LTD_EXPLORER_HOME_DIR,
    LTD_EXPLORER_MUSIC_DIR,
    LTD_EXPLORER_PICTURES_DIR,
    LTD_EXPLORER_VIDEO_DIR,
    LTD_EXPLORER_DOCS_DIR,
    LTD_EXPLORER_FS_DIR,
} ltd_file_explorer_dir_t;
#endif

/*Data of canvas*/
typedef struct {
    ltd_obj_t obj;
    ltd_obj_t * cont;
    ltd_obj_t * head_area;
    ltd_obj_t * browser_area;
    ltd_obj_t * file_table;
    ltd_obj_t * path_label;
#ifdef CONFIG_FILE_EXPLORER_QUICK_ACCESS
    ltd_obj_t * quick_access_area;
    ltd_obj_t * list_device;
    ltd_obj_t * list_places;
    char * home_dir;
    char * music_dir;
    char * pictures_dir;
    char * video_dir;
    char * docs_dir;
    char * fs_dir;
#endif
    const char * sel_fn;

#ifdef CONFIG_USE_FILE_EXPLORER
    char   current_path[CONFIG_FILE_EXPLORER_PATH_MAX_LEN];
#endif
    ltd_file_explorer_sort_t sort;
} ltd_file_explorer_t;

extern const ltd_obj_class_t ltd_file_explorer_class;


ltd_obj_t * ltd_file_explorer_create(ltd_obj_t * parent);

/*=====================
 * Setter functions
 *====================*/

#ifdef CONFIG_FILE_EXPLORER_QUICK_ACCESS
/**
 * Set file_explorer
 * @param obj   pointer to a label object
 * @param dir   the dir from 'ltd_file_explorer_dir_t' enum.
 * @param path   path

 */
void ltd_file_explorer_set_quick_access_path(ltd_obj_t * obj, ltd_file_explorer_dir_t dir, const char * path);
#endif

/**
 * Set file_explorer sort
 * @param obj   pointer to a file explorer object
 * @param sort  the sort from 'ltd_file_explorer_sort_t' enum.
 */
void ltd_file_explorer_set_sort(ltd_obj_t * obj, ltd_file_explorer_sort_t sort);

/*=====================
 * Getter functions
 *====================*/

/**
 * Get file explorer Selected file
 * @param obj   pointer to a file explorer object
 * @return      pointer to the file explorer selected file name
 */
const char * ltd_file_explorer_get_selected_file_name(const ltd_obj_t * obj);

/**
 * Get file explorer cur path
 * @param obj   pointer to a file explorer object
 * @return      pointer to the file explorer cur path
 */
const char * ltd_file_explorer_get_current_path(const ltd_obj_t * obj);

/**
 * Get file explorer head area obj
 * @param obj   pointer to a file explorer object
 * @return      pointer to the file explorer head area obj(lv_obj)
 */
ltd_obj_t * ltd_file_explorer_get_header(ltd_obj_t * obj);

/**
 * Get file explorer head area obj
 * @param obj   pointer to a file explorer object
 * @return      pointer to the file explorer quick access area obj(lv_obj)
 */
ltd_obj_t * ltd_file_explorer_get_quick_access_area(ltd_obj_t * obj);

/**
 * Get file explorer path obj(label)
 * @param obj   pointer to a file explorer object
 * @return      pointer to the file explorer path obj(lv_label)
 */
ltd_obj_t * ltd_file_explorer_get_path_label(ltd_obj_t * obj);

#ifdef CONFIG_FILE_EXPLORER_QUICK_ACCESS
/**
 * Get file explorer places list obj(ltd_list)
 * @param obj   pointer to a file explorer object
 * @return      pointer to the file explorer places list obj(ltd_list)
 */
ltd_obj_t * ltd_file_explorer_get_places_list(ltd_obj_t * obj);

/**
 * Get file explorer device list obj(ltd_list)
 * @param obj   pointer to a file explorer object
 * @return      pointer to the file explorer device list obj(ltd_list)
 */
ltd_obj_t * ltd_file_explorer_get_device_list(ltd_obj_t * obj);
#endif

/**
 * Get file explorer file list obj(lv_table)
 * @param obj   pointer to a file explorer object
 * @return      pointer to the file explorer file table obj(lv_table)
 */
ltd_obj_t * ltd_file_explorer_get_file_table(ltd_obj_t * obj);

/**
 * Set file_explorer sort
 * @param obj   pointer to a file explorer object
 * @return the current mode from 'ltd_file_explorer_sort_t'
 */
ltd_file_explorer_sort_t ltd_file_explorer_get_sort(const ltd_obj_t * obj);

/*=====================
 * Other functions
 *====================*/

/**
 * Open a specified path
 * @param obj   pointer to a file explorer object
 * @param dir   pointer to the path
 */
void ltd_file_explorer_open_dir(ltd_obj_t * obj, const char * dir);

#ifdef __cplusplus
} /*extern "C"*/
#endif
