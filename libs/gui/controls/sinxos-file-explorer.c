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

#include "sinxos/gui/controls/ltd-file-explorer.h"
#include "sinxos/gui/ltd-gui-global.h"
#include "sinxos/gui/controls/ltd-list.h"
#include "sinxos/gui/controls/ltd-table.h"
#include "sinxos/gui/controls/ltd-flex.h"
#include "sinxos/gui/controls/ltd-layout.h"
#include "sinxos/dirent.h"

#ifdef CONFIG_USE_FILE_EXPLORER

#define MY_CLASS &ltd_file_explorer_class

#define FILE_EXPLORER_QUICK_ACCESS_AREA_WIDTH       (22)
#define FILE_EXPLORER_BROWSER_AREA_WIDTH            (100 - FILE_EXPLORER_QUICK_ACCESS_AREA_WIDTH)

#define quick_access_list_button_style (LTD_GLOBAL_DEFAULT()->fe_list_button_style)

static void ltd_file_explorer_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);

static void browser_file_event_handler(ltd_event_t * e);
#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
    static void quick_access_event_handler(ltd_event_t * e);
    static void quick_access_area_event_handler(ltd_event_t * e);
#endif

static void init_style(ltd_obj_t * obj);
static void show_dir(ltd_obj_t * obj, const char * path);
static void strip_ext(char * dir);
static void file_explorer_sort(ltd_obj_t * obj);
static void sort_by_file_kind(ltd_obj_t * tb, int16_t lo, int16_t hi);
static void exch_table_item(ltd_obj_t * tb, int16_t i, int16_t j);
static bool is_end_with(const char * str1, const char * str2);

/**********************
 *  STATIC VARIABLES
 **********************/

const ltd_obj_class_t ltd_file_explorer_class = {
    .constructor_cb = ltd_file_explorer_constructor,
    .width_def      = LTD_SIZE_CONTENT,
    .height_def     = LTD_SIZE_CONTENT,
    .instance_size  = sizeof(ltd_file_explorer_t),
    .base_class     = &ltd_obj_class,
    .name = "file-explorer",
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

ltd_obj_t * ltd_file_explorer_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/
#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
void ltd_file_explorer_set_quick_access_path(ltd_obj_t * obj, ltd_file_explorer_dir_t dir, const char * path)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

    /*If path is unavailable */
    if((path == NULL) || (strlen(path) <= 0)) return;

    char ** dir_str = NULL;
    switch(dir) {
        case LTD_EXPLORER_HOME_DIR:
            dir_str = &(explorer->home_dir);
            break;
        case LTD_EXPLORER_MUSIC_DIR:
            dir_str = &(explorer->music_dir);
            break;
        case LTD_EXPLORER_PICTURES_DIR:
            dir_str = &(explorer->pictures_dir);
            break;
        case LTD_EXPLORER_VIDEO_DIR:
            dir_str = &(explorer->video_dir);
            break;
        case LTD_EXPLORER_DOCS_DIR:
            dir_str = &(explorer->docs_dir);
            break;
        case LTD_EXPLORER_FS_DIR:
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

void ltd_file_explorer_set_sort(ltd_obj_t * obj, ltd_file_explorer_sort_t sort)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

    explorer->sort = sort;

    file_explorer_sort(obj);
}

/*=====================
 * Getter functions
 *====================*/
const char * ltd_file_explorer_get_selected_file_name(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

    return explorer->sel_fn;
}

const char * ltd_file_explorer_get_current_path(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

    return explorer->current_path;
}

ltd_obj_t * ltd_file_explorer_get_file_table(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

    return explorer->file_table;
}

ltd_obj_t * ltd_file_explorer_get_header(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

    return explorer->head_area;
}

ltd_obj_t * ltd_file_explorer_get_quick_access_area(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

    return explorer->quick_access_area;
}

ltd_obj_t * ltd_file_explorer_get_path_label(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

    return explorer->path_label;
}

#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
ltd_obj_t * ltd_file_explorer_get_places_list(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

    return explorer->list_places;
}

ltd_obj_t * ltd_file_explorer_get_device_list(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

    return explorer->list_device;
}

#endif

ltd_file_explorer_sort_t ltd_file_explorer_get_sort(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

    return explorer->sort;
}

/*=====================
 * Other functions
 *====================*/
void ltd_file_explorer_open_dir(ltd_obj_t * obj, const char * dir)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    show_dir(obj, dir);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/
static void ltd_file_explorer_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
    explorer->home_dir = NULL;
    explorer->video_dir = NULL;
    explorer->pictures_dir = NULL;
    explorer->music_dir = NULL;
    explorer->docs_dir = NULL;
    explorer->fs_dir = NULL;
#endif

    explorer->sort = LTD_EXPLORER_SORT_NONE;

    memset(explorer->current_path, 0, sizeof(explorer->current_path));

    ltd_obj_set_size(obj, LTD_PCT(100), LTD_PCT(100));
    ltd_obj_set_flex_flow(obj, LTD_FLEX_FLOW_COLUMN);

    explorer->cont = ltd_obj_create(obj);
    ltd_obj_set_width(explorer->cont, LTD_PCT(100));
    ltd_obj_set_flex_grow(explorer->cont, 1);

#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
    /*Quick access bar area on the left*/
    explorer->quick_access_area = ltd_obj_create(explorer->cont);
    ltd_obj_set_size(explorer->quick_access_area, LTD_PCT(FILE_EXPLORER_QUICK_ACCESS_AREA_WIDTH), LTD_PCT(100));
    ltd_obj_set_flex_flow(explorer->quick_access_area, LTD_FLEX_FLOW_COLUMN);
    ltd_obj_add_event_cb(explorer->quick_access_area, quick_access_area_event_handler, GUI_EVENT_ALL,
                        explorer);
#endif

    /*File table area on the right*/
    explorer->browser_area = ltd_obj_create(explorer->cont);
#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
    ltd_obj_set_size(explorer->browser_area, LTD_PCT(FILE_EXPLORER_BROWSER_AREA_WIDTH), LTD_PCT(100));
#else
    ltd_obj_set_size(explorer->browser_area, LTD_PCT(100), LTD_PCT(100));
#endif
    ltd_obj_set_flex_flow(explorer->browser_area, LTD_FLEX_FLOW_COLUMN);

    /*The area displayed above the file browse list(head)*/
    explorer->head_area = ltd_obj_create(explorer->browser_area);
    ltd_obj_set_size(explorer->head_area, LTD_PCT(100), LTD_PCT(14));
    ltd_obj_remove_flag(explorer->head_area, LTD_OBJ_FLAG_SCROLLABLE);

#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
    /*Two lists of quick access bar*/
    ltd_obj_t * btn;
    /*list 1*/
    explorer->list_device = ltd_list_create_simple(explorer->quick_access_area);
    ltd_obj_set_size(explorer->list_device, LTD_PCT(100), LTD_SIZE_CONTENT);
    ltd_obj_set_style_bg_color(ltd_list_add_text(explorer->list_device, "DEVICE"), ltd_palette_main(LTD_PALETTE_ORANGE), 0);

    btn = ltd_list_add_button_simple(explorer->list_device, NULL, LTD_SYMBOL_DRIVE " File System");
    ltd_obj_add_event_cb(btn, quick_access_event_handler, GUI_EVENT_CLICKED, obj);

    /*list 2*/
    explorer->list_places = ltd_list_create_simple(explorer->quick_access_area);
    ltd_obj_set_size(explorer->list_places, LTD_PCT(100), LTD_SIZE_CONTENT);
    ltd_obj_set_style_bg_color(ltd_list_add_text(explorer->list_places, "PLACES"), ltd_palette_main(LTD_PALETTE_LIME), 0);

    btn = ltd_list_add_button_simple(explorer->list_places, NULL, LTD_SYMBOL_HOME " HOME");
    ltd_obj_add_event_cb(btn, quick_access_event_handler, GUI_EVENT_CLICKED, obj);
    btn = ltd_list_add_button_simple(explorer->list_places, NULL, LTD_SYMBOL_VIDEO " Video");
    ltd_obj_add_event_cb(btn, quick_access_event_handler, GUI_EVENT_CLICKED, obj);
    btn = ltd_list_add_button_simple(explorer->list_places, NULL, LTD_SYMBOL_IMAGE " Pictures");
    ltd_obj_add_event_cb(btn, quick_access_event_handler, GUI_EVENT_CLICKED, obj);
    btn = ltd_list_add_button_simple(explorer->list_places, NULL, LTD_SYMBOL_AUDIO " Music");
    ltd_obj_add_event_cb(btn, quick_access_event_handler, GUI_EVENT_CLICKED, obj);
    btn = ltd_list_add_button_simple(explorer->list_places, NULL, LTD_SYMBOL_FILE "  Documents");
    ltd_obj_add_event_cb(btn, quick_access_event_handler, GUI_EVENT_CLICKED, obj);
#endif

    /*Show current path*/
    explorer->path_label = ltd_text_create(explorer->head_area, LTD_SYMBOL_EYE_OPEN);
    ltd_obj_center(explorer->path_label);

    /*Table showing the contents of the table of contents*/
    explorer->file_table = ltd_table_create(explorer->browser_area);
    ltd_obj_set_size(explorer->file_table, LTD_PCT(100), LTD_PCT(86));
    ltd_table_set_column_width(explorer->file_table, 0, LTD_PCT(100));
    ltd_table_set_column_count(explorer->file_table, 1);
    ltd_obj_add_event_cb(explorer->file_table, browser_file_event_handler, GUI_EVENT_ALL, obj);

    /*only scroll up and down*/
    ltd_obj_set_scroll_dir(explorer->file_table, LTD_DIR_TOP | LTD_DIR_BOTTOM);

    /*Initialize style*/
    init_style(obj);

    LTD_TRACE_OBJ_CREATE("finished");
}

static void init_style(ltd_obj_t * obj)
{
    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

    /*ltd_file_explorer obj style*/
    ltd_obj_set_style_radius(obj, 0, 0);
    ltd_obj_set_style_bg_color(obj, ltd_get_color_from_hex(0xf2f1f6), 0);

    /*main container style*/
    ltd_obj_set_style_radius(explorer->cont, 0, 0);
    ltd_obj_set_style_bg_opa(explorer->cont, LTD_OPA_0, 0);
    ltd_obj_set_style_border_width(explorer->cont, 0, 0);
    ltd_obj_set_style_outline_width(explorer->cont, 0, 0);
    ltd_obj_set_style_pad_column(explorer->cont, 0, 0);
    ltd_obj_set_style_pad_row(explorer->cont, 0, 0);
    ltd_obj_set_style_flex_flow(explorer->cont, LTD_FLEX_FLOW_ROW, 0);
    ltd_obj_set_style_pad_all(explorer->cont, 0, 0);
    ltd_obj_set_style_layout(explorer->cont, LTD_LAYOUT_FLEX, 0);

    /*head cont style*/
    ltd_obj_set_style_radius(explorer->head_area, 0, 0);
    ltd_obj_set_style_border_width(explorer->head_area, 0, 0);
    ltd_obj_set_style_pad_top(explorer->head_area, 0, 0);

#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
    /*Quick access bar container style*/
    ltd_obj_set_style_pad_all(explorer->quick_access_area, 0, 0);
    ltd_obj_set_style_pad_row(explorer->quick_access_area, 20, 0);
    ltd_obj_set_style_radius(explorer->quick_access_area, 0, 0);
    ltd_obj_set_style_border_width(explorer->quick_access_area, 1, 0);
    ltd_obj_set_style_outline_width(explorer->quick_access_area, 0, 0);
    ltd_obj_set_style_bg_color(explorer->quick_access_area, ltd_get_color_from_hex(0xf2f1f6), 0);
#endif

    /*File browser container style*/
    ltd_obj_set_style_pad_all(explorer->browser_area, 0, 0);
    ltd_obj_set_style_pad_row(explorer->browser_area, 0, 0);
    ltd_obj_set_style_radius(explorer->browser_area, 0, 0);
    ltd_obj_set_style_border_width(explorer->browser_area, 0, 0);
    ltd_obj_set_style_outline_width(explorer->browser_area, 0, 0);
    ltd_obj_set_style_bg_color(explorer->browser_area, ltd_get_color_from_hex(0xffffff), 0);

    /*Style of the table in the browser container*/
    ltd_obj_set_style_bg_color(explorer->file_table, ltd_get_color_from_hex(0xffffff), 0);
    ltd_obj_set_style_pad_all(explorer->file_table, 0, 0);
    ltd_obj_set_style_radius(explorer->file_table, 0, 0);
    ltd_obj_set_style_border_width(explorer->file_table, 0, 0);
    ltd_obj_set_style_outline_width(explorer->file_table, 0, 0);

#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
    /*Style of the list in the quick access bar*/
    ltd_obj_set_style_border_width(explorer->list_device, 0, 0);
    ltd_obj_set_style_outline_width(explorer->list_device, 0, 0);
    ltd_obj_set_style_radius(explorer->list_device, 0, 0);
    ltd_obj_set_style_pad_all(explorer->list_device, 0, 0);

    ltd_obj_set_style_border_width(explorer->list_places, 0, 0);
    ltd_obj_set_style_outline_width(explorer->list_places, 0, 0);
    ltd_obj_set_style_radius(explorer->list_places, 0, 0);
    ltd_obj_set_style_pad_all(explorer->list_places, 0, 0);

    /*Style of the quick access list btn in the quick access bar*/
    ltd_style_init(&quick_access_list_button_style);
    ltd_style_set_border_width(&quick_access_list_button_style, 0);
    ltd_style_set_bg_color(&quick_access_list_button_style, ltd_get_color_from_hex(0xf2f1f6));

    uint32_t i, j;
    for(i = 0; i < ltd_obj_get_child_count(explorer->quick_access_area); i++) {
        ltd_obj_t * child = ltd_obj_get_child(explorer->quick_access_area, i);
        if(ltd_obj_check_type(child, &ltd_list_class)) {
            for(j = 0; j < ltd_obj_get_child_count(child); j++) {
                ltd_obj_t * list_child = ltd_obj_get_child(child, j);
                if(ltd_obj_check_type(list_child, &ltd_list_button_class)) {
                    ltd_obj_add_style(list_child, &quick_access_list_button_style, 0);
                }
            }
        }
    }
#endif

}

#if CONFIG_FILE_EXPLORER_QUICK_ACCESS
static void quick_access_event_handler(ltd_event_t * e)
{
    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * btn = ltd_event_get_current_target(e);
    ltd_obj_t * obj = ltd_event_get_user_data(e);

    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

    if(code == GUI_EVENT_CLICKED) {
        char ** path = NULL;
        ltd_obj_t * label = ltd_obj_get_child(btn, -1);
        char * label_text = ltd_text_get_text(label);

        if((strcmp(label_text, LTD_SYMBOL_HOME " HOME") == 0)) {
            path = &(explorer->home_dir);
        }
        else if((strcmp(label_text, LTD_SYMBOL_VIDEO " Video") == 0)) {
            path = &(explorer->video_dir);
        }
        else if((strcmp(label_text, LTD_SYMBOL_IMAGE " Pictures") == 0)) {
            path = &(explorer->pictures_dir);
        }
        else if((strcmp(label_text, LTD_SYMBOL_AUDIO " Music") == 0)) {
            path = &(explorer->music_dir);
        }
        else if((strcmp(label_text, LTD_SYMBOL_FILE "  Documents") == 0)) {
            path = &(explorer->docs_dir);
        }
        else if((strcmp(label_text, LTD_SYMBOL_DRIVE " File System") == 0)) {
            path = &(explorer->fs_dir);
        }

        if(path != NULL)
            show_dir(obj, *path);
    }
}

static void quick_access_area_event_handler(ltd_event_t * e)
{
    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * area = ltd_event_get_current_target(e);
    ltd_obj_t * obj = ltd_event_get_user_data(e);

    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

    if(code == GUI_EVENT_LAYOUT_CHANGED) {
        if(ltd_obj_has_flag(area, LTD_OBJ_FLAG_HIDDEN))
            ltd_obj_set_size(explorer->browser_area, LTD_PCT(100), LTD_PCT(100));
        else
            ltd_obj_set_size(explorer->browser_area, LTD_PCT(FILE_EXPLORER_BROWSER_AREA_WIDTH), LTD_PCT(100));
    }
}
#endif

static void browser_file_event_handler(ltd_event_t * e)
{
    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * obj = ltd_event_get_user_data(e);

    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

    if(code == GUI_EVENT_VALUE_CHANGED) {
        char file_name[CONFIG_FILE_EXPLORER_PATH_MAX_LEN];
        const char * str_fn = NULL;
        uint32_t row;
        uint32_t col;

        memset(file_name, 0, sizeof(file_name));
        ltd_table_get_selected_cell(explorer->file_table, &row, &col);
        str_fn = ltd_table_get_cell_value(explorer->file_table, row, col);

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
                ltd_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, NULL);
            }
        }
    }
    else if(code == GUI_EVENT_SIZE_CHANGED) {
        ltd_table_set_column_width(explorer->file_table, 0, ltd_obj_get_width(explorer->file_table));
    }
    else if((code == GUI_EVENT_CLICKED) || (code == GUI_EVENT_RELEASED)) {
        ltd_obj_send_event(obj, GUI_EVENT_CLICKED, NULL);
    }
}

static void show_dir(ltd_obj_t * obj, const char * path)
{
    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

    char fn[CONFIG_FILE_EXPLORER_PATH_MAX_LEN];
    uint16_t index = 0;

    DIR* dir = opendir(path);
    if (dir == NULL)
    {
        LTD_LOG_USER("Open dir error %d!", get_errno());
        return;
    }

    ltd_table_set_cell_value_fmt(explorer->file_table, index++, 0, LTD_SYMBOL_DIRECTORY "  %s", ".");
    ltd_table_set_cell_value_fmt(explorer->file_table, index++, 0, LTD_SYMBOL_DIRECTORY "  %s", "..");
    ltd_table_set_cell_value(explorer->file_table, 0, 1, "0");
    ltd_table_set_cell_value(explorer->file_table, 1, 1, "0");


    struct dirent *entryp = NULL, *result = NULL;

    while(1) {
        int ret = readdir_r(dir, entryp, &result);
        if(ret > 0) {
            LTD_LOG_USER("Driver, file or directory is not exists %d!", ret);
            break;
        }

        /*fn is empty, if not more files to read*/
        if(strlen(fn) == 0) {
            LTD_LOG_USER("Not more files to read!");
            break;
        }

        if((is_end_with(fn, ".png") == true)  || (is_end_with(fn, ".PNG") == true)  || \
           (is_end_with(fn, ".jpg") == true) || (is_end_with(fn, ".JPG") == true) || \
           (is_end_with(fn, ".bmp") == true) || (is_end_with(fn, ".BMP") == true) || \
           (is_end_with(fn, ".gif") == true) || (is_end_with(fn, ".GIF") == true)) {
            ltd_table_set_cell_value_fmt(explorer->file_table, index, 0, LTD_SYMBOL_IMAGE "  %s", fn);
            ltd_table_set_cell_value(explorer->file_table, index, 1, "1");
        }
        else if((is_end_with(fn, ".mp3") == true) || (is_end_with(fn, ".MP3") == true)) {
            ltd_table_set_cell_value_fmt(explorer->file_table, index, 0, LTD_SYMBOL_AUDIO "  %s", fn);
            ltd_table_set_cell_value(explorer->file_table, index, 1, "2");
        }
        else if((is_end_with(fn, ".mp4") == true) || (is_end_with(fn, ".MP4") == true)) {
            ltd_table_set_cell_value_fmt(explorer->file_table, index, 0, LTD_SYMBOL_VIDEO "  %s", fn);
            ltd_table_set_cell_value(explorer->file_table, index, 1, "3");
        }
        else if((is_end_with(fn, ".") == true) || (is_end_with(fn, "..") == true)) {
            /*is dir*/
            continue;
        }
        else if(fn[0] == '/') {/*is dir*/
            ltd_table_set_cell_value_fmt(explorer->file_table, index, 0, LTD_SYMBOL_DIRECTORY "  %s", fn + 1);
            ltd_table_set_cell_value(explorer->file_table, index, 1, "0");
        }
        else {
            ltd_table_set_cell_value_fmt(explorer->file_table, index, 0, LTD_SYMBOL_FILE "  %s", fn);
            ltd_table_set_cell_value(explorer->file_table, index, 1, "4");
        }

        index++;
    }

    closedir(dir);

    ltd_table_set_row_count(explorer->file_table, index);
    file_explorer_sort(obj);
    ltd_obj_send_event(obj, GUI_EVENT_READY, NULL);

    /*Move the table to the top*/
    ltd_obj_scroll_to_y(explorer->file_table, 0, LTD_ANIM_OFF);

    memset(explorer->current_path, 0, sizeof(explorer->current_path));
    strncpy(explorer->current_path, path, sizeof(explorer->current_path) - 1);
    ltd_text_set_text_fmt(explorer->path_label, LTD_SYMBOL_EYE_OPEN" %s", path);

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

static void exch_table_item(ltd_obj_t * tb, int16_t i, int16_t j)
{
    const char * tmp;
    tmp = ltd_table_get_cell_value(tb, i, 0);
    ltd_table_set_cell_value(tb, 0, 2, tmp);
    ltd_table_set_cell_value(tb, i, 0, ltd_table_get_cell_value(tb, j, 0));
    ltd_table_set_cell_value(tb, j, 0, ltd_table_get_cell_value(tb, 0, 2));

    tmp = ltd_table_get_cell_value(tb, i, 1);
    ltd_table_set_cell_value(tb, 0, 2, tmp);
    ltd_table_set_cell_value(tb, i, 1, ltd_table_get_cell_value(tb, j, 1));
    ltd_table_set_cell_value(tb, j, 1, ltd_table_get_cell_value(tb, 0, 2));
}

static void file_explorer_sort(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_file_explorer_t * explorer = (ltd_file_explorer_t *)obj;

    uint16_t sum = ltd_table_get_row_count(explorer->file_table);

    if(sum > 1) {
        switch(explorer->sort) {
            case LTD_EXPLORER_SORT_NONE:
                break;
            case LTD_EXPLORER_SORT_KIND:
                sort_by_file_kind(explorer->file_table, 0, (sum - 1));
                break;
            default:
                break;
        }
    }
}

/*Quick sort 3 way*/
static void sort_by_file_kind(ltd_obj_t * tb, int16_t lo, int16_t hi)
{
    if(lo >= hi) return;

    int16_t lt = lo;
    int16_t i = lo + 1;
    int16_t gt = hi;
    const char * v = ltd_table_get_cell_value(tb, lo, 1);
    while(i <= gt) {
        if(strcmp(ltd_table_get_cell_value(tb, i, 1), v) < 0)
            exch_table_item(tb, lt++, i++);
        else if(strcmp(ltd_table_get_cell_value(tb, i, 1), v) > 0)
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
