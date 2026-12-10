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
#include "sinxos/gui/core/sinxos-obj.h"


typedef enum {
    SINXOS_EXPLORER_SORT_NONE,
    SINXOS_EXPLORER_SORT_KIND,
} sinxos_file_explorer_sort_t;

#ifdef CONFIG_FILE_EXPLORER_QUICK_ACCESS
typedef enum {
    SINXOS_EXPLORER_HOME_DIR,
    SINXOS_EXPLORER_MUSIC_DIR,
    SINXOS_EXPLORER_PICTURES_DIR,
    SINXOS_EXPLORER_VIDEO_DIR,
    SINXOS_EXPLORER_DOCS_DIR,
    SINXOS_EXPLORER_FS_DIR,
} sinxos_file_explorer_dir_t;
#endif

/*Data of canvas*/
typedef struct {
    sinxos_obj_t obj;
    sinxos_obj_t * cont;
    sinxos_obj_t * head_area;
    sinxos_obj_t * browser_area;
    sinxos_obj_t * file_table;
    sinxos_obj_t * path_label;
#ifdef CONFIG_FILE_EXPLORER_QUICK_ACCESS
    sinxos_obj_t * quick_access_area;
    sinxos_obj_t * list_device;
    sinxos_obj_t * list_places;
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
    sinxos_file_explorer_sort_t sort;
} sinxos_file_explorer_t;

extern const sinxos_obj_class_t sinxos_file_explorer_class;


sinxos_obj_t * sinxos_file_explorer_create(sinxos_obj_t * parent);

/*=====================
 * Setter functions
 *====================*/

#ifdef CONFIG_FILE_EXPLORER_QUICK_ACCESS
/**
 * Set file_explorer
 * @param obj   pointer to a label object
 * @param dir   the dir from 'sinxos_file_explorer_dir_t' enum.
 * @param path   path

 */
void sinxos_file_explorer_set_quick_access_path(sinxos_obj_t * obj, sinxos_file_explorer_dir_t dir, const char * path);
#endif

/**
 * Set file_explorer sort
 * @param obj   pointer to a file explorer object
 * @param sort  the sort from 'sinxos_file_explorer_sort_t' enum.
 */
void sinxos_file_explorer_set_sort(sinxos_obj_t * obj, sinxos_file_explorer_sort_t sort);

/*=====================
 * Getter functions
 *====================*/

/**
 * Get file explorer Selected file
 * @param obj   pointer to a file explorer object
 * @return      pointer to the file explorer selected file name
 */
const char * sinxos_file_explorer_get_selected_file_name(const sinxos_obj_t * obj);

/**
 * Get file explorer cur path
 * @param obj   pointer to a file explorer object
 * @return      pointer to the file explorer cur path
 */
const char * sinxos_file_explorer_get_current_path(const sinxos_obj_t * obj);

/**
 * Get file explorer head area obj
 * @param obj   pointer to a file explorer object
 * @return      pointer to the file explorer head area obj(lv_obj)
 */
sinxos_obj_t * sinxos_file_explorer_get_header(sinxos_obj_t * obj);

/**
 * Get file explorer head area obj
 * @param obj   pointer to a file explorer object
 * @return      pointer to the file explorer quick access area obj(lv_obj)
 */
sinxos_obj_t * sinxos_file_explorer_get_quick_access_area(sinxos_obj_t * obj);

/**
 * Get file explorer path obj(label)
 * @param obj   pointer to a file explorer object
 * @return      pointer to the file explorer path obj(lv_label)
 */
sinxos_obj_t * sinxos_file_explorer_get_path_label(sinxos_obj_t * obj);

#ifdef CONFIG_FILE_EXPLORER_QUICK_ACCESS
/**
 * Get file explorer places list obj(sinxos_list)
 * @param obj   pointer to a file explorer object
 * @return      pointer to the file explorer places list obj(sinxos_list)
 */
sinxos_obj_t * sinxos_file_explorer_get_places_list(sinxos_obj_t * obj);

/**
 * Get file explorer device list obj(sinxos_list)
 * @param obj   pointer to a file explorer object
 * @return      pointer to the file explorer device list obj(sinxos_list)
 */
sinxos_obj_t * sinxos_file_explorer_get_device_list(sinxos_obj_t * obj);
#endif

/**
 * Get file explorer file list obj(lv_table)
 * @param obj   pointer to a file explorer object
 * @return      pointer to the file explorer file table obj(lv_table)
 */
sinxos_obj_t * sinxos_file_explorer_get_file_table(sinxos_obj_t * obj);

/**
 * Set file_explorer sort
 * @param obj   pointer to a file explorer object
 * @return the current mode from 'sinxos_file_explorer_sort_t'
 */
sinxos_file_explorer_sort_t sinxos_file_explorer_get_sort(const sinxos_obj_t * obj);

/*=====================
 * Other functions
 *====================*/

/**
 * Open a specified path
 * @param obj   pointer to a file explorer object
 * @param dir   pointer to the path
 */
void sinxos_file_explorer_open_dir(sinxos_obj_t * obj, const char * dir);

#ifdef __cplusplus
} /*extern "C"*/
#endif
