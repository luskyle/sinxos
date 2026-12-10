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

#include "sinxos/gui/controls/ltd-dropdown.h"
#include "sinxos/math/math.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/draw/ltd-draw.h"
#include "sinxos/gui/core/ltd-group.h"
#include "sinxos/gui/core/ltd-display.h"
#include "sinxos/gui/core/misc/ltd-anim.h"
#include "sinxos/gui/controls/ltd-text-private.h"

#ifdef CONFIG_USE_DROPDOWN

#define MY_CLASS &ltd_dropdown_class
#define MY_CLASS_LIST &ltd_dropdownlist_class

#define LTD_DROPDOWN_PR_NONE 0xFFFF


static ltd_obj_t * ltd_dropdown_list_create(ltd_obj_t * parent);
static void ltd_dropdown_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_dropdown_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_dropdown_event(const ltd_obj_class_t * class_p, ltd_event_t * e);
static void draw_main(ltd_event_t * e);

static void ltd_dropdownlist_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_dropdownlist_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * list_obj);
static void ltd_dropdown_list_event(const ltd_obj_class_t * class_p, ltd_event_t * e);
static void draw_list(ltd_event_t * e);

static void draw_box(ltd_obj_t * dropdown_obj, ltd_layer_t * layer, uint32_t id, ltd_state_t state);
static void draw_box_label(ltd_obj_t * dropdown_obj, ltd_layer_t * layer, uint32_t id, ltd_state_t state);
static bool btn_release_handler(ltd_obj_t * obj);
static bool list_release_handler(ltd_obj_t * list_obj);
static void list_press_handler(ltd_obj_t * page);
static uint32_t get_id_on_point(ltd_obj_t * dropdown_obj, int32_t y);
static void position_to_selected(ltd_obj_t * obj);
static ltd_obj_t * get_label(const ltd_obj_t * obj);

/**********************
 *  STATIC VARIABLES
 **********************/

const ltd_obj_class_t ltd_dropdown_class = {
    .constructor_cb = ltd_dropdown_constructor,
    .destructor_cb = ltd_dropdown_destructor,
    .event_cb = ltd_dropdown_event,
    .width_def = CONFIG_DPI,
    .height_def = LTD_SIZE_CONTENT,
    .instance_size = sizeof(ltd_dropdown_t),
    .editable = LTD_OBJ_CLASS_EDITABLE_TRUE,
    .group_def = LTD_OBJ_CLASS_GROUP_DEF_TRUE,
    .base_class = &ltd_obj_class,
    .name = "dropdown",
};

const ltd_obj_class_t ltd_dropdownlist_class = {
    .constructor_cb = ltd_dropdownlist_constructor,
    .destructor_cb = ltd_dropdownlist_destructor,
    .event_cb = ltd_dropdown_list_event,
    .instance_size = sizeof(ltd_dropdown_list_t),
    .base_class = &ltd_obj_class,
    .name = "dropdown-list",
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

ltd_obj_t * ltd_dropdown_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_dropdown_class, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void ltd_dropdown_set_text(ltd_obj_t * obj, const char * txt)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;
    if(dropdown->text == txt) return;

    dropdown->text = txt;

    ltd_obj_invalidate(obj);
}

void ltd_dropdown_set_options(ltd_obj_t * obj, const char * options)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(options);

    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;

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
    size_t len = _ltd_text_ap_calc_bytes_count(options) + 1;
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
    _ltd_text_ap_proc(options, dropdown->options);
#endif

    /*Now the text is dynamically allocated*/
    dropdown->static_txt = 0;

    ltd_obj_invalidate(obj);
    if(dropdown->list) ltd_obj_invalidate(dropdown->list);
}

void ltd_dropdown_set_options_static(ltd_obj_t * obj, const char * options)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(options);

    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;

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

    ltd_obj_invalidate(obj);
    if(dropdown->list) ltd_obj_invalidate(dropdown->list);
}

void ltd_dropdown_add_option(ltd_obj_t * obj, const char * option, uint32_t pos)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    assert(option);

    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;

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
    size_t ins_len = _ltd_text_ap_calc_bytes_count(option) + 1;
#endif

    size_t new_len = ins_len + old_len + 2; /*+2 for terminating NULL and possible \n*/
    dropdown->options        = realloc(dropdown->options, new_len + 1);
    assert(dropdown->options);
    if(dropdown->options == NULL) return;

    dropdown->options[old_len] = '\0';

    /*Find the insert character position*/
    uint32_t insert_pos = old_len;
    if(pos != LTD_DROPDOWN_POS_LAST) {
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
        _ltd_text_ins(dropdown->options, _ltd_text_encoded_get_char_id(dropdown->options, insert_pos++), "\n");

    /*Insert the new option, adding \n if necessary*/
    char * ins_buf = malloc(ins_len + 2); /*+ 2 for terminating NULL and possible \n*/
    assert(ins_buf);
    if(ins_buf == NULL) return;
#if !defined(CONFIG_USE_ARABIC_PERSIAN_CHARS)
    strcpy(ins_buf, option);
#else
    _ltd_text_ap_proc(option, ins_buf);
#endif
    if(pos < dropdown->option_cnt) strcat(ins_buf, "\n");

    _ltd_text_ins(dropdown->options, _ltd_text_encoded_get_char_id(dropdown->options, insert_pos), ins_buf);
    free(ins_buf);

    dropdown->option_cnt++;

    ltd_obj_invalidate(obj);
    if(dropdown->list) ltd_obj_invalidate(dropdown->list);
}

void ltd_dropdown_clear_options(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;
    if(dropdown->options == NULL) return;

    if(dropdown->static_txt == 0)
        free(dropdown->options);

    dropdown->options = NULL;
    dropdown->static_txt = 0;
    dropdown->option_cnt = 0;

    ltd_obj_invalidate(obj);
    if(dropdown->list) ltd_obj_invalidate(dropdown->list);
}

void ltd_dropdown_set_selected(ltd_obj_t * obj, uint32_t sel_opt)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;
    if(dropdown->sel_opt_id == sel_opt) return;

    dropdown->sel_opt_id      = sel_opt < dropdown->option_cnt ? sel_opt : dropdown->option_cnt - 1;
    dropdown->sel_opt_id_orig = dropdown->sel_opt_id;

    if(dropdown->list) {
        position_to_selected(obj);
    }

    ltd_obj_invalidate(obj);
}

void ltd_dropdown_set_dir(ltd_obj_t * obj, ltd_dir_t dir)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;
    if(dropdown->dir == dir) return;

    dropdown->dir = dir;

    ltd_obj_invalidate(obj);
}

void ltd_dropdown_set_symbol(ltd_obj_t * obj, const void * symbol)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;
    dropdown->symbol = symbol;
    ltd_obj_invalidate(obj);
}

void ltd_dropdown_set_selected_highlight(ltd_obj_t * obj, bool en)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;
    dropdown->selected_highlight = en;
    if(dropdown->list) ltd_obj_invalidate(dropdown->list);
}

/*=====================
 * Getter functions
 *====================*/

ltd_obj_t * ltd_dropdown_get_list(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;

    return dropdown->list;
}

const char * ltd_dropdown_get_text(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;

    return dropdown->text;
}

const char * ltd_dropdown_get_options(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;
    return dropdown->options == NULL ? "" : dropdown->options;
}

uint32_t ltd_dropdown_get_selected(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;

    return dropdown->sel_opt_id;
}

uint32_t ltd_dropdown_get_option_count(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;

    return dropdown->option_cnt;
}

void ltd_dropdown_get_selected_str(const ltd_obj_t * obj, char * buf, uint32_t buf_size)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;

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
            LTD_LOG_WARN("the buffer was too small");
            break;
        }
        buf[c] = dropdown->options[i];
    }

    buf[c] = '\0';
}

int32_t ltd_dropdown_get_option_index(ltd_obj_t * obj, const char * option)
{
    const char * opts = ltd_dropdown_get_options(obj);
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

const char * ltd_dropdown_get_symbol(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;
    return dropdown->symbol;
}

bool ltd_dropdown_get_selected_highlight(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;
    return dropdown->selected_highlight;
}

ltd_dir_t ltd_dropdown_get_dir(const ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;
    return dropdown->dir;
}

/*=====================
 * Other functions
 *====================*/

void ltd_dropdown_open(ltd_obj_t * dropdown_obj)
{
    LTD_ASSERT_OBJ(dropdown_obj, MY_CLASS);

    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)dropdown_obj;

    ltd_obj_add_state(dropdown_obj, LTD_STATE_CHECKED);
    ltd_obj_set_parent(dropdown->list, ltd_obj_get_screen(dropdown_obj));
    ltd_obj_move_to_index(dropdown->list, -1);
    ltd_obj_remove_flag(dropdown->list, LTD_OBJ_FLAG_HIDDEN);

    /*To allow styling the list*/
    ltd_obj_send_event(dropdown_obj, GUI_EVENT_READY, NULL);

    ltd_obj_t * label = get_label(dropdown_obj);
    ltd_text_set_text_static(label, dropdown->options);
    ltd_obj_set_width(dropdown->list, LTD_SIZE_CONTENT);

    ltd_obj_update_layout(label);
    /*Set smaller width to the width of the button*/
    if(ltd_obj_get_width(dropdown->list) <= ltd_obj_get_width(dropdown_obj) &&
       (dropdown->dir == LTD_DIR_TOP || dropdown->dir == LTD_DIR_BOTTOM)) {
        ltd_obj_set_width(dropdown->list, ltd_obj_get_width(dropdown_obj));
    }

    int32_t label_h = ltd_obj_get_height(label);
    int32_t border_width = ltd_obj_get_style_border_width(dropdown->list, LTD_PART_MAIN);
    int32_t top = ltd_obj_get_style_pad_top(dropdown->list, LTD_PART_MAIN) + border_width;
    int32_t bottom = ltd_obj_get_style_pad_bottom(dropdown->list, LTD_PART_MAIN) + border_width;

    int32_t list_fit_h = label_h + top + bottom;
    int32_t list_h = list_fit_h;

    ltd_dir_t dir = dropdown->dir;
    /*No space on the bottom? See if top is better.*/
    if(dropdown->dir == LTD_DIR_BOTTOM) {
        if(dropdown_obj->coords.y2 + list_h > CONFIG_VER_RES) {
            if(dropdown_obj->coords.y1 > CONFIG_VER_RES - dropdown_obj->coords.y2) {
                /*There is more space on the top, so make it drop up*/
                dir = LTD_DIR_TOP;
                list_h = dropdown_obj->coords.y1 - 1;
            }
            else {
                list_h = CONFIG_VER_RES - dropdown_obj->coords.y2 - 1 ;
            }
        }
    }
    /*No space on the top? See if bottom is better.*/
    else if(dropdown->dir == LTD_DIR_TOP) {
        if(dropdown_obj->coords.y1 - list_h < 0) {
            if(dropdown_obj->coords.y1 < CONFIG_VER_RES - dropdown_obj->coords.y2) {
                /*There is more space on the top, so make it drop up*/
                dir = LTD_DIR_BOTTOM;
                list_h = CONFIG_VER_RES - dropdown_obj->coords.y2;
            }
            else {
                list_h = dropdown_obj->coords.y1;
            }
        }
    }

    if(list_h > list_fit_h) list_h = list_fit_h;
    ltd_obj_set_height(dropdown->list, list_h);

    position_to_selected(dropdown_obj);

    if(dir == LTD_DIR_BOTTOM)     ltd_obj_align_to(dropdown->list, dropdown_obj, LTD_ALIGN_OUT_BOTTOM_LEFT, 0, 0);
    else if(dir == LTD_DIR_TOP)   ltd_obj_align_to(dropdown->list, dropdown_obj, LTD_ALIGN_OUT_TOP_LEFT, 0, 0);
    else if(dir == LTD_DIR_LEFT)  ltd_obj_align_to(dropdown->list, dropdown_obj, LTD_ALIGN_OUT_LEFT_TOP, 0, 0);
    else if(dir == LTD_DIR_RIGHT) ltd_obj_align_to(dropdown->list, dropdown_obj, LTD_ALIGN_OUT_RIGHT_TOP, 0, 0);

    ltd_obj_update_layout(dropdown->list);

    if(dropdown->dir == LTD_DIR_LEFT || dropdown->dir == LTD_DIR_RIGHT) {
        int32_t y1 = ltd_obj_get_y(dropdown->list);
        int32_t y2 = ltd_obj_get_y2(dropdown->list);
        if(y2 >= CONFIG_VER_RES) {
            ltd_obj_set_y(dropdown->list, y1 - (y2 - CONFIG_VER_RES) - 1);
        }
    }

    ltd_text_align_t align = ltd_obj_calculate_style_text_align(label, LTD_PART_MAIN, dropdown->options);

    switch(align) {
        default:
        case LTD_TEXT_ALIGN_LEFT:
            ltd_obj_align(label, LTD_ALIGN_TOP_LEFT, 0, 0);
            break;
        case LTD_TEXT_ALIGN_RIGHT:
            ltd_obj_align(label, LTD_ALIGN_TOP_RIGHT, 0, 0);
            break;
        case LTD_TEXT_ALIGN_CENTER:
            ltd_obj_align(label, LTD_ALIGN_TOP_MID, 0, 0);
            break;

    }
}

void ltd_dropdown_close(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_obj_remove_state(obj, LTD_STATE_CHECKED);
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;

    dropdown->pr_opt_id = LTD_DROPDOWN_PR_NONE;
    ltd_obj_add_flag(dropdown->list, LTD_OBJ_FLAG_HIDDEN);

    ltd_obj_send_event(obj, GUI_EVENT_CANCEL, NULL);
}

bool ltd_dropdown_is_open(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;

    return ltd_obj_has_flag(dropdown->list, LTD_OBJ_FLAG_HIDDEN) ? false : true;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static ltd_obj_t * ltd_dropdown_list_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(&ltd_dropdownlist_class, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

static void ltd_dropdown_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;

    /*Initialize the allocated 'ext'*/
    dropdown->list          = NULL;
    dropdown->options     = NULL;
    dropdown->symbol         = LTD_SYMBOL_DOWN;
    dropdown->text         = NULL;
    dropdown->static_txt = 1;
    dropdown->selected_highlight = 1;
    dropdown->sel_opt_id      = 0;
    dropdown->sel_opt_id_orig = 0;
    dropdown->pr_opt_id = LTD_DROPDOWN_PR_NONE;
    dropdown->option_cnt      = 0;
    dropdown->dir = LTD_DIR_BOTTOM;

    ltd_obj_add_flag(obj, LTD_OBJ_FLAG_SCROLL_ON_FOCUS);
#if CONFIG_CONTROLS_HAS_DEFAULT_VALUE
    ltd_dropdown_set_options_static(obj, "Option 1\nOption 2\nOption 3");
#endif

    dropdown->list = ltd_dropdown_list_create(ltd_obj_get_screen(obj));
    ltd_dropdown_list_t * list = (ltd_dropdown_list_t *)dropdown->list;
    list->dropdown = obj;

    LTD_TRACE_OBJ_CREATE("finished");
}

static void ltd_dropdown_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;

    if(dropdown->list) {
        ltd_obj_delete(dropdown->list);
        dropdown->list = NULL;
    }

    if(!dropdown->static_txt) {
        free(dropdown->options);
        dropdown->options = NULL;
    }
}

static void ltd_dropdownlist_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_SCROLL_ON_FOCUS);
    ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_CLICK_FOCUSABLE);
    ltd_obj_add_flag(obj, LTD_OBJ_FLAG_IGNORE_LAYOUT);
    ltd_obj_add_flag(obj, LTD_OBJ_FLAG_HIDDEN);

    ltd_text_create(obj, NULL);

    LTD_TRACE_OBJ_CREATE("finished");
}

static void ltd_dropdownlist_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * list_obj)
{
    ltd_dropdown_list_t * list = (ltd_dropdown_list_t *)list_obj;
    ltd_obj_t * dropdown_obj = list->dropdown;
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)dropdown_obj;
    dropdown->list = NULL;
}

static void ltd_dropdown_event(const ltd_obj_class_t * class_p, ltd_event_t * e)
{
    bool res;

    /*Call the ancestor's event handler*/
    res = ltd_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;

    if(code == GUI_EVENT_FOCUSED) {
        ltd_group_t * g             = ltd_obj_get_group(obj);
        bool editing               = ltd_group_get_editing(g);
        ltd_indev_type_t indev_type = ltd_indev_get_type(ltd_indev_active());

        /*Encoders need special handling*/
        if(indev_type == LTD_INDEV_TYPE_ENCODER) {
            /*Open the list if editing*/
            if(editing) {
                ltd_dropdown_open(obj);
            }
            /*Close the list if navigating*/
            else {
                dropdown->sel_opt_id = dropdown->sel_opt_id_orig;
                ltd_dropdown_close(obj);
            }
        }
    }
    else if(code == GUI_EVENT_DEFOCUSED || code == GUI_EVENT_LEAVE) {
        ltd_dropdown_close(obj);
    }
    else if(code == GUI_EVENT_RELEASED) {
        res = btn_release_handler(obj);
        if(res != true) return;
    }
    else if(code == GUI_EVENT_STYLE_CHANGED) {
        ltd_obj_refresh_self_size(obj);
    }
    else if(code == GUI_EVENT_SIZE_CHANGED) {
        ltd_obj_refresh_self_size(obj);
    }
    else if(code == GUI_EVENT_GET_SELF_SIZE) {
        ltd_point_t * p = ltd_event_get_param(e);
        const ltd_font_t * font = ltd_obj_get_style_text_font(obj, LTD_PART_MAIN);
        p->y = ltd_font_get_line_height(font);
    }
    else if(code == GUI_EVENT_KEY) {
        uint32_t c = ltd_event_get_key(e);
        if(c == LTD_KEY_RIGHT || c == LTD_KEY_DOWN) {
            if(!ltd_dropdown_is_open(obj)) {
                ltd_dropdown_open(obj);
            }
            else if(dropdown->sel_opt_id + 1 < dropdown->option_cnt) {
                dropdown->sel_opt_id++;
                position_to_selected(obj);
            }
        }
        else if(c == LTD_KEY_LEFT || c == LTD_KEY_UP) {

            if(!ltd_dropdown_is_open(obj)) {
                ltd_dropdown_open(obj);
            }
            else if(dropdown->sel_opt_id > 0) {
                dropdown->sel_opt_id--;
                position_to_selected(obj);
            }
        }
        else if(c == LTD_KEY_ESC) {
            dropdown->sel_opt_id = dropdown->sel_opt_id_orig;
            ltd_dropdown_close(obj);
        }
        else if(c == LTD_KEY_ENTER) {
            /* Handle the ENTER key only if it was send by an other object.
             * Do no process it if ENTER is sent by the dropdown because it's handled in GUI_EVENT_RELEASED */
            ltd_obj_t * indev_obj = ltd_indev_get_active_obj();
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

static void ltd_dropdown_list_event(const ltd_obj_class_t * class_p, ltd_event_t * e)
{
    bool res;

    /*Call the ancestor's event handler*/
    ltd_gui_event_code_t code = ltd_event_get_code(e);
    if(code != GUI_EVENT_DRAW_POST) {
        res = ltd_obj_event_base(MY_CLASS_LIST, e);
        if(res != true) return;
    }
    ltd_obj_t * list = ltd_event_get_current_target(e);
    ltd_obj_t * dropdown_obj = ((ltd_dropdown_list_t *)list)->dropdown;
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)dropdown_obj;

    if(code == GUI_EVENT_RELEASED) {
        if(ltd_indev_get_scroll_obj(ltd_indev_active()) == NULL) {
            list_release_handler(list);
        }
    }
    else if(code == GUI_EVENT_PRESSED) {
        list_press_handler(list);
    }
    else if(code == GUI_EVENT_SCROLL_BEGIN) {
        dropdown->pr_opt_id = LTD_DROPDOWN_PR_NONE;
        ltd_obj_invalidate(list);
    }
    else if(code == GUI_EVENT_DRAW_POST) {
        draw_list(e);
        res = ltd_obj_event_base(MY_CLASS_LIST, e);
        if(res != true) return;
    }
}

static void draw_main(ltd_event_t * e)
{
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;
    ltd_layer_t * layer = ltd_event_get_layer(e);

    int32_t border_width = ltd_obj_get_style_border_width(obj, LTD_PART_MAIN);
    int32_t left = ltd_obj_get_style_pad_left(obj, LTD_PART_MAIN) + border_width;
    int32_t right = ltd_obj_get_style_pad_right(obj, LTD_PART_MAIN) + border_width;
    int32_t top = ltd_obj_get_style_pad_top(obj, LTD_PART_MAIN) + border_width;

    ltd_draw_label_dsc_t symbol_dsc;
    ltd_draw_label_dsc_init(&symbol_dsc);
    ltd_obj_init_draw_label_dsc(obj, LTD_PART_INDICATOR, &symbol_dsc);

    /*If no text specified use the selected option*/
    const char * opt_txt;
    char buf[128];
    if(dropdown->text) opt_txt = dropdown->text;
    else {
        ltd_dropdown_get_selected_str(obj, buf, 128);
        opt_txt = buf;
    }

    bool symbol_to_left = false;
    if(dropdown->dir == LTD_DIR_LEFT) symbol_to_left = true;
    if(ltd_obj_get_style_base_dir(obj, LTD_PART_MAIN) == LTD_BASE_DIR_RTL) symbol_to_left = true;

    if(dropdown->symbol) {
        ltd_image_src_t symbol_type = ltd_image_src_get_type(dropdown->symbol);
        int32_t symbol_w;
        int32_t symbol_h;
        if(symbol_type == LTD_IMAGE_SRC_SYMBOL) {
            ltd_point_t size;
            ltd_text_get_size(&size, dropdown->symbol, symbol_dsc.font, symbol_dsc.letter_space, symbol_dsc.line_space, LTD_COORD_MAX,
                             symbol_dsc.flag);
            symbol_w = size.x;
            symbol_h = size.y;
        }
        else {
            ltd_image_header_t header;
            bool res = ltd_image_decoder_get_info(dropdown->symbol, &header);
            if(res == true) {
                symbol_w = header.w;
                symbol_h = header.h;
            }
            else {
                symbol_w = -1;
                symbol_h = -1;
            }
        }

        ltd_area_t symbol_area;
        if(symbol_to_left) {
            symbol_area.x1 = obj->coords.x1 + left;
            symbol_area.x2 = symbol_area.x1 + symbol_w - 1;
        }
        else {
            symbol_area.x1 = obj->coords.x2 - right - symbol_w;
            symbol_area.x2 = symbol_area.x1 + symbol_w - 1;
        }

        if(symbol_type == LTD_IMAGE_SRC_SYMBOL) {
            symbol_area.y1 = obj->coords.y1 + top;
            symbol_area.y2 = symbol_area.y1 + symbol_h - 1;
            symbol_dsc.text = dropdown->symbol;
            ltd_draw_label(layer, &symbol_dsc, &symbol_area);
        }
        else {
            symbol_area.y1 = obj->coords.y1 + (ltd_obj_get_height(obj) - symbol_h) / 2;
            symbol_area.y2 = symbol_area.y1 + symbol_h - 1;
            ltd_draw_image_dsc_t img_dsc;
            ltd_draw_image_dsc_init(&img_dsc);
            ltd_obj_init_draw_image_dsc(obj, LTD_PART_INDICATOR, &img_dsc);
            ltd_point_set(&img_dsc.pivot, symbol_w / 2, symbol_h / 2);
            img_dsc.rotation = ltd_obj_get_style_transform_rotation(obj, LTD_PART_INDICATOR);
            img_dsc.src = dropdown->symbol;
            ltd_draw_image(layer, &img_dsc, &symbol_area);
        }
    }

    ltd_draw_label_dsc_t label_dsc;
    ltd_draw_label_dsc_init(&label_dsc);
    ltd_obj_init_draw_label_dsc(obj, LTD_PART_MAIN, &label_dsc);

    ltd_point_t size;
    ltd_text_get_size(&size, opt_txt, label_dsc.font, label_dsc.letter_space, label_dsc.line_space, LTD_COORD_MAX,
                     label_dsc.flag);

    ltd_area_t txt_area;
    txt_area.y1 = obj->coords.y1 + top;
    txt_area.y2 = txt_area.y1 + size.y;
    /*Center align the text if no symbol*/
    if(dropdown->symbol == NULL) {
        txt_area.x1 = obj->coords.x1 + (ltd_obj_get_width(obj) - size.x) / 2;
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

    ltd_draw_label(layer, &label_dsc, &txt_area);
}

static void draw_list(ltd_event_t * e)
{
    ltd_obj_t * list_obj = ltd_event_get_current_target(e);
    ltd_dropdown_list_t * list = (ltd_dropdown_list_t *)list_obj;
    ltd_obj_t * dropdown_obj = list->dropdown;
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)dropdown_obj;
    ltd_layer_t * layer = ltd_event_get_layer(e);

    /* Clip area might be too large too to shadow but
     * the selected option can be drawn on only the background*/
    ltd_area_t clip_area_core;
    bool has_common;
    has_common = _ltd_area_intersect(&clip_area_core, &layer->_clip_area, &dropdown->list->coords);
    if(has_common) {
        const ltd_area_t clip_area_ori = layer->_clip_area;
        layer->_clip_area = clip_area_core;
        if(dropdown->selected_highlight) {
            if(dropdown->pr_opt_id == dropdown->sel_opt_id) {
                draw_box(dropdown_obj, layer, dropdown->pr_opt_id, LTD_STATE_CHECKED | LTD_STATE_PRESSED);
                draw_box_label(dropdown_obj, layer, dropdown->pr_opt_id, LTD_STATE_CHECKED | LTD_STATE_PRESSED);
            }
            else {
                draw_box(dropdown_obj, layer, dropdown->pr_opt_id, LTD_STATE_PRESSED);
                draw_box_label(dropdown_obj, layer, dropdown->pr_opt_id, LTD_STATE_PRESSED);
                draw_box(dropdown_obj, layer, dropdown->sel_opt_id, LTD_STATE_CHECKED);
                draw_box_label(dropdown_obj, layer, dropdown->sel_opt_id, LTD_STATE_CHECKED);
            }
        }
        else {
            draw_box(dropdown_obj, layer, dropdown->pr_opt_id, LTD_STATE_PRESSED);
            draw_box_label(dropdown_obj, layer, dropdown->pr_opt_id, LTD_STATE_PRESSED);
        }
        layer->_clip_area = clip_area_ori;
    }
}

static void draw_box(ltd_obj_t * dropdown_obj, ltd_layer_t * layer, uint32_t id, ltd_state_t state)
{
    if(id == LTD_DROPDOWN_PR_NONE) return;

    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)dropdown_obj;
    ltd_obj_t * list_obj = dropdown->list;
    ltd_state_t state_ori = list_obj->state;

    if(state != list_obj->state) {
        list_obj->state = state;
        list_obj->skip_trans = 1;
    }

    /*Draw a rectangle under the selected item*/
    const ltd_font_t * font    = ltd_obj_get_style_text_font(list_obj, LTD_PART_SELECTED);
    int32_t line_space = ltd_obj_get_style_text_line_space(list_obj,  LTD_PART_SELECTED);
    int32_t font_h         = ltd_font_get_line_height(font);

    /*Draw the selected*/
    ltd_obj_t * label = get_label(dropdown_obj);
    ltd_area_t rect_area;
    rect_area.y1 = label->coords.y1;
    rect_area.y1 += id * (font_h + line_space);
    rect_area.y1 -= line_space / 2;

    rect_area.y2 = rect_area.y1 + font_h + line_space - 1;
    rect_area.x1 = dropdown->list->coords.x1;
    rect_area.x2 = dropdown->list->coords.x2;

    ltd_draw_rect_dsc_t sel_rect;
    ltd_draw_rect_dsc_init(&sel_rect);
    ltd_obj_init_draw_rect_dsc(list_obj,  LTD_PART_SELECTED, &sel_rect);
    ltd_draw_rect(layer, &sel_rect, &rect_area);

    list_obj->state = state_ori;
    list_obj->skip_trans = 0;
}

static void draw_box_label(ltd_obj_t * dropdown_obj, ltd_layer_t * layer, uint32_t id, ltd_state_t state)
{
    if(id == LTD_DROPDOWN_PR_NONE) return;

    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)dropdown_obj;
    ltd_obj_t * list_obj = dropdown->list;
    ltd_state_t state_orig = list_obj->state;

    if(state != list_obj->state) {
        list_obj->state = state;
        list_obj->skip_trans = 1;
    }

    ltd_draw_label_dsc_t label_dsc;
    ltd_draw_label_dsc_init(&label_dsc);
    ltd_obj_init_draw_label_dsc(list_obj, LTD_PART_SELECTED, &label_dsc);

    label_dsc.line_space = ltd_obj_get_style_text_line_space(list_obj,
                                                            LTD_PART_SELECTED);  /*Line space should come from the list*/

    ltd_obj_t * label = get_label(dropdown_obj);
    if(label == NULL) return;

    int32_t font_h        = ltd_font_get_line_height(label_dsc.font);

    ltd_area_t area_sel;
    area_sel.y1 = label->coords.y1;
    area_sel.y1 += id * (font_h + label_dsc.line_space);
    area_sel.y1 -= label_dsc.line_space / 2;

    area_sel.y2 = area_sel.y1 + font_h + label_dsc.line_space - 1;
    area_sel.x1 = list_obj->coords.x1;
    area_sel.x2 = list_obj->coords.x2;
    ltd_area_t mask_sel;
    bool area_ok;
    area_ok = _ltd_area_intersect(&mask_sel, &layer->_clip_area, &area_sel);
    if(area_ok) {
        const ltd_area_t clip_area_ori = layer->_clip_area;
        layer->_clip_area = mask_sel;
        label_dsc.text = ltd_text_get_text(label);
        ltd_draw_label(layer, &label_dsc, &label->coords);
        layer->_clip_area = clip_area_ori;
    }
    list_obj->state = state_orig;
    list_obj->skip_trans = 0;
}

static bool btn_release_handler(ltd_obj_t * obj)
{
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;
    ltd_indev_t * indev = ltd_indev_active();
    if(ltd_indev_get_scroll_obj(indev) == NULL) {
        if(ltd_dropdown_is_open(obj)) {
            ltd_dropdown_close(obj);
            if(dropdown->sel_opt_id_orig != dropdown->sel_opt_id) {
                dropdown->sel_opt_id_orig = dropdown->sel_opt_id;
                bool res;
                uint32_t id  = dropdown->sel_opt_id; /*Just to use uint32_t in event data*/
                res = ltd_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, &id);
                if(res != true) return res;
                ltd_obj_invalidate(obj);
            }
            ltd_indev_type_t indev_type = ltd_indev_get_type(indev);
            if(indev_type == LTD_INDEV_TYPE_ENCODER) {
                ltd_group_set_editing(ltd_obj_get_group(obj), false);
            }
        }
        else {
            ltd_dropdown_open(obj);
        }
    }
    else {
        dropdown->sel_opt_id = dropdown->sel_opt_id_orig;
        ltd_obj_invalidate(obj);
    }
    return true;
}

/**
 * Called when a drop down list is released to open it or set new option
 * @param list pointer to the drop down list's list
 * @return false if the list is not being deleted in the user callback. Else true
 */
static bool list_release_handler(ltd_obj_t * list_obj)
{
    ltd_dropdown_list_t * list = (ltd_dropdown_list_t *) list_obj;
    ltd_obj_t * dropdown_obj = list->dropdown;
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)dropdown_obj;

    ltd_indev_t * indev = ltd_indev_active();
    /*Leave edit mode once a new item is selected*/
    if(ltd_indev_get_type(indev) == LTD_INDEV_TYPE_ENCODER) {
        dropdown->sel_opt_id_orig = dropdown->sel_opt_id;
        ltd_group_t * g      = ltd_obj_get_group(dropdown_obj);
        if(ltd_group_get_editing(g)) {
            ltd_group_set_editing(g, false);
        }
    }

    /*Search the clicked option (For KEYPAD and ENCODER the new value should be already set)*/
    if(ltd_indev_get_type(indev) == LTD_INDEV_TYPE_POINTER || ltd_indev_get_type(indev) == LTD_INDEV_TYPE_BUTTON) {
        ltd_point_t p;
        ltd_indev_get_point(indev, &p);
        dropdown->sel_opt_id     = get_id_on_point(dropdown_obj, p.y);
        dropdown->sel_opt_id_orig = dropdown->sel_opt_id;
    }

    ltd_dropdown_close(dropdown_obj);

    /*Invalidate to refresh the text*/
    if(dropdown->text == NULL) ltd_obj_invalidate(dropdown_obj);

    uint32_t id  = dropdown->sel_opt_id; /*Just to use uint32_t in event data*/
    bool res = ltd_obj_send_event(dropdown_obj, GUI_EVENT_VALUE_CHANGED, &id);
    if(res != true) return res;

    return true;
}

static void list_press_handler(ltd_obj_t * list_obj)
{
    ltd_dropdown_list_t * list = (ltd_dropdown_list_t *) list_obj;
    ltd_obj_t * dropdown_obj = list->dropdown;
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)dropdown_obj;

    ltd_indev_t * indev = ltd_indev_active();
    if(indev && (ltd_indev_get_type(indev) == LTD_INDEV_TYPE_POINTER || ltd_indev_get_type(indev) == LTD_INDEV_TYPE_BUTTON)) {
        ltd_point_t p;
        ltd_indev_get_point(indev, &p);
        dropdown->pr_opt_id = get_id_on_point(dropdown_obj, p.y);
        ltd_obj_invalidate(list_obj);
    }
}

static uint32_t get_id_on_point(ltd_obj_t * dropdown_obj, int32_t y)
{
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)dropdown_obj;
    ltd_obj_t * label = get_label(dropdown_obj);
    if(label == NULL) return 0;
    y -= label->coords.y1;

    const ltd_font_t * font         = ltd_obj_get_style_text_font(label, LTD_PART_MAIN);
    int32_t font_h              = ltd_font_get_line_height(font);
    int32_t line_space = ltd_obj_get_style_text_line_space(label, LTD_PART_MAIN);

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
static void position_to_selected(ltd_obj_t * dropdown_obj)
{
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)dropdown_obj;

    ltd_obj_t * label = get_label(dropdown_obj);
    if(label == NULL) return;

    if(ltd_obj_get_height(label) <= ltd_obj_get_content_height(dropdown_obj)) return;

    const ltd_font_t * font         = ltd_obj_get_style_text_font(label, LTD_PART_MAIN);
    int32_t font_h              = ltd_font_get_line_height(font);
    int32_t line_space = ltd_obj_get_style_text_line_space(label, LTD_PART_MAIN);
    int32_t unit_h = font_h + line_space;
    int32_t line_y1 = dropdown->sel_opt_id * unit_h;

    /*Scroll to the selected option*/
    ltd_obj_scroll_to_y(dropdown->list, line_y1, LTD_ANIM_OFF);
    ltd_obj_invalidate(dropdown->list);
}

static ltd_obj_t * get_label(const ltd_obj_t * obj)
{
    ltd_dropdown_t * dropdown = (ltd_dropdown_t *)obj;
    if(dropdown->list == NULL) return NULL;

    return ltd_obj_get_child(dropdown->list, 0);
}

#endif
