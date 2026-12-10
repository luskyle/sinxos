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

#include "sinxos/gui/controls/sinxos-dropdown.h"
#include "sinxos/math/math.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/draw/sinxos-draw.h"
#include "sinxos/gui/core/sinxos-group.h"
#include "sinxos/gui/core/sinxos-display.h"
#include "sinxos/gui/core/misc/sinxos-anim.h"
#include "sinxos/gui/controls/sinxos-text-private.h"

#ifdef CONFIG_USE_DROPDOWN

#define MY_CLASS &sinxos_dropdown_class
#define MY_CLASS_LIST &sinxos_dropdownlist_class

#define SINXOS_DROPDOWN_PR_NONE 0xFFFF


static sinxos_obj_t * sinxos_dropdown_list_create(sinxos_obj_t * parent);
static void sinxos_dropdown_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_dropdown_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_dropdown_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);
static void draw_main(sinxos_event_t * e);

static void sinxos_dropdownlist_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_dropdownlist_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * list_obj);
static void sinxos_dropdown_list_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);
static void draw_list(sinxos_event_t * e);

static void draw_box(sinxos_obj_t * dropdown_obj, sinxos_layer_t * layer, uint32_t id, sinxos_state_t state);
static void draw_box_label(sinxos_obj_t * dropdown_obj, sinxos_layer_t * layer, uint32_t id, sinxos_state_t state);
static bool btn_release_handler(sinxos_obj_t * obj);
static bool list_release_handler(sinxos_obj_t * list_obj);
static void list_press_handler(sinxos_obj_t * page);
static uint32_t get_id_on_point(sinxos_obj_t * dropdown_obj, int32_t y);
static void position_to_selected(sinxos_obj_t * obj);
static sinxos_obj_t * get_label(const sinxos_obj_t * obj);

/**********************
 *  STATIC VARIABLES
 **********************/

const sinxos_obj_class_t sinxos_dropdown_class = {
    .constructor_cb = sinxos_dropdown_constructor,
    .destructor_cb = sinxos_dropdown_destructor,
    .event_cb = sinxos_dropdown_event,
    .width_def = CONFIG_DPI,
    .height_def = SINXOS_SIZE_CONTENT,
    .instance_size = sizeof(sinxos_dropdown_t),
    .editable = SINXOS_OBJ_CLASS_EDITABLE_TRUE,
    .group_def = SINXOS_OBJ_CLASS_GROUP_DEF_TRUE,
    .base_class = &sinxos_obj_class,
    .name = "dropdown",
};

const sinxos_obj_class_t sinxos_dropdownlist_class = {
    .constructor_cb = sinxos_dropdownlist_constructor,
    .destructor_cb = sinxos_dropdownlist_destructor,
    .event_cb = sinxos_dropdown_list_event,
    .instance_size = sizeof(sinxos_dropdown_list_t),
    .base_class = &sinxos_obj_class,
    .name = "dropdown-list",
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

sinxos_obj_t * sinxos_dropdown_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_dropdown_class, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void sinxos_dropdown_set_text(sinxos_obj_t * obj, const char * txt)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;
    if(dropdown->text == txt) return;

    dropdown->text = txt;

    sinxos_obj_invalidate(obj);
}

void sinxos_dropdown_set_options(sinxos_obj_t * obj, const char * options)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(options);

    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;

    /*Count the '\n'-s to determine the number of options*/
    dropdown->option_cnt = 0;
    uint32_t i;
    for(i = 0; options[i] != '\0'; i++) {
        if(options[i] == '\n') dropdown->option_cnt++;
    }
    dropdown->option_cnt++;   /*Last option has no `\n`*/
    dropdown->sel_opt_id      = 0;
    dropdown->sel_opt_id_orig = 0;

    /*Allocate space for the new text*/
#if !defined(CONFIG_USE_ARABIC_PERSIAN_CHARS)
    size_t len = strlen(options) + 1;
#else
    size_t len = _sinxos_text_ap_calc_bytes_count(options) + 1;
#endif

    if(dropdown->options != NULL && dropdown->static_txt == 0) {
        free(dropdown->options);
        dropdown->options = NULL;
    }

    dropdown->options = malloc(len);

    assert(dropdown->options);
    if(dropdown->options == NULL) return;

#if !defined(CONFIG_USE_ARABIC_PERSIAN_CHARS)
    strcpy(dropdown->options, options);
#else
    _sinxos_text_ap_proc(options, dropdown->options);
#endif

    /*Now the text is dynamically allocated*/
    dropdown->static_txt = 0;

    sinxos_obj_invalidate(obj);
    if(dropdown->list) sinxos_obj_invalidate(dropdown->list);
}

void sinxos_dropdown_set_options_static(sinxos_obj_t * obj, const char * options)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(options);

    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;

    /*Count the '\n'-s to determine the number of options*/
    dropdown->option_cnt = 0;
    uint32_t i;
    for(i = 0; options[i] != '\0'; i++) {
        if(options[i] == '\n') dropdown->option_cnt++;
    }
    dropdown->option_cnt++;   /*Last option has no `\n`*/
    dropdown->sel_opt_id      = 0;
    dropdown->sel_opt_id_orig = 0;

    if(dropdown->static_txt == 0 && dropdown->options != NULL) {
        free(dropdown->options);
        dropdown->options = NULL;
    }

    dropdown->static_txt = 1;
    dropdown->options = (char *)options;

    sinxos_obj_invalidate(obj);
    if(dropdown->list) sinxos_obj_invalidate(dropdown->list);
}

void sinxos_dropdown_add_option(sinxos_obj_t * obj, const char * option, uint32_t pos)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(option);

    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;

    /*Convert static options to dynamic*/
    if(dropdown->static_txt != 0) {
        char * static_options = dropdown->options;
        dropdown->options = strdup(static_options);
        assert(dropdown->options);
        if(dropdown->options == NULL) return;
        dropdown->static_txt = 0;
    }

    /*Allocate space for the new option*/
    size_t old_len = (dropdown->options == NULL) ? 0 : strlen(dropdown->options);
#if !defined(CONFIG_USE_ARABIC_PERSIAN_CHARS)
    size_t ins_len = strlen(option) + 1;
#else
    size_t ins_len = _sinxos_text_ap_calc_bytes_count(option) + 1;
#endif

    size_t new_len = ins_len + old_len + 2; /*+2 for terminating NULL and possible \n*/
    dropdown->options        = realloc(dropdown->options, new_len + 1);
    assert(dropdown->options);
    if(dropdown->options == NULL) return;

    dropdown->options[old_len] = '\0';

    /*Find the insert character position*/
    uint32_t insert_pos = old_len;
    if(pos != SINXOS_DROPDOWN_POS_LAST) {
        uint32_t opcnt = 0;
        for(insert_pos = 0; dropdown->options[insert_pos] != 0; insert_pos++) {
            if(opcnt == pos)
                break;
            if(dropdown->options[insert_pos] == '\n')
                opcnt++;
        }
    }

    /*Add delimiter to existing options*/
    if((insert_pos > 0) && (pos >= dropdown->option_cnt))
        _sinxos_text_ins(dropdown->options, _sinxos_text_encoded_get_char_id(dropdown->options, insert_pos++), "\n");

    /*Insert the new option, adding \n if necessary*/
    char * ins_buf = malloc(ins_len + 2); /*+ 2 for terminating NULL and possible \n*/
    assert(ins_buf);
    if(ins_buf == NULL) return;
#if !defined(CONFIG_USE_ARABIC_PERSIAN_CHARS)
    strcpy(ins_buf, option);
#else
    _sinxos_text_ap_proc(option, ins_buf);
#endif
    if(pos < dropdown->option_cnt) strcat(ins_buf, "\n");

    _sinxos_text_ins(dropdown->options, _sinxos_text_encoded_get_char_id(dropdown->options, insert_pos), ins_buf);
    free(ins_buf);

    dropdown->option_cnt++;

    sinxos_obj_invalidate(obj);
    if(dropdown->list) sinxos_obj_invalidate(dropdown->list);
}

void sinxos_dropdown_clear_options(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;
    if(dropdown->options == NULL) return;

    if(dropdown->static_txt == 0)
        free(dropdown->options);

    dropdown->options = NULL;
    dropdown->static_txt = 0;
    dropdown->option_cnt = 0;

    sinxos_obj_invalidate(obj);
    if(dropdown->list) sinxos_obj_invalidate(dropdown->list);
}

void sinxos_dropdown_set_selected(sinxos_obj_t * obj, uint32_t sel_opt)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;
    if(dropdown->sel_opt_id == sel_opt) return;

    dropdown->sel_opt_id      = sel_opt < dropdown->option_cnt ? sel_opt : dropdown->option_cnt - 1;
    dropdown->sel_opt_id_orig = dropdown->sel_opt_id;

    if(dropdown->list) {
        position_to_selected(obj);
    }

    sinxos_obj_invalidate(obj);
}

void sinxos_dropdown_set_dir(sinxos_obj_t * obj, sinxos_dir_t dir)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;
    if(dropdown->dir == dir) return;

    dropdown->dir = dir;

    sinxos_obj_invalidate(obj);
}

void sinxos_dropdown_set_symbol(sinxos_obj_t * obj, const void * symbol)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;
    dropdown->symbol = symbol;
    sinxos_obj_invalidate(obj);
}

void sinxos_dropdown_set_selected_highlight(sinxos_obj_t * obj, bool en)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;
    dropdown->selected_highlight = en;
    if(dropdown->list) sinxos_obj_invalidate(dropdown->list);
}

/*=====================
 * Getter functions
 *====================*/

sinxos_obj_t * sinxos_dropdown_get_list(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;

    return dropdown->list;
}

const char * sinxos_dropdown_get_text(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;

    return dropdown->text;
}

const char * sinxos_dropdown_get_options(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;
    return dropdown->options == NULL ? "" : dropdown->options;
}

uint32_t sinxos_dropdown_get_selected(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;

    return dropdown->sel_opt_id;
}

uint32_t sinxos_dropdown_get_option_count(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;

    return dropdown->option_cnt;
}

void sinxos_dropdown_get_selected_str(const sinxos_obj_t * obj, char * buf, uint32_t buf_size)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;

    uint32_t i;
    uint32_t line        = 0;
    size_t txt_len;

    if(dropdown->options)  {
        txt_len     = strlen(dropdown->options);
    }
    else {
        buf[0] = '\0';
        return;
    }

    for(i = 0; i < txt_len && line != dropdown->sel_opt_id_orig; i++) {
        if(dropdown->options[i] == '\n') line++;
    }

    uint32_t c;
    for(c = 0; i < txt_len && dropdown->options[i] != '\n'; c++, i++) {
        if(buf_size && c >= buf_size - 1) {
            SINXOS_LOG_WARN("the buffer was too small");
            break;
        }
        buf[c] = dropdown->options[i];
    }

    buf[c] = '\0';
}

int32_t sinxos_dropdown_get_option_index(sinxos_obj_t * obj, const char * option)
{
    const char * opts = sinxos_dropdown_get_options(obj);
    uint32_t char_i = 0;
    uint32_t opt_i = 0;
    const char * start = opts;
    const size_t option_len = strlen(option); /*avoid recomputing this multiple times in the loop*/

    while(start[0] != '\0') {
        for(char_i = 0; (start[char_i] != '\n') && (start[char_i] != '\0'); char_i++);

        if(option_len == char_i && memcmp(start, option, MIN2(option_len, char_i)) == 0) {
            return opt_i;
        }

        start = &start[char_i];
        if(start[0] == '\n') start++;
        char_i = 0;
        opt_i++;
    }

    return -1;
}

const char * sinxos_dropdown_get_symbol(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;
    return dropdown->symbol;
}

bool sinxos_dropdown_get_selected_highlight(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;
    return dropdown->selected_highlight;
}

sinxos_dir_t sinxos_dropdown_get_dir(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;
    return dropdown->dir;
}

/*=====================
 * Other functions
 *====================*/

void sinxos_dropdown_open(sinxos_obj_t * dropdown_obj)
{
    SINXOS_ASSERT_OBJ(dropdown_obj, MY_CLASS);

    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)dropdown_obj;

    sinxos_obj_add_state(dropdown_obj, SINXOS_STATE_CHECKED);
    sinxos_obj_set_parent(dropdown->list, sinxos_obj_get_screen(dropdown_obj));
    sinxos_obj_move_to_index(dropdown->list, -1);
    sinxos_obj_remove_flag(dropdown->list, SINXOS_OBJ_FLAG_HIDDEN);

    /*To allow styling the list*/
    sinxos_obj_send_event(dropdown_obj, GUI_EVENT_READY, NULL);

    sinxos_obj_t * label = get_label(dropdown_obj);
    sinxos_text_set_text_static(label, dropdown->options);
    sinxos_obj_set_width(dropdown->list, SINXOS_SIZE_CONTENT);

    sinxos_obj_update_layout(label);
    /*Set smaller width to the width of the button*/
    if(sinxos_obj_get_width(dropdown->list) <= sinxos_obj_get_width(dropdown_obj) &&
       (dropdown->dir == SINXOS_DIR_TOP || dropdown->dir == SINXOS_DIR_BOTTOM)) {
        sinxos_obj_set_width(dropdown->list, sinxos_obj_get_width(dropdown_obj));
    }

    int32_t label_h = sinxos_obj_get_height(label);
    int32_t border_width = sinxos_obj_get_style_border_width(dropdown->list, SINXOS_PART_MAIN);
    int32_t top = sinxos_obj_get_style_pad_top(dropdown->list, SINXOS_PART_MAIN) + border_width;
    int32_t bottom = sinxos_obj_get_style_pad_bottom(dropdown->list, SINXOS_PART_MAIN) + border_width;

    int32_t list_fit_h = label_h + top + bottom;
    int32_t list_h = list_fit_h;

    sinxos_dir_t dir = dropdown->dir;
    /*No space on the bottom? See if top is better.*/
    if(dropdown->dir == SINXOS_DIR_BOTTOM) {
        if(dropdown_obj->coords.y2 + list_h > CONFIG_VER_RES) {
            if(dropdown_obj->coords.y1 > CONFIG_VER_RES - dropdown_obj->coords.y2) {
                /*There is more space on the top, so make it drop up*/
                dir = SINXOS_DIR_TOP;
                list_h = dropdown_obj->coords.y1 - 1;
            }
            else {
                list_h = CONFIG_VER_RES - dropdown_obj->coords.y2 - 1 ;
            }
        }
    }
    /*No space on the top? See if bottom is better.*/
    else if(dropdown->dir == SINXOS_DIR_TOP) {
        if(dropdown_obj->coords.y1 - list_h < 0) {
            if(dropdown_obj->coords.y1 < CONFIG_VER_RES - dropdown_obj->coords.y2) {
                /*There is more space on the top, so make it drop up*/
                dir = SINXOS_DIR_BOTTOM;
                list_h = CONFIG_VER_RES - dropdown_obj->coords.y2;
            }
            else {
                list_h = dropdown_obj->coords.y1;
            }
        }
    }

    if(list_h > list_fit_h) list_h = list_fit_h;
    sinxos_obj_set_height(dropdown->list, list_h);

    position_to_selected(dropdown_obj);

    if(dir == SINXOS_DIR_BOTTOM)     sinxos_obj_align_to(dropdown->list, dropdown_obj, SINXOS_ALIGN_OUT_BOTTOM_LEFT, 0, 0);
    else if(dir == SINXOS_DIR_TOP)   sinxos_obj_align_to(dropdown->list, dropdown_obj, SINXOS_ALIGN_OUT_TOP_LEFT, 0, 0);
    else if(dir == SINXOS_DIR_LEFT)  sinxos_obj_align_to(dropdown->list, dropdown_obj, SINXOS_ALIGN_OUT_LEFT_TOP, 0, 0);
    else if(dir == SINXOS_DIR_RIGHT) sinxos_obj_align_to(dropdown->list, dropdown_obj, SINXOS_ALIGN_OUT_RIGHT_TOP, 0, 0);

    sinxos_obj_update_layout(dropdown->list);

    if(dropdown->dir == SINXOS_DIR_LEFT || dropdown->dir == SINXOS_DIR_RIGHT) {
        int32_t y1 = sinxos_obj_get_y(dropdown->list);
        int32_t y2 = sinxos_obj_get_y2(dropdown->list);
        if(y2 >= CONFIG_VER_RES) {
            sinxos_obj_set_y(dropdown->list, y1 - (y2 - CONFIG_VER_RES) - 1);
        }
    }

    sinxos_text_align_t align = sinxos_obj_calculate_style_text_align(label, SINXOS_PART_MAIN, dropdown->options);

    switch(align) {
        default:
        case SINXOS_TEXT_ALIGN_LEFT:
            sinxos_obj_align(label, SINXOS_ALIGN_TOP_LEFT, 0, 0);
            break;
        case SINXOS_TEXT_ALIGN_RIGHT:
            sinxos_obj_align(label, SINXOS_ALIGN_TOP_RIGHT, 0, 0);
            break;
        case SINXOS_TEXT_ALIGN_CENTER:
            sinxos_obj_align(label, SINXOS_ALIGN_TOP_MID, 0, 0);
            break;

    }
}

void sinxos_dropdown_close(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_obj_remove_state(obj, SINXOS_STATE_CHECKED);
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;

    dropdown->pr_opt_id = SINXOS_DROPDOWN_PR_NONE;
    sinxos_obj_add_flag(dropdown->list, SINXOS_OBJ_FLAG_HIDDEN);

    sinxos_obj_send_event(obj, GUI_EVENT_CANCEL, NULL);
}

bool sinxos_dropdown_is_open(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;

    return sinxos_obj_has_flag(dropdown->list, SINXOS_OBJ_FLAG_HIDDEN) ? false : true;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static sinxos_obj_t * sinxos_dropdown_list_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(&sinxos_dropdownlist_class, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

static void sinxos_dropdown_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;

    /*Initialize the allocated 'ext'*/
    dropdown->list          = NULL;
    dropdown->options     = NULL;
    dropdown->symbol         = SINXOS_SYMBOL_DOWN;
    dropdown->text         = NULL;
    dropdown->static_txt = 1;
    dropdown->selected_highlight = 1;
    dropdown->sel_opt_id      = 0;
    dropdown->sel_opt_id_orig = 0;
    dropdown->pr_opt_id = SINXOS_DROPDOWN_PR_NONE;
    dropdown->option_cnt      = 0;
    dropdown->dir = SINXOS_DIR_BOTTOM;

    sinxos_obj_add_flag(obj, SINXOS_OBJ_FLAG_SCROLL_ON_FOCUS);
#if CONFIG_CONTROLS_HAS_DEFAULT_VALUE
    sinxos_dropdown_set_options_static(obj, "Option 1\nOption 2\nOption 3");
#endif

    dropdown->list = sinxos_dropdown_list_create(sinxos_obj_get_screen(obj));
    sinxos_dropdown_list_t * list = (sinxos_dropdown_list_t *)dropdown->list;
    list->dropdown = obj;

    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void sinxos_dropdown_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;

    if(dropdown->list) {
        sinxos_obj_delete(dropdown->list);
        dropdown->list = NULL;
    }

    if(!dropdown->static_txt) {
        free(dropdown->options);
        dropdown->options = NULL;
    }
}

static void sinxos_dropdownlist_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_SCROLL_ON_FOCUS);
    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_CLICK_FOCUSABLE);
    sinxos_obj_add_flag(obj, SINXOS_OBJ_FLAG_IGNORE_LAYOUT);
    sinxos_obj_add_flag(obj, SINXOS_OBJ_FLAG_HIDDEN);

    sinxos_text_create(obj, NULL);

    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void sinxos_dropdownlist_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * list_obj)
{
    sinxos_dropdown_list_t * list = (sinxos_dropdown_list_t *)list_obj;
    sinxos_obj_t * dropdown_obj = list->dropdown;
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)dropdown_obj;
    dropdown->list = NULL;
}

static void sinxos_dropdown_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    bool res;

    /*Call the ancestor's event handler*/
    res = sinxos_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;

    if(code == GUI_EVENT_FOCUSED) {
        sinxos_group_t * g             = sinxos_obj_get_group(obj);
        bool editing               = sinxos_group_get_editing(g);
        sinxos_indev_type_t indev_type = sinxos_indev_get_type(sinxos_indev_active());

        /*Encoders need special handling*/
        if(indev_type == SINXOS_INDEV_TYPE_ENCODER) {
            /*Open the list if editing*/
            if(editing) {
                sinxos_dropdown_open(obj);
            }
            /*Close the list if navigating*/
            else {
                dropdown->sel_opt_id = dropdown->sel_opt_id_orig;
                sinxos_dropdown_close(obj);
            }
        }
    }
    else if(code == GUI_EVENT_DEFOCUSED || code == GUI_EVENT_LEAVE) {
        sinxos_dropdown_close(obj);
    }
    else if(code == GUI_EVENT_RELEASED) {
        res = btn_release_handler(obj);
        if(res != true) return;
    }
    else if(code == GUI_EVENT_STYLE_CHANGED) {
        sinxos_obj_refresh_self_size(obj);
    }
    else if(code == GUI_EVENT_SIZE_CHANGED) {
        sinxos_obj_refresh_self_size(obj);
    }
    else if(code == GUI_EVENT_GET_SELF_SIZE) {
        sinxos_point_t * p = sinxos_event_get_param(e);
        const sinxos_font_t * font = sinxos_obj_get_style_text_font(obj, SINXOS_PART_MAIN);
        p->y = sinxos_font_get_line_height(font);
    }
    else if(code == GUI_EVENT_KEY) {
        uint32_t c = sinxos_event_get_key(e);
        if(c == SINXOS_KEY_RIGHT || c == SINXOS_KEY_DOWN) {
            if(!sinxos_dropdown_is_open(obj)) {
                sinxos_dropdown_open(obj);
            }
            else if(dropdown->sel_opt_id + 1 < dropdown->option_cnt) {
                dropdown->sel_opt_id++;
                position_to_selected(obj);
            }
        }
        else if(c == SINXOS_KEY_LEFT || c == SINXOS_KEY_UP) {

            if(!sinxos_dropdown_is_open(obj)) {
                sinxos_dropdown_open(obj);
            }
            else if(dropdown->sel_opt_id > 0) {
                dropdown->sel_opt_id--;
                position_to_selected(obj);
            }
        }
        else if(c == SINXOS_KEY_ESC) {
            dropdown->sel_opt_id = dropdown->sel_opt_id_orig;
            sinxos_dropdown_close(obj);
        }
        else if(c == SINXOS_KEY_ENTER) {
            /* Handle the ENTER key only if it was send by an other object.
             * Do no process it if ENTER is sent by the dropdown because it's handled in GUI_EVENT_RELEASED */
            sinxos_obj_t * indev_obj = sinxos_indev_get_active_obj();
            if(indev_obj != obj) {
                res = btn_release_handler(obj);
                if(res != true) return;
            }
        }
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        draw_main(e);
    }
}

static void sinxos_dropdown_list_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    bool res;

    /*Call the ancestor's event handler*/
    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    if(code != GUI_EVENT_DRAW_POST) {
        res = sinxos_obj_event_base(MY_CLASS_LIST, e);
        if(res != true) return;
    }
    sinxos_obj_t * list = sinxos_event_get_current_target(e);
    sinxos_obj_t * dropdown_obj = ((sinxos_dropdown_list_t *)list)->dropdown;
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)dropdown_obj;

    if(code == GUI_EVENT_RELEASED) {
        if(sinxos_indev_get_scroll_obj(sinxos_indev_active()) == NULL) {
            list_release_handler(list);
        }
    }
    else if(code == GUI_EVENT_PRESSED) {
        list_press_handler(list);
    }
    else if(code == GUI_EVENT_SCROLL_BEGIN) {
        dropdown->pr_opt_id = SINXOS_DROPDOWN_PR_NONE;
        sinxos_obj_invalidate(list);
    }
    else if(code == GUI_EVENT_DRAW_POST) {
        draw_list(e);
        res = sinxos_obj_event_base(MY_CLASS_LIST, e);
        if(res != true) return;
    }
}

static void draw_main(sinxos_event_t * e)
{
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;
    sinxos_layer_t * layer = sinxos_event_get_layer(e);

    int32_t border_width = sinxos_obj_get_style_border_width(obj, SINXOS_PART_MAIN);
    int32_t left = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN) + border_width;
    int32_t right = sinxos_obj_get_style_pad_right(obj, SINXOS_PART_MAIN) + border_width;
    int32_t top = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_MAIN) + border_width;

    sinxos_draw_label_dsc_t symbol_dsc;
    sinxos_draw_label_dsc_init(&symbol_dsc);
    sinxos_obj_init_draw_label_dsc(obj, SINXOS_PART_INDICATOR, &symbol_dsc);

    /*If no text specified use the selected option*/
    const char * opt_txt;
    char buf[128];
    if(dropdown->text) opt_txt = dropdown->text;
    else {
        sinxos_dropdown_get_selected_str(obj, buf, 128);
        opt_txt = buf;
    }

    bool symbol_to_left = false;
    if(dropdown->dir == SINXOS_DIR_LEFT) symbol_to_left = true;
    if(sinxos_obj_get_style_base_dir(obj, SINXOS_PART_MAIN) == SINXOS_BASE_DIR_RTL) symbol_to_left = true;

    if(dropdown->symbol) {
        sinxos_image_src_t symbol_type = sinxos_image_src_get_type(dropdown->symbol);
        int32_t symbol_w;
        int32_t symbol_h;
        if(symbol_type == SINXOS_IMAGE_SRC_SYMBOL) {
            sinxos_point_t size;
            sinxos_text_get_size(&size, dropdown->symbol, symbol_dsc.font, symbol_dsc.letter_space, symbol_dsc.line_space, SINXOS_COORD_MAX,
                             symbol_dsc.flag);
            symbol_w = size.x;
            symbol_h = size.y;
        }
        else {
            sinxos_image_header_t header;
            bool res = sinxos_image_decoder_get_info(dropdown->symbol, &header);
            if(res == true) {
                symbol_w = header.w;
                symbol_h = header.h;
            }
            else {
                symbol_w = -1;
                symbol_h = -1;
            }
        }

        sinxos_area_t symbol_area;
        if(symbol_to_left) {
            symbol_area.x1 = obj->coords.x1 + left;
            symbol_area.x2 = symbol_area.x1 + symbol_w - 1;
        }
        else {
            symbol_area.x1 = obj->coords.x2 - right - symbol_w;
            symbol_area.x2 = symbol_area.x1 + symbol_w - 1;
        }

        if(symbol_type == SINXOS_IMAGE_SRC_SYMBOL) {
            symbol_area.y1 = obj->coords.y1 + top;
            symbol_area.y2 = symbol_area.y1 + symbol_h - 1;
            symbol_dsc.text = dropdown->symbol;
            sinxos_draw_label(layer, &symbol_dsc, &symbol_area);
        }
        else {
            symbol_area.y1 = obj->coords.y1 + (sinxos_obj_get_height(obj) - symbol_h) / 2;
            symbol_area.y2 = symbol_area.y1 + symbol_h - 1;
            sinxos_draw_image_dsc_t img_dsc;
            sinxos_draw_image_dsc_init(&img_dsc);
            sinxos_obj_init_draw_image_dsc(obj, SINXOS_PART_INDICATOR, &img_dsc);
            sinxos_point_set(&img_dsc.pivot, symbol_w / 2, symbol_h / 2);
            img_dsc.rotation = sinxos_obj_get_style_transform_rotation(obj, SINXOS_PART_INDICATOR);
            img_dsc.src = dropdown->symbol;
            sinxos_draw_image(layer, &img_dsc, &symbol_area);
        }
    }

    sinxos_draw_label_dsc_t label_dsc;
    sinxos_draw_label_dsc_init(&label_dsc);
    sinxos_obj_init_draw_label_dsc(obj, SINXOS_PART_MAIN, &label_dsc);

    sinxos_point_t size;
    sinxos_text_get_size(&size, opt_txt, label_dsc.font, label_dsc.letter_space, label_dsc.line_space, SINXOS_COORD_MAX,
                     label_dsc.flag);

    sinxos_area_t txt_area;
    txt_area.y1 = obj->coords.y1 + top;
    txt_area.y2 = txt_area.y1 + size.y;
    /*Center align the text if no symbol*/
    if(dropdown->symbol == NULL) {
        txt_area.x1 = obj->coords.x1 + (sinxos_obj_get_width(obj) - size.x) / 2;
        txt_area.x2 = txt_area.x1 + size.x;
    }
    else {
        /*Text to the right*/
        if(symbol_to_left) {
            txt_area.x1 = obj->coords.x2 - right - size.x;
            txt_area.x2 = txt_area.x1 + size.x;
        }
        else {
            txt_area.x1 = obj->coords.x1 + left;
            txt_area.x2 = txt_area.x1 + size.x;
        }
    }

    label_dsc.text = opt_txt;
    if(dropdown->text == NULL) {
        label_dsc.text_local = true;
    }

    sinxos_draw_label(layer, &label_dsc, &txt_area);
}

static void draw_list(sinxos_event_t * e)
{
    sinxos_obj_t * list_obj = sinxos_event_get_current_target(e);
    sinxos_dropdown_list_t * list = (sinxos_dropdown_list_t *)list_obj;
    sinxos_obj_t * dropdown_obj = list->dropdown;
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)dropdown_obj;
    sinxos_layer_t * layer = sinxos_event_get_layer(e);

    /* Clip area might be too large too to shadow but
     * the selected option can be drawn on only the background*/
    sinxos_area_t clip_area_core;
    bool has_common;
    has_common = _sinxos_area_intersect(&clip_area_core, &layer->_clip_area, &dropdown->list->coords);
    if(has_common) {
        const sinxos_area_t clip_area_ori = layer->_clip_area;
        layer->_clip_area = clip_area_core;
        if(dropdown->selected_highlight) {
            if(dropdown->pr_opt_id == dropdown->sel_opt_id) {
                draw_box(dropdown_obj, layer, dropdown->pr_opt_id, SINXOS_STATE_CHECKED | SINXOS_STATE_PRESSED);
                draw_box_label(dropdown_obj, layer, dropdown->pr_opt_id, SINXOS_STATE_CHECKED | SINXOS_STATE_PRESSED);
            }
            else {
                draw_box(dropdown_obj, layer, dropdown->pr_opt_id, SINXOS_STATE_PRESSED);
                draw_box_label(dropdown_obj, layer, dropdown->pr_opt_id, SINXOS_STATE_PRESSED);
                draw_box(dropdown_obj, layer, dropdown->sel_opt_id, SINXOS_STATE_CHECKED);
                draw_box_label(dropdown_obj, layer, dropdown->sel_opt_id, SINXOS_STATE_CHECKED);
            }
        }
        else {
            draw_box(dropdown_obj, layer, dropdown->pr_opt_id, SINXOS_STATE_PRESSED);
            draw_box_label(dropdown_obj, layer, dropdown->pr_opt_id, SINXOS_STATE_PRESSED);
        }
        layer->_clip_area = clip_area_ori;
    }
}

static void draw_box(sinxos_obj_t * dropdown_obj, sinxos_layer_t * layer, uint32_t id, sinxos_state_t state)
{
    if(id == SINXOS_DROPDOWN_PR_NONE) return;

    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)dropdown_obj;
    sinxos_obj_t * list_obj = dropdown->list;
    sinxos_state_t state_ori = list_obj->state;

    if(state != list_obj->state) {
        list_obj->state = state;
        list_obj->skip_trans = 1;
    }

    /*Draw a rectangle under the selected item*/
    const sinxos_font_t * font    = sinxos_obj_get_style_text_font(list_obj, SINXOS_PART_SELECTED);
    int32_t line_space = sinxos_obj_get_style_text_line_space(list_obj,  SINXOS_PART_SELECTED);
    int32_t font_h         = sinxos_font_get_line_height(font);

    /*Draw the selected*/
    sinxos_obj_t * label = get_label(dropdown_obj);
    sinxos_area_t rect_area;
    rect_area.y1 = label->coords.y1;
    rect_area.y1 += id * (font_h + line_space);
    rect_area.y1 -= line_space / 2;

    rect_area.y2 = rect_area.y1 + font_h + line_space - 1;
    rect_area.x1 = dropdown->list->coords.x1;
    rect_area.x2 = dropdown->list->coords.x2;

    sinxos_draw_rect_dsc_t sel_rect;
    sinxos_draw_rect_dsc_init(&sel_rect);
    sinxos_obj_init_draw_rect_dsc(list_obj,  SINXOS_PART_SELECTED, &sel_rect);
    sinxos_draw_rect(layer, &sel_rect, &rect_area);

    list_obj->state = state_ori;
    list_obj->skip_trans = 0;
}

static void draw_box_label(sinxos_obj_t * dropdown_obj, sinxos_layer_t * layer, uint32_t id, sinxos_state_t state)
{
    if(id == SINXOS_DROPDOWN_PR_NONE) return;

    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)dropdown_obj;
    sinxos_obj_t * list_obj = dropdown->list;
    sinxos_state_t state_orig = list_obj->state;

    if(state != list_obj->state) {
        list_obj->state = state;
        list_obj->skip_trans = 1;
    }

    sinxos_draw_label_dsc_t label_dsc;
    sinxos_draw_label_dsc_init(&label_dsc);
    sinxos_obj_init_draw_label_dsc(list_obj, SINXOS_PART_SELECTED, &label_dsc);

    label_dsc.line_space = sinxos_obj_get_style_text_line_space(list_obj,
                                                            SINXOS_PART_SELECTED);  /*Line space should come from the list*/

    sinxos_obj_t * label = get_label(dropdown_obj);
    if(label == NULL) return;

    int32_t font_h        = sinxos_font_get_line_height(label_dsc.font);

    sinxos_area_t area_sel;
    area_sel.y1 = label->coords.y1;
    area_sel.y1 += id * (font_h + label_dsc.line_space);
    area_sel.y1 -= label_dsc.line_space / 2;

    area_sel.y2 = area_sel.y1 + font_h + label_dsc.line_space - 1;
    area_sel.x1 = list_obj->coords.x1;
    area_sel.x2 = list_obj->coords.x2;
    sinxos_area_t mask_sel;
    bool area_ok;
    area_ok = _sinxos_area_intersect(&mask_sel, &layer->_clip_area, &area_sel);
    if(area_ok) {
        const sinxos_area_t clip_area_ori = layer->_clip_area;
        layer->_clip_area = mask_sel;
        label_dsc.text = sinxos_text_get_text(label);
        sinxos_draw_label(layer, &label_dsc, &label->coords);
        layer->_clip_area = clip_area_ori;
    }
    list_obj->state = state_orig;
    list_obj->skip_trans = 0;
}

static bool btn_release_handler(sinxos_obj_t * obj)
{
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;
    sinxos_indev_t * indev = sinxos_indev_active();
    if(sinxos_indev_get_scroll_obj(indev) == NULL) {
        if(sinxos_dropdown_is_open(obj)) {
            sinxos_dropdown_close(obj);
            if(dropdown->sel_opt_id_orig != dropdown->sel_opt_id) {
                dropdown->sel_opt_id_orig = dropdown->sel_opt_id;
                bool res;
                uint32_t id  = dropdown->sel_opt_id; /*Just to use uint32_t in event data*/
                res = sinxos_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, &id);
                if(res != true) return res;
                sinxos_obj_invalidate(obj);
            }
            sinxos_indev_type_t indev_type = sinxos_indev_get_type(indev);
            if(indev_type == SINXOS_INDEV_TYPE_ENCODER) {
                sinxos_group_set_editing(sinxos_obj_get_group(obj), false);
            }
        }
        else {
            sinxos_dropdown_open(obj);
        }
    }
    else {
        dropdown->sel_opt_id = dropdown->sel_opt_id_orig;
        sinxos_obj_invalidate(obj);
    }
    return true;
}

/**
 * Called when a drop down list is released to open it or set new option
 * @param list pointer to the drop down list's list
 * @return false if the list is not being deleted in the user callback. Else true
 */
static bool list_release_handler(sinxos_obj_t * list_obj)
{
    sinxos_dropdown_list_t * list = (sinxos_dropdown_list_t *) list_obj;
    sinxos_obj_t * dropdown_obj = list->dropdown;
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)dropdown_obj;

    sinxos_indev_t * indev = sinxos_indev_active();
    /*Leave edit mode once a new item is selected*/
    if(sinxos_indev_get_type(indev) == SINXOS_INDEV_TYPE_ENCODER) {
        dropdown->sel_opt_id_orig = dropdown->sel_opt_id;
        sinxos_group_t * g      = sinxos_obj_get_group(dropdown_obj);
        if(sinxos_group_get_editing(g)) {
            sinxos_group_set_editing(g, false);
        }
    }

    /*Search the clicked option (For KEYPAD and ENCODER the new value should be already set)*/
    if(sinxos_indev_get_type(indev) == SINXOS_INDEV_TYPE_POINTER || sinxos_indev_get_type(indev) == SINXOS_INDEV_TYPE_BUTTON) {
        sinxos_point_t p;
        sinxos_indev_get_point(indev, &p);
        dropdown->sel_opt_id     = get_id_on_point(dropdown_obj, p.y);
        dropdown->sel_opt_id_orig = dropdown->sel_opt_id;
    }

    sinxos_dropdown_close(dropdown_obj);

    /*Invalidate to refresh the text*/
    if(dropdown->text == NULL) sinxos_obj_invalidate(dropdown_obj);

    uint32_t id  = dropdown->sel_opt_id; /*Just to use uint32_t in event data*/
    bool res = sinxos_obj_send_event(dropdown_obj, GUI_EVENT_VALUE_CHANGED, &id);
    if(res != true) return res;

    return true;
}

static void list_press_handler(sinxos_obj_t * list_obj)
{
    sinxos_dropdown_list_t * list = (sinxos_dropdown_list_t *) list_obj;
    sinxos_obj_t * dropdown_obj = list->dropdown;
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)dropdown_obj;

    sinxos_indev_t * indev = sinxos_indev_active();
    if(indev && (sinxos_indev_get_type(indev) == SINXOS_INDEV_TYPE_POINTER || sinxos_indev_get_type(indev) == SINXOS_INDEV_TYPE_BUTTON)) {
        sinxos_point_t p;
        sinxos_indev_get_point(indev, &p);
        dropdown->pr_opt_id = get_id_on_point(dropdown_obj, p.y);
        sinxos_obj_invalidate(list_obj);
    }
}

static uint32_t get_id_on_point(sinxos_obj_t * dropdown_obj, int32_t y)
{
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)dropdown_obj;
    sinxos_obj_t * label = get_label(dropdown_obj);
    if(label == NULL) return 0;
    y -= label->coords.y1;

    const sinxos_font_t * font         = sinxos_obj_get_style_text_font(label, SINXOS_PART_MAIN);
    int32_t font_h              = sinxos_font_get_line_height(font);
    int32_t line_space = sinxos_obj_get_style_text_line_space(label, SINXOS_PART_MAIN);

    y += line_space / 2;
    int32_t h = font_h + line_space;

    uint32_t opt = y / h;

    if(opt >= dropdown->option_cnt) opt = dropdown->option_cnt - 1;
    return opt;
}

/**
 * Set the position of list when it is closed to show the selected item
 * @param ddlist pointer to a drop down list
 */
static void position_to_selected(sinxos_obj_t * dropdown_obj)
{
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)dropdown_obj;

    sinxos_obj_t * label = get_label(dropdown_obj);
    if(label == NULL) return;

    if(sinxos_obj_get_height(label) <= sinxos_obj_get_content_height(dropdown_obj)) return;

    const sinxos_font_t * font         = sinxos_obj_get_style_text_font(label, SINXOS_PART_MAIN);
    int32_t font_h              = sinxos_font_get_line_height(font);
    int32_t line_space = sinxos_obj_get_style_text_line_space(label, SINXOS_PART_MAIN);
    int32_t unit_h = font_h + line_space;
    int32_t line_y1 = dropdown->sel_opt_id * unit_h;

    /*Scroll to the selected option*/
    sinxos_obj_scroll_to_y(dropdown->list, line_y1, SINXOS_ANIM_OFF);
    sinxos_obj_invalidate(dropdown->list);
}

static sinxos_obj_t * get_label(const sinxos_obj_t * obj)
{
    sinxos_dropdown_t * dropdown = (sinxos_dropdown_t *)obj;
    if(dropdown->list == NULL) return NULL;

    return sinxos_obj_get_child(dropdown->list, 0);
}

#endif
