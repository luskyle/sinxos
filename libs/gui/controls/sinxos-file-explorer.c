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

#include "sinxos/gui/controls/sinxos-file-explorer.h"
#include "sinxos/gui/sinxos-gui-global.h"
#include "sinxos/gui/controls/sinxos-list.h"
#include "sinxos/gui/controls/sinxos-table.h"
#include "sinxos/gui/controls/sinxos-flex.h"
#include "sinxos/gui/controls/sinxos-layout.h"
#include "sinxos/dirent.h"

#ifdef CONFIG_USE_FILE_EXPLORER

#define MY_CLASS &sinxos_file_explorer_class

#define FILE_EXPLORER_QUICK_ACCESS_AREA_WIDTH       (22)
#define FILE_EXPLORER_BROWSER_AREA_WIDTH            (100 - FILE_EXPLORER_QUICK_ACCESS_AREA_WIDTH)

#define quick_access_list_button_style (SINXOS_GLOBAL_DEFAULT()->fe_list_button_style)

static void sinxos_file_explorer_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);

static void browser_file_event_handler(sinxos_event_t * e);
#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
    static void quick_access_event_handler(sinxos_event_t * e);
    static void quick_access_area_event_handler(sinxos_event_t * e);
#endif

static void init_style(sinxos_obj_t * obj);
static void show_dir(sinxos_obj_t * obj, const char * path);
static void strip_ext(char * dir);
static void file_explorer_sort(sinxos_obj_t * obj);
static void sort_by_file_kind(sinxos_obj_t * tb, int16_t lo, int16_t hi);
static void exch_table_item(sinxos_obj_t * tb, int16_t i, int16_t j);
static bool is_end_with(const char * str1, const char * str2);

/**********************
 *  STATIC VARIABLES
 **********************/

const sinxos_obj_class_t sinxos_file_explorer_class = {
    .constructor_cb = sinxos_file_explorer_constructor,
    .width_def      = SINXOS_SIZE_CONTENT,
    .height_def     = SINXOS_SIZE_CONTENT,
    .instance_size  = sizeof(sinxos_file_explorer_t),
    .base_class     = &sinxos_obj_class,
    .name = "file-explorer",
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

sinxos_obj_t * sinxos_file_explorer_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/
#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
void sinxos_file_explorer_set_quick_access_path(sinxos_obj_t * obj, sinxos_file_explorer_dir_t dir, const char * path)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

    /*If path is unavailable */
    if((path == NULL) || (strlen(path) <= 0)) return;

    char ** dir_str = NULL;
    switch(dir) {
        case SINXOS_EXPLORER_HOME_DIR:
            dir_str = &(explorer->home_dir);
            break;
        case SINXOS_EXPLORER_MUSIC_DIR:
            dir_str = &(explorer->music_dir);
            break;
        case SINXOS_EXPLORER_PICTURES_DIR:
            dir_str = &(explorer->pictures_dir);
            break;
        case SINXOS_EXPLORER_VIDEO_DIR:
            dir_str = &(explorer->video_dir);
            break;
        case SINXOS_EXPLORER_DOCS_DIR:
            dir_str = &(explorer->docs_dir);
            break;
        case SINXOS_EXPLORER_FS_DIR:
            dir_str = &(explorer->fs_dir);
            break;

        default:
            return;
            break;
    }

    /*Free the old text*/
    if(*dir_str != NULL) {
        free(*dir_str);
        *dir_str = NULL;
    }

    /*Allocate space for the new text*/
    *dir_str = strdup(path);
}

#endif

void sinxos_file_explorer_set_sort(sinxos_obj_t * obj, sinxos_file_explorer_sort_t sort)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

    explorer->sort = sort;

    file_explorer_sort(obj);
}

/*=====================
 * Getter functions
 *====================*/
const char * sinxos_file_explorer_get_selected_file_name(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

    return explorer->sel_fn;
}

const char * sinxos_file_explorer_get_current_path(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

    return explorer->current_path;
}

sinxos_obj_t * sinxos_file_explorer_get_file_table(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

    return explorer->file_table;
}

sinxos_obj_t * sinxos_file_explorer_get_header(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

    return explorer->head_area;
}

sinxos_obj_t * sinxos_file_explorer_get_quick_access_area(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

    return explorer->quick_access_area;
}

sinxos_obj_t * sinxos_file_explorer_get_path_label(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

    return explorer->path_label;
}

#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
sinxos_obj_t * sinxos_file_explorer_get_places_list(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

    return explorer->list_places;
}

sinxos_obj_t * sinxos_file_explorer_get_device_list(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

    return explorer->list_device;
}

#endif

sinxos_file_explorer_sort_t sinxos_file_explorer_get_sort(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

    return explorer->sort;
}

/*=====================
 * Other functions
 *====================*/
void sinxos_file_explorer_open_dir(sinxos_obj_t * obj, const char * dir)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    show_dir(obj, dir);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/
static void sinxos_file_explorer_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
    explorer->home_dir = NULL;
    explorer->video_dir = NULL;
    explorer->pictures_dir = NULL;
    explorer->music_dir = NULL;
    explorer->docs_dir = NULL;
    explorer->fs_dir = NULL;
#endif

    explorer->sort = SINXOS_EXPLORER_SORT_NONE;

    memset(explorer->current_path, 0, sizeof(explorer->current_path));

    sinxos_obj_set_size(obj, SINXOS_PCT(100), SINXOS_PCT(100));
    sinxos_obj_set_flex_flow(obj, SINXOS_FLEX_FLOW_COLUMN);

    explorer->cont = sinxos_obj_create(obj);
    sinxos_obj_set_width(explorer->cont, SINXOS_PCT(100));
    sinxos_obj_set_flex_grow(explorer->cont, 1);

#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
    /*Quick access bar area on the left*/
    explorer->quick_access_area = sinxos_obj_create(explorer->cont);
    sinxos_obj_set_size(explorer->quick_access_area, SINXOS_PCT(FILE_EXPLORER_QUICK_ACCESS_AREA_WIDTH), SINXOS_PCT(100));
    sinxos_obj_set_flex_flow(explorer->quick_access_area, SINXOS_FLEX_FLOW_COLUMN);
    sinxos_obj_add_event_cb(explorer->quick_access_area, quick_access_area_event_handler, GUI_EVENT_ALL,
                        explorer);
#endif

    /*File table area on the right*/
    explorer->browser_area = sinxos_obj_create(explorer->cont);
#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
    sinxos_obj_set_size(explorer->browser_area, SINXOS_PCT(FILE_EXPLORER_BROWSER_AREA_WIDTH), SINXOS_PCT(100));
#else
    sinxos_obj_set_size(explorer->browser_area, SINXOS_PCT(100), SINXOS_PCT(100));
#endif
    sinxos_obj_set_flex_flow(explorer->browser_area, SINXOS_FLEX_FLOW_COLUMN);

    /*The area displayed above the file browse list(head)*/
    explorer->head_area = sinxos_obj_create(explorer->browser_area);
    sinxos_obj_set_size(explorer->head_area, SINXOS_PCT(100), SINXOS_PCT(14));
    sinxos_obj_remove_flag(explorer->head_area, SINXOS_OBJ_FLAG_SCROLLABLE);

#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
    /*Two lists of quick access bar*/
    sinxos_obj_t * btn;
    /*list 1*/
    explorer->list_device = sinxos_list_create_simple(explorer->quick_access_area);
    sinxos_obj_set_size(explorer->list_device, SINXOS_PCT(100), SINXOS_SIZE_CONTENT);
    sinxos_obj_set_style_bg_color(sinxos_list_add_text(explorer->list_device, "DEVICE"), sinxos_palette_main(SINXOS_PALETTE_ORANGE), 0);

    btn = sinxos_list_add_button_simple(explorer->list_device, NULL, SINXOS_SYMBOL_DRIVE " File System");
    sinxos_obj_add_event_cb(btn, quick_access_event_handler, GUI_EVENT_CLICKED, obj);

    /*list 2*/
    explorer->list_places = sinxos_list_create_simple(explorer->quick_access_area);
    sinxos_obj_set_size(explorer->list_places, SINXOS_PCT(100), SINXOS_SIZE_CONTENT);
    sinxos_obj_set_style_bg_color(sinxos_list_add_text(explorer->list_places, "PLACES"), sinxos_palette_main(SINXOS_PALETTE_LIME), 0);

    btn = sinxos_list_add_button_simple(explorer->list_places, NULL, SINXOS_SYMBOL_HOME " HOME");
    sinxos_obj_add_event_cb(btn, quick_access_event_handler, GUI_EVENT_CLICKED, obj);
    btn = sinxos_list_add_button_simple(explorer->list_places, NULL, SINXOS_SYMBOL_VIDEO " Video");
    sinxos_obj_add_event_cb(btn, quick_access_event_handler, GUI_EVENT_CLICKED, obj);
    btn = sinxos_list_add_button_simple(explorer->list_places, NULL, SINXOS_SYMBOL_IMAGE " Pictures");
    sinxos_obj_add_event_cb(btn, quick_access_event_handler, GUI_EVENT_CLICKED, obj);
    btn = sinxos_list_add_button_simple(explorer->list_places, NULL, SINXOS_SYMBOL_AUDIO " Music");
    sinxos_obj_add_event_cb(btn, quick_access_event_handler, GUI_EVENT_CLICKED, obj);
    btn = sinxos_list_add_button_simple(explorer->list_places, NULL, SINXOS_SYMBOL_FILE "  Documents");
    sinxos_obj_add_event_cb(btn, quick_access_event_handler, GUI_EVENT_CLICKED, obj);
#endif

    /*Show current path*/
    explorer->path_label = sinxos_text_create(explorer->head_area, SINXOS_SYMBOL_EYE_OPEN);
    sinxos_obj_center(explorer->path_label);

    /*Table showing the contents of the table of contents*/
    explorer->file_table = sinxos_table_create(explorer->browser_area);
    sinxos_obj_set_size(explorer->file_table, SINXOS_PCT(100), SINXOS_PCT(86));
    sinxos_table_set_column_width(explorer->file_table, 0, SINXOS_PCT(100));
    sinxos_table_set_column_count(explorer->file_table, 1);
    sinxos_obj_add_event_cb(explorer->file_table, browser_file_event_handler, GUI_EVENT_ALL, obj);

    /*only scroll up and down*/
    sinxos_obj_set_scroll_dir(explorer->file_table, SINXOS_DIR_TOP | SINXOS_DIR_BOTTOM);

    /*Initialize style*/
    init_style(obj);

    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void init_style(sinxos_obj_t * obj)
{
    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

    /*sinxos_file_explorer obj style*/
    sinxos_obj_set_style_radius(obj, 0, 0);
    sinxos_obj_set_style_bg_color(obj, sinxos_get_color_from_hex(0xf2f1f6), 0);

    /*main container style*/
    sinxos_obj_set_style_radius(explorer->cont, 0, 0);
    sinxos_obj_set_style_bg_opa(explorer->cont, SINXOS_OPA_0, 0);
    sinxos_obj_set_style_border_width(explorer->cont, 0, 0);
    sinxos_obj_set_style_outline_width(explorer->cont, 0, 0);
    sinxos_obj_set_style_pad_column(explorer->cont, 0, 0);
    sinxos_obj_set_style_pad_row(explorer->cont, 0, 0);
    sinxos_obj_set_style_flex_flow(explorer->cont, SINXOS_FLEX_FLOW_ROW, 0);
    sinxos_obj_set_style_pad_all(explorer->cont, 0, 0);
    sinxos_obj_set_style_layout(explorer->cont, SINXOS_LAYOUT_FLEX, 0);

    /*head cont style*/
    sinxos_obj_set_style_radius(explorer->head_area, 0, 0);
    sinxos_obj_set_style_border_width(explorer->head_area, 0, 0);
    sinxos_obj_set_style_pad_top(explorer->head_area, 0, 0);

#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
    /*Quick access bar container style*/
    sinxos_obj_set_style_pad_all(explorer->quick_access_area, 0, 0);
    sinxos_obj_set_style_pad_row(explorer->quick_access_area, 20, 0);
    sinxos_obj_set_style_radius(explorer->quick_access_area, 0, 0);
    sinxos_obj_set_style_border_width(explorer->quick_access_area, 1, 0);
    sinxos_obj_set_style_outline_width(explorer->quick_access_area, 0, 0);
    sinxos_obj_set_style_bg_color(explorer->quick_access_area, sinxos_get_color_from_hex(0xf2f1f6), 0);
#endif

    /*File browser container style*/
    sinxos_obj_set_style_pad_all(explorer->browser_area, 0, 0);
    sinxos_obj_set_style_pad_row(explorer->browser_area, 0, 0);
    sinxos_obj_set_style_radius(explorer->browser_area, 0, 0);
    sinxos_obj_set_style_border_width(explorer->browser_area, 0, 0);
    sinxos_obj_set_style_outline_width(explorer->browser_area, 0, 0);
    sinxos_obj_set_style_bg_color(explorer->browser_area, sinxos_get_color_from_hex(0xffffff), 0);

    /*Style of the table in the browser container*/
    sinxos_obj_set_style_bg_color(explorer->file_table, sinxos_get_color_from_hex(0xffffff), 0);
    sinxos_obj_set_style_pad_all(explorer->file_table, 0, 0);
    sinxos_obj_set_style_radius(explorer->file_table, 0, 0);
    sinxos_obj_set_style_border_width(explorer->file_table, 0, 0);
    sinxos_obj_set_style_outline_width(explorer->file_table, 0, 0);

#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
    /*Style of the list in the quick access bar*/
    sinxos_obj_set_style_border_width(explorer->list_device, 0, 0);
    sinxos_obj_set_style_outline_width(explorer->list_device, 0, 0);
    sinxos_obj_set_style_radius(explorer->list_device, 0, 0);
    sinxos_obj_set_style_pad_all(explorer->list_device, 0, 0);

    sinxos_obj_set_style_border_width(explorer->list_places, 0, 0);
    sinxos_obj_set_style_outline_width(explorer->list_places, 0, 0);
    sinxos_obj_set_style_radius(explorer->list_places, 0, 0);
    sinxos_obj_set_style_pad_all(explorer->list_places, 0, 0);

    /*Style of the quick access list btn in the quick access bar*/
    sinxos_style_init(&quick_access_list_button_style);
    sinxos_style_set_border_width(&quick_access_list_button_style, 0);
    sinxos_style_set_bg_color(&quick_access_list_button_style, sinxos_get_color_from_hex(0xf2f1f6));

    uint32_t i, j;
    for(i = 0; i < sinxos_obj_get_child_count(explorer->quick_access_area); i++) {
        sinxos_obj_t * child = sinxos_obj_get_child(explorer->quick_access_area, i);
        if(sinxos_obj_check_type(child, &sinxos_list_class)) {
            for(j = 0; j < sinxos_obj_get_child_count(child); j++) {
                sinxos_obj_t * list_child = sinxos_obj_get_child(child, j);
                if(sinxos_obj_check_type(list_child, &sinxos_list_button_class)) {
                    sinxos_obj_add_style(list_child, &quick_access_list_button_style, 0);
                }
            }
        }
    }
#endif

}

#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
static void quick_access_event_handler(sinxos_event_t * e)
{
    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * btn = sinxos_event_get_current_target(e);
    sinxos_obj_t * obj = sinxos_event_get_user_data(e);

    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

    if(code == GUI_EVENT_CLICKED) {
        char ** path = NULL;
        sinxos_obj_t * label = sinxos_obj_get_child(btn, -1);
        char * label_text = sinxos_text_get_text(label);

        if((strcmp(label_text, SINXOS_SYMBOL_HOME " HOME") == 0)) {
            path = &(explorer->home_dir);
        }
        else if((strcmp(label_text, SINXOS_SYMBOL_VIDEO " Video") == 0)) {
            path = &(explorer->video_dir);
        }
        else if((strcmp(label_text, SINXOS_SYMBOL_IMAGE " Pictures") == 0)) {
            path = &(explorer->pictures_dir);
        }
        else if((strcmp(label_text, SINXOS_SYMBOL_AUDIO " Music") == 0)) {
            path = &(explorer->music_dir);
        }
        else if((strcmp(label_text, SINXOS_SYMBOL_FILE "  Documents") == 0)) {
            path = &(explorer->docs_dir);
        }
        else if((strcmp(label_text, SINXOS_SYMBOL_DRIVE " File System") == 0)) {
            path = &(explorer->fs_dir);
        }

        if(path != NULL)
            show_dir(obj, *path);
    }
}

static void quick_access_area_event_handler(sinxos_event_t * e)
{
    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * area = sinxos_event_get_current_target(e);
    sinxos_obj_t * obj = sinxos_event_get_user_data(e);

    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

    if(code == GUI_EVENT_LAYOUT_CHANGED) {
        if(sinxos_obj_has_flag(area, SINXOS_OBJ_FLAG_HIDDEN))
            sinxos_obj_set_size(explorer->browser_area, SINXOS_PCT(100), SINXOS_PCT(100));
        else
            sinxos_obj_set_size(explorer->browser_area, SINXOS_PCT(FILE_EXPLORER_BROWSER_AREA_WIDTH), SINXOS_PCT(100));
    }
}
#endif

static void browser_file_event_handler(sinxos_event_t * e)
{
    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_user_data(e);

    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

    if(code == GUI_EVENT_VALUE_CHANGED) {
        char file_name[CONFIG_FILE_EXPLORER_PATH_MAX_LEN];
        const char * str_fn = NULL;
        uint32_t row;
        uint32_t col;

        memset(file_name, 0, sizeof(file_name));
        sinxos_table_get_selected_cell(explorer->file_table, &row, &col);
        str_fn = sinxos_table_get_cell_value(explorer->file_table, row, col);

        str_fn = str_fn + 5;
        if((strcmp(str_fn, ".") == 0))  return;

        if((strcmp(str_fn, "..") == 0) && (strlen(explorer->current_path) > 3)) {
            strip_ext(explorer->current_path);
            /*Remove the last '/' character*/
            strip_ext(explorer->current_path);
            snprintf((char *)file_name, sizeof(file_name), "%s", explorer->current_path);
        }
        else {
            if(strcmp(str_fn, "..") != 0) {
                snprintf((char *)file_name, sizeof(file_name), "%s%s", explorer->current_path, str_fn);
            }
        }

        DIR* dir;
        dir = opendir(file_name);
        if (dir)
        {
            closedir(dir);
            show_dir(obj, (char *)file_name);
        }
        else
        {
            if(strcmp(str_fn, "..") != 0) {
                explorer->sel_fn = str_fn;
                sinxos_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
            }
        }
    }
    else if(code == GUI_EVENT_SIZE_CHANGED) {
        sinxos_table_set_column_width(explorer->file_table, 0, sinxos_obj_get_width(explorer->file_table));
    }
    else if((code == GUI_EVENT_CLICKED) || (code == GUI_EVENT_RELEASED)) {
        sinxos_obj_send_event(obj, GUI_EVENT_CLICKED, NULL);
    }
}

static void show_dir(sinxos_obj_t * obj, const char * path)
{
    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

    char fn[CONFIG_FILE_EXPLORER_PATH_MAX_LEN];
    uint16_t index = 0;

    DIR* dir = opendir(path);
    if (dir == NULL)
    {
        SINXOS_LOG_USER("Open dir error %d!", get_errno());
        return;
    }

    sinxos_table_set_cell_value_fmt(explorer->file_table, index++, 0, SINXOS_SYMBOL_DIRECTORY "  %s", ".");
    sinxos_table_set_cell_value_fmt(explorer->file_table, index++, 0, SINXOS_SYMBOL_DIRECTORY "  %s", "..");
    sinxos_table_set_cell_value(explorer->file_table, 0, 1, "0");
    sinxos_table_set_cell_value(explorer->file_table, 1, 1, "0");


    struct dirent *entryp = NULL, *result = NULL;

    while(1) {
        int ret = readdir_r(dir, entryp, &result);
        if(ret > 0) {
            SINXOS_LOG_USER("Driver, file or directory is not exists %d!", ret);
            break;
        }

        /*fn is empty, if not more files to read*/
        if(strlen(fn) == 0) {
            SINXOS_LOG_USER("Not more files to read!");
            break;
        }

        if((is_end_with(fn, ".png") == true)  || (is_end_with(fn, ".PNG") == true)  || \
           (is_end_with(fn, ".jpg") == true) || (is_end_with(fn, ".JPG") == true) || \
           (is_end_with(fn, ".bmp") == true) || (is_end_with(fn, ".BMP") == true) || \
           (is_end_with(fn, ".gif") == true) || (is_end_with(fn, ".GIF") == true)) {
            sinxos_table_set_cell_value_fmt(explorer->file_table, index, 0, SINXOS_SYMBOL_IMAGE "  %s", fn);
            sinxos_table_set_cell_value(explorer->file_table, index, 1, "1");
        }
        else if((is_end_with(fn, ".mp3") == true) || (is_end_with(fn, ".MP3") == true)) {
            sinxos_table_set_cell_value_fmt(explorer->file_table, index, 0, SINXOS_SYMBOL_AUDIO "  %s", fn);
            sinxos_table_set_cell_value(explorer->file_table, index, 1, "2");
        }
        else if((is_end_with(fn, ".mp4") == true) || (is_end_with(fn, ".MP4") == true)) {
            sinxos_table_set_cell_value_fmt(explorer->file_table, index, 0, SINXOS_SYMBOL_VIDEO "  %s", fn);
            sinxos_table_set_cell_value(explorer->file_table, index, 1, "3");
        }
        else if((is_end_with(fn, ".") == true) || (is_end_with(fn, "..") == true)) {
            /*is dir*/
            continue;
        }
        else if(fn[0] == '/') {/*is dir*/
            sinxos_table_set_cell_value_fmt(explorer->file_table, index, 0, SINXOS_SYMBOL_DIRECTORY "  %s", fn + 1);
            sinxos_table_set_cell_value(explorer->file_table, index, 1, "0");
        }
        else {
            sinxos_table_set_cell_value_fmt(explorer->file_table, index, 0, SINXOS_SYMBOL_FILE "  %s", fn);
            sinxos_table_set_cell_value(explorer->file_table, index, 1, "4");
        }

        index++;
    }

    closedir(dir);

    sinxos_table_set_row_count(explorer->file_table, index);
    file_explorer_sort(obj);
    sinxos_obj_send_event(obj, GUI_EVENT_READY, NULL);

    /*Move the table to the top*/
    sinxos_obj_scroll_to_y(explorer->file_table, 0, SINXOS_ANIM_OFF);

    memset(explorer->current_path, 0, sizeof(explorer->current_path));
    strncpy(explorer->current_path, path, sizeof(explorer->current_path) - 1);
    sinxos_text_set_text_fmt(explorer->path_label, SINXOS_SYMBOL_EYE_OPEN" %s", path);

    size_t current_path_len = strlen(explorer->current_path);
    if((*((explorer->current_path) + current_path_len) != '/') && (current_path_len < CONFIG_FILE_EXPLORER_PATH_MAX_LEN)) {
        *((explorer->current_path) + current_path_len) = '/';
    }
}

/*Remove the specified suffix*/
static void strip_ext(char * dir)
{
    char * end = dir + strlen(dir);

    while(end >= dir && *end != '/') {
        --end;
    }

    if(end > dir) {
        *end = '\0';
    }
    else if(end == dir) {
        *(end + 1) = '\0';
    }
}

static void exch_table_item(sinxos_obj_t * tb, int16_t i, int16_t j)
{
    const char * tmp;
    tmp = sinxos_table_get_cell_value(tb, i, 0);
    sinxos_table_set_cell_value(tb, 0, 2, tmp);
    sinxos_table_set_cell_value(tb, i, 0, sinxos_table_get_cell_value(tb, j, 0));
    sinxos_table_set_cell_value(tb, j, 0, sinxos_table_get_cell_value(tb, 0, 2));

    tmp = sinxos_table_get_cell_value(tb, i, 1);
    sinxos_table_set_cell_value(tb, 0, 2, tmp);
    sinxos_table_set_cell_value(tb, i, 1, sinxos_table_get_cell_value(tb, j, 1));
    sinxos_table_set_cell_value(tb, j, 1, sinxos_table_get_cell_value(tb, 0, 2));
}

static void file_explorer_sort(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_file_explorer_t * explorer = (sinxos_file_explorer_t *)obj;

    uint16_t sum = sinxos_table_get_row_count(explorer->file_table);

    if(sum > 1) {
        switch(explorer->sort) {
            case SINXOS_EXPLORER_SORT_NONE:
                break;
            case SINXOS_EXPLORER_SORT_KIND:
                sort_by_file_kind(explorer->file_table, 0, (sum - 1));
                break;
            default:
                break;
        }
    }
}

/*Quick sort 3 way*/
static void sort_by_file_kind(sinxos_obj_t * tb, int16_t lo, int16_t hi)
{
    if(lo >= hi) return;

    int16_t lt = lo;
    int16_t i = lo + 1;
    int16_t gt = hi;
    const char * v = sinxos_table_get_cell_value(tb, lo, 1);
    while(i <= gt) {
        if(strcmp(sinxos_table_get_cell_value(tb, i, 1), v) < 0)
            exch_table_item(tb, lt++, i++);
        else if(strcmp(sinxos_table_get_cell_value(tb, i, 1), v) > 0)
            exch_table_item(tb, i, gt--);
        else
            i++;
    }

    sort_by_file_kind(tb, lo, lt - 1);
    sort_by_file_kind(tb, gt + 1, hi);
}

static bool is_end_with(const char * str1, const char * str2)
{
    if(str1 == NULL || str2 == NULL)
        return false;

    uint16_t len1 = strlen(str1);
    uint16_t len2 = strlen(str2);
    if((len1 < len2) || (len1 == 0 || len2 == 0))
        return false;

    while(len2 >= 1) {
        if(str2[len2 - 1] != str1[len1 - 1])
            return false;

        len2--;
        len1--;
    }

    return true;
}

#endif  /*CONFIG_USE_FILE_EXPLORER*/
