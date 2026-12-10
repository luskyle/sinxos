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

#include "sinxos/gui/controls/sinxos-buttonmatrix.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/sinxos-group.h"
#include "sinxos/gui/core/sinxos-gui-refresh.h"
#include "sinxos/gui/core/draw/sinxos-draw.h"
#include "sinxos/gui/core/misc/sinxos-misc-text.h"
#include "sinxos/gui/input/sinxos-indev.h"

#ifdef CONFIG_USE_BUTTONMATRIX

#define MY_CLASS &sinxos_buttonmatrix_class

#define BTN_EXTRA_CLICK_AREA_MAX (CONFIG_DPI / 10)
#define SINXOS_BUTTONMATRIX_WIDTH_MASK 0x000F


static void sinxos_buttonmatrix_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_buttonmatrix_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_buttonmatrix_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);
static void draw_main(sinxos_event_t * e);

static uint32_t get_button_width(sinxos_buttonmatrix_ctrl_t ctrl_bits);
static bool button_is_hidden(sinxos_buttonmatrix_ctrl_t ctrl_bits);
static bool button_is_checked(sinxos_buttonmatrix_ctrl_t ctrl_bits);
static bool button_is_repeat_disabled(sinxos_buttonmatrix_ctrl_t ctrl_bits);
static bool button_is_inactive(sinxos_buttonmatrix_ctrl_t ctrl_bits);
static bool button_is_click_trig(sinxos_buttonmatrix_ctrl_t ctrl_bits);
static bool button_is_popover(sinxos_buttonmatrix_ctrl_t ctrl_bits);
static bool button_is_checkable(sinxos_buttonmatrix_ctrl_t ctrl_bits);
static bool button_get_checked(sinxos_buttonmatrix_ctrl_t ctrl_bits);
static uint32_t get_button_from_point(sinxos_obj_t * obj, sinxos_point_t * p);
static void allocate_button_areas_and_controls(const sinxos_obj_t * obj, const char ** map);
static void invalidate_button_area(const sinxos_obj_t * obj, uint32_t btn_idx);
static void make_one_button_checked(sinxos_obj_t * obj, uint32_t btn_idx);
static bool has_popovers_in_top_row(sinxos_obj_t * obj);

/**********************
 *  STATIC VARIABLES
 **********************/
#if CONFIG_CONTROLS_HAS_DEFAULT_VALUE
static const char * sinxos_buttonmatrix_def_map[] = {"Btn1", "Btn2", "Btn3", "\n", "Btn4", "Btn5", ""};
#endif

const sinxos_obj_class_t sinxos_buttonmatrix_class = {
    .constructor_cb = sinxos_buttonmatrix_constructor,
    .destructor_cb = sinxos_buttonmatrix_destructor,
    .event_cb = sinxos_buttonmatrix_event,
    .width_def = CONFIG_DPI * 2,
    .height_def = CONFIG_DPI,
    .instance_size = sizeof(sinxos_buttonmatrix_t),
    .editable = SINXOS_OBJ_CLASS_EDITABLE_TRUE,
    .group_def = SINXOS_OBJ_CLASS_GROUP_DEF_TRUE,
    .base_class = &sinxos_obj_class,
    .name = "btnmatrix",
};


sinxos_obj_t * sinxos_buttonmatrix_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void sinxos_buttonmatrix_set_map(sinxos_obj_t * obj, const char * map[])
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    if(map == NULL) return;

    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;

    /*Analyze the map and create the required number of buttons*/
    allocate_button_areas_and_controls(obj, map);
    btnm->map_p = map;

    sinxos_base_dir_t base_dir = sinxos_obj_get_style_base_dir(obj, SINXOS_PART_MAIN);

    /*Set size and positions of the buttons*/
    int32_t sleft = sinxos_obj_get_style_space_left(obj, SINXOS_PART_MAIN);
    int32_t stop = sinxos_obj_get_style_space_top(obj, SINXOS_PART_MAIN);
    int32_t prow = sinxos_obj_get_style_pad_row(obj, SINXOS_PART_MAIN);
    int32_t pcol = sinxos_obj_get_style_pad_column(obj, SINXOS_PART_MAIN);

    int32_t max_w            = sinxos_obj_get_content_width(obj);
    int32_t max_h            = sinxos_obj_get_content_height(obj);

    /*Calculate the position of each row*/
    int32_t max_h_no_gap = max_h - (prow * (btnm->row_cnt - 1));

    /*Count the units and the buttons in a line
     *(A button can be 1,2,3... unit wide)*/
    uint32_t txt_tot_i = 0; /*Act. index in the str map*/
    uint32_t btn_tot_i = 0; /*Act. index of button areas*/
    const char ** map_row = map;

    /*Count the units and the buttons in a line*/
    uint32_t row;
    for(row = 0; row < btnm->row_cnt; row++) {
        uint32_t unit_cnt = 0;           /*Number of units in a row*/
        uint32_t btn_cnt = 0;            /*Number of buttons in a row*/
        /*Count the buttons and units in this row*/
        while(map_row[btn_cnt] && strcmp(map_row[btn_cnt], "\n") != 0 && map_row[btn_cnt][0] != '\0') {
            unit_cnt += get_button_width(btnm->ctrl_bits[btn_tot_i + btn_cnt]);
            btn_cnt++;
        }

        /*Only deal with the non empty lines*/
        if(btn_cnt == 0) {
            map_row = &map_row[btn_cnt + 1];       /*Set the map to the next row*/
            continue;
        }

        int32_t row_y1 = stop + (max_h_no_gap * row) / btnm->row_cnt + row * prow;
        int32_t row_y2 = stop + (max_h_no_gap * (row + 1)) / btnm->row_cnt + row * prow - 1;

        /*Set the button size and positions*/
        int32_t max_w_no_gap = max_w - (pcol * (btn_cnt - 1));
        if(max_w_no_gap < 0) max_w_no_gap = 0;

        uint32_t row_unit_cnt = 0;  /*The current unit position in the row*/
        uint32_t btn;
        for(btn = 0; btn < btn_cnt; btn++, btn_tot_i++, txt_tot_i++) {
            uint32_t btn_u = get_button_width(btnm->ctrl_bits[btn_tot_i]);

            int32_t btn_x1 = (max_w_no_gap * row_unit_cnt) / unit_cnt + btn * pcol;
            int32_t btn_x2 = (max_w_no_gap * (row_unit_cnt + btn_u)) / unit_cnt + btn * pcol - 1;

            /*If RTL start from the right*/
            if(base_dir == SINXOS_BASE_DIR_RTL) {
                int32_t tmp = btn_x1;
                btn_x1 = btn_x2;
                btn_x2 = tmp;

                btn_x1 = max_w - btn_x1;
                btn_x2 = max_w - btn_x2;
            }

            btn_x1 += sleft;
            btn_x2 += sleft;

            sinxos_area_set(&btnm->button_areas[btn_tot_i], btn_x1, row_y1, btn_x2, row_y2);

            row_unit_cnt += btn_u;
        }

        map_row = &map_row[btn_cnt + 1];       /*Set the map to the next line*/
    }

    /*Popovers in the top row will draw outside the widget and the extended draw size depends on
     *the row height which may have changed when setting the new map*/
    sinxos_obj_refresh_ext_draw_size(obj);

    sinxos_obj_invalidate(obj);
}

void sinxos_buttonmatrix_set_ctrl_map(sinxos_obj_t * obj, const sinxos_buttonmatrix_ctrl_t ctrl_map[])
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;
    memcpy(btnm->ctrl_bits, ctrl_map, sizeof(sinxos_buttonmatrix_ctrl_t) * btnm->btn_cnt);

    sinxos_buttonmatrix_set_map(obj, btnm->map_p);
}

void sinxos_buttonmatrix_set_selected_button(sinxos_obj_t * obj, uint32_t btn_id)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;

    if(btn_id >= btnm->btn_cnt && btn_id != SINXOS_BUTTONMATRIX_BUTTON_NONE) return;

    invalidate_button_area(obj, btnm->btn_id_sel);
    btnm->btn_id_sel = btn_id;
    invalidate_button_area(obj, btn_id);
}

void sinxos_buttonmatrix_set_button_ctrl(sinxos_obj_t * obj, uint32_t btn_id, sinxos_buttonmatrix_ctrl_t ctrl)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;

    if(btn_id >= btnm->btn_cnt) return;

    if(btnm->one_check && (ctrl & SINXOS_BUTTONMATRIX_CTRL_CHECKED)) {
        sinxos_buttonmatrix_clear_button_ctrl_all(obj, SINXOS_BUTTONMATRIX_CTRL_CHECKED);
    }

    btnm->ctrl_bits[btn_id] |= ctrl;
    invalidate_button_area(obj, btn_id);

    if(ctrl & SINXOS_BUTTONMATRIX_CTRL_POPOVER) {
        sinxos_obj_refresh_ext_draw_size(obj);
    }
}

void sinxos_buttonmatrix_clear_button_ctrl(sinxos_obj_t * obj, uint32_t btn_id, sinxos_buttonmatrix_ctrl_t ctrl)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;

    if(btn_id >= btnm->btn_cnt) return;

    btnm->ctrl_bits[btn_id] &= (~ctrl);
    invalidate_button_area(obj, btn_id);

    if(ctrl & SINXOS_BUTTONMATRIX_CTRL_POPOVER) {
        sinxos_obj_refresh_ext_draw_size(obj);
    }
}

void sinxos_buttonmatrix_set_button_ctrl_all(sinxos_obj_t * obj, sinxos_buttonmatrix_ctrl_t ctrl)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;
    uint32_t i;
    for(i = 0; i < btnm->btn_cnt; i++) {
        sinxos_buttonmatrix_set_button_ctrl(obj, i, ctrl);
    }
}

void sinxos_buttonmatrix_clear_button_ctrl_all(sinxos_obj_t * obj, sinxos_buttonmatrix_ctrl_t ctrl)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;
    uint32_t i;
    for(i = 0; i < btnm->btn_cnt; i++) {
        sinxos_buttonmatrix_clear_button_ctrl(obj, i, ctrl);
    }
}

void sinxos_buttonmatrix_set_button_width(sinxos_obj_t * obj, uint32_t btn_id, uint32_t width)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;
    if(btn_id >= btnm->btn_cnt) return;
    btnm->ctrl_bits[btn_id] &= (~SINXOS_BUTTONMATRIX_WIDTH_MASK);
    btnm->ctrl_bits[btn_id] |= (SINXOS_BUTTONMATRIX_WIDTH_MASK & width);

    sinxos_buttonmatrix_set_map(obj, btnm->map_p);
}

void sinxos_buttonmatrix_set_one_checked(sinxos_obj_t * obj, bool en)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;
    btnm->one_check     = en;

    /*If more than one button is toggled only the first one should be*/
    make_one_button_checked(obj, 0);
}

/*=====================
 * Getter functions
 *====================*/

const char ** sinxos_buttonmatrix_get_map(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;
    return btnm->map_p;
}

uint32_t sinxos_buttonmatrix_get_selected_button(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;
    return btnm->btn_id_sel;
}

const char * sinxos_buttonmatrix_get_button_text(const sinxos_obj_t * obj, uint32_t btn_id)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    if(btn_id == SINXOS_BUTTONMATRIX_BUTTON_NONE) return NULL;

    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;
    if(btn_id > btnm->btn_cnt) return NULL;

    uint32_t txt_i = 0;
    uint32_t btn_i = 0;

    /*Search the text of btnm->btn_pr the buttons text in the map
     *Skip "\n"-s*/
    while(btn_i != btn_id) {
        btn_i++;
        txt_i++;
        if(strcmp(btnm->map_p[txt_i], "\n") == 0) txt_i++;
    }

    if(btn_i == btnm->btn_cnt) return NULL;

    return btnm->map_p[txt_i];
}

bool sinxos_buttonmatrix_has_button_ctrl(sinxos_obj_t * obj, uint32_t btn_id, sinxos_buttonmatrix_ctrl_t ctrl)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;
    if(btn_id >= btnm->btn_cnt) return false;

    return (btnm->ctrl_bits[btn_id] & ctrl) == ctrl;
}

bool sinxos_buttonmatrix_get_one_checked(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;

    return btnm->one_check;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_buttonmatrix_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");
    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;
    btnm->btn_cnt        = 0;
    btnm->row_cnt        = 0;
    btnm->btn_id_sel     = SINXOS_BUTTONMATRIX_BUTTON_NONE;
    btnm->button_areas   = NULL;
    btnm->ctrl_bits      = NULL;
    btnm->map_p          = NULL;
    btnm->one_check      = 0;

#if CONFIG_CONTROLS_HAS_DEFAULT_VALUE
    sinxos_buttonmatrix_set_map(obj, sinxos_buttonmatrix_def_map);
#endif

    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void sinxos_buttonmatrix_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");
    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;
    free(btnm->button_areas);
    free(btnm->ctrl_bits);
    btnm->button_areas = NULL;
    btnm->ctrl_bits = NULL;
    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void sinxos_buttonmatrix_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    bool res;

    /*Call the ancestor's event handler*/
    res = sinxos_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;
    sinxos_point_t p;

    if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {
        if(has_popovers_in_top_row(obj)) {
            /*reserve one row worth of extra space to account for popovers in the top row*/
            int32_t s = btnm->row_cnt > 0 ? sinxos_obj_get_content_height(obj) / btnm->row_cnt : 0;
            sinxos_event_set_ext_draw_size(e, s);
        }
    }
    if(code == GUI_EVENT_STYLE_CHANGED) {
        sinxos_buttonmatrix_set_map(obj, btnm->map_p);
    }
    else if(code == GUI_EVENT_SIZE_CHANGED) {
        sinxos_buttonmatrix_set_map(obj, btnm->map_p);
    }
    else if(code == GUI_EVENT_PRESSED) {
        sinxos_indev_t * indev = sinxos_event_get_indev(e);
        invalidate_button_area(obj, btnm->btn_id_sel);

        sinxos_indev_type_t indev_type = sinxos_indev_get_type(sinxos_indev_active());
        if(indev_type == SINXOS_INDEV_TYPE_POINTER || indev_type == SINXOS_INDEV_TYPE_BUTTON) {
            uint32_t btn_pr;
            /*Search the pressed area*/
            sinxos_indev_get_point(indev, &p);
            btn_pr = get_button_from_point(obj, &p);
            /*Handle the case where there is no button there*/
            btnm->btn_id_sel = SINXOS_BUTTONMATRIX_BUTTON_NONE;
            if(btn_pr != SINXOS_BUTTONMATRIX_BUTTON_NONE) {
                if(button_is_inactive(btnm->ctrl_bits[btn_pr]) == false &&
                   button_is_hidden(btnm->ctrl_bits[btn_pr]) == false) {
                    btnm->btn_id_sel = btn_pr;
                    invalidate_button_area(obj, btnm->btn_id_sel); /*Invalidate the new area*/
                }
            }
            else {
                btnm->btn_id_sel = SINXOS_BUTTONMATRIX_BUTTON_NONE;
            }
        }

        if(btnm->btn_id_sel != SINXOS_BUTTONMATRIX_BUTTON_NONE) {
            if(button_is_click_trig(btnm->ctrl_bits[btnm->btn_id_sel]) == false &&
               button_is_popover(btnm->ctrl_bits[btnm->btn_id_sel]) == false &&
               button_is_inactive(btnm->ctrl_bits[btnm->btn_id_sel]) == false &&
               button_is_hidden(btnm->ctrl_bits[btnm->btn_id_sel]) == false) {
                uint32_t b = btnm->btn_id_sel;
                res        = sinxos_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, &b);
                if(res != true) return;
            }
        }
    }
    else if(code == GUI_EVENT_PRESSING) {
        /*If a slid to a new button, discard the current button and don't press any buttons*/
        if(btnm->btn_id_sel != SINXOS_BUTTONMATRIX_BUTTON_NONE) {
            sinxos_indev_t * indev = sinxos_event_get_indev(e);
            sinxos_indev_get_point(indev, &p);
            uint32_t btn_pr = get_button_from_point(obj, &p);
            if(btn_pr != btnm->btn_id_sel) {
                invalidate_button_area(obj, btnm->btn_id_sel); /*Invalidate the old area*/
                btnm->btn_id_sel = SINXOS_BUTTONMATRIX_BUTTON_NONE;
            }
        }
    }
    else if(code == GUI_EVENT_RELEASED) {
        if(btnm->btn_id_sel != SINXOS_BUTTONMATRIX_BUTTON_NONE) {
            /*Toggle the button if enabled*/
            if(button_is_checkable(btnm->ctrl_bits[btnm->btn_id_sel]) &&
               !button_is_inactive(btnm->ctrl_bits[btnm->btn_id_sel])) {
                if(button_get_checked(btnm->ctrl_bits[btnm->btn_id_sel]) && !btnm->one_check) {
                    btnm->ctrl_bits[btnm->btn_id_sel] &= (~SINXOS_BUTTONMATRIX_CTRL_CHECKED);
                }
                else {
                    btnm->ctrl_bits[btnm->btn_id_sel] |= SINXOS_BUTTONMATRIX_CTRL_CHECKED;
                }
                if(btnm->one_check) make_one_button_checked(obj, btnm->btn_id_sel);
            }

            if((button_is_click_trig(btnm->ctrl_bits[btnm->btn_id_sel]) == true ||
                button_is_popover(btnm->ctrl_bits[btnm->btn_id_sel]) == true) &&
               button_is_inactive(btnm->ctrl_bits[btnm->btn_id_sel]) == false &&
               button_is_hidden(btnm->ctrl_bits[btnm->btn_id_sel]) == false) {
                uint32_t b = btnm->btn_id_sel;
                res        = sinxos_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, &b);
                if(res != true) return;
            }
        }

        /*Invalidate to old pressed area*/;
        invalidate_button_area(obj, btnm->btn_id_sel);

    }
    else if(code == GUI_EVENT_LONG_PRESSED_REPEAT) {
        if(btnm->btn_id_sel != SINXOS_BUTTONMATRIX_BUTTON_NONE) {
            if(button_is_repeat_disabled(btnm->ctrl_bits[btnm->btn_id_sel]) == false &&
               button_is_inactive(btnm->ctrl_bits[btnm->btn_id_sel]) == false &&
               button_is_hidden(btnm->ctrl_bits[btnm->btn_id_sel]) == false) {
                uint32_t b = btnm->btn_id_sel;
                res        = sinxos_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, &b);
                if(res != true) return;
            }
        }
    }
    else if(code == GUI_EVENT_PRESS_LOST) {
        invalidate_button_area(obj, btnm->btn_id_sel);
        btnm->btn_id_sel = SINXOS_BUTTONMATRIX_BUTTON_NONE;
    }
    else if(code == GUI_EVENT_FOCUSED) {
        if(btnm->btn_cnt == 0) return;

        sinxos_indev_t * indev = sinxos_event_get_indev(e);
        sinxos_indev_type_t indev_type = sinxos_indev_get_type(indev);

        /*If not focused by an input device assume the last input device*/
        if(indev == NULL) {
            indev = sinxos_indev_get_next(NULL);
            indev_type = sinxos_indev_get_type(indev);
        }

        bool editing = sinxos_group_get_editing(sinxos_obj_get_group(obj));
        /*Focus the first button if there is not selected button*/
        if(btnm->btn_id_sel == SINXOS_BUTTONMATRIX_BUTTON_NONE) {
            if(indev_type == SINXOS_INDEV_TYPE_KEYPAD || (indev_type == SINXOS_INDEV_TYPE_ENCODER && editing)) {
                uint32_t b = 0;
                if(btnm->one_check) {
                    while(b < btnm->btn_cnt &&
                          (button_is_hidden(btnm->ctrl_bits[b]) ||
                           button_is_inactive(btnm->ctrl_bits[b]) ||
                           button_is_checked(btnm->ctrl_bits[b]) == false)) {
                        b++;
                    }
                }
                else {
                    while(b < btnm->btn_cnt &&
                          (button_is_hidden(btnm->ctrl_bits[b]) ||
                           button_is_inactive(btnm->ctrl_bits[b]))) {
                        b++;
                    }
                }

                btnm->btn_id_sel = b;
            }
            else {
                btnm->btn_id_sel = SINXOS_BUTTONMATRIX_BUTTON_NONE;
            }
        }
    }
    else if(code == GUI_EVENT_DEFOCUSED || code == GUI_EVENT_LEAVE) {
        //        TODO
        //        if(btnm->btn_id_sel != SINXOS_BUTTONMATRIX_BUTTON_NONE) invalidate_button_area(obj, btnm->btn_id_sel);
        //        btnm->btn_id_sel = SINXOS_BUTTONMATRIX_BUTTON_NONE;
    }
    else if(code == GUI_EVENT_KEY) {

        invalidate_button_area(obj, btnm->btn_id_sel);

        uint32_t c = sinxos_event_get_key(e);
        if(c == SINXOS_KEY_RIGHT) {
            if(btnm->btn_id_sel == SINXOS_BUTTONMATRIX_BUTTON_NONE)  btnm->btn_id_sel = 0;
            else btnm->btn_id_sel++;
            if(btnm->btn_id_sel >= btnm->btn_cnt) btnm->btn_id_sel = 0;

            uint32_t btn_id_start = btnm->btn_id_sel;
            while(button_is_hidden(btnm->ctrl_bits[btnm->btn_id_sel]) || button_is_inactive(btnm->ctrl_bits[btnm->btn_id_sel])) {
                btnm->btn_id_sel++;
                if(btnm->btn_id_sel >= btnm->btn_cnt) btnm->btn_id_sel = 0;

                if(btnm->btn_id_sel == btn_id_start) {
                    btnm->btn_id_sel = SINXOS_BUTTONMATRIX_BUTTON_NONE;
                    break;
                }
            }
        }
        else if(c == SINXOS_KEY_LEFT) {
            if(btnm->btn_id_sel == SINXOS_BUTTONMATRIX_BUTTON_NONE) btnm->btn_id_sel = 0;

            if(btnm->btn_id_sel == 0) btnm->btn_id_sel = btnm->btn_cnt - 1;
            else if(btnm->btn_id_sel > 0) btnm->btn_id_sel--;

            uint32_t btn_id_start = btnm->btn_id_sel;
            while(button_is_hidden(btnm->ctrl_bits[btnm->btn_id_sel]) || button_is_inactive(btnm->ctrl_bits[btnm->btn_id_sel])) {
                if(btnm->btn_id_sel > 0) btnm->btn_id_sel--;
                else btnm->btn_id_sel = btnm->btn_cnt - 1;

                if(btnm->btn_id_sel == btn_id_start) {
                    btnm->btn_id_sel = SINXOS_BUTTONMATRIX_BUTTON_NONE;
                    break;
                }
            }
        }
        else if(c == SINXOS_KEY_DOWN) {
            int32_t col_gap = sinxos_obj_get_style_pad_column(obj, SINXOS_PART_MAIN);
            /*Find the area below the current*/
            if(btnm->btn_id_sel == SINXOS_BUTTONMATRIX_BUTTON_NONE) {
                btnm->btn_id_sel = 0;
                while(button_is_hidden(btnm->ctrl_bits[btnm->btn_id_sel]) || button_is_inactive(btnm->ctrl_bits[btnm->btn_id_sel])) {
                    btnm->btn_id_sel++;
                    if(btnm->btn_id_sel >= btnm->btn_cnt) {
                        btnm->btn_id_sel = SINXOS_BUTTONMATRIX_BUTTON_NONE;
                        break;
                    }
                }
            }
            else {
                uint32_t area_below;
                int32_t pr_center =
                    btnm->button_areas[btnm->btn_id_sel].x1 + (sinxos_area_get_width(&btnm->button_areas[btnm->btn_id_sel]) >> 1);

                for(area_below = btnm->btn_id_sel; area_below < btnm->btn_cnt; area_below++) {
                    if(btnm->button_areas[area_below].y1 > btnm->button_areas[btnm->btn_id_sel].y1 &&
                       pr_center >= btnm->button_areas[area_below].x1 &&
                       pr_center <= btnm->button_areas[area_below].x2 + col_gap &&
                       button_is_inactive(btnm->ctrl_bits[area_below]) == false &&
                       button_is_hidden(btnm->ctrl_bits[area_below]) == false) {
                        break;
                    }
                }

                if(area_below < btnm->btn_cnt) btnm->btn_id_sel = area_below;
            }
        }
        else if(c == SINXOS_KEY_UP) {
            int32_t col_gap = sinxos_obj_get_style_pad_column(obj, SINXOS_PART_MAIN);
            /*Find the area below the current*/
            if(btnm->btn_id_sel == SINXOS_BUTTONMATRIX_BUTTON_NONE) {
                btnm->btn_id_sel = 0;
                while(button_is_hidden(btnm->ctrl_bits[btnm->btn_id_sel]) || button_is_inactive(btnm->ctrl_bits[btnm->btn_id_sel])) {
                    btnm->btn_id_sel++;
                    if(btnm->btn_id_sel >= btnm->btn_cnt) {
                        btnm->btn_id_sel = SINXOS_BUTTONMATRIX_BUTTON_NONE;
                        break;
                    }
                }
            }
            else {
                int16_t area_above;
                int32_t pr_center =
                    btnm->button_areas[btnm->btn_id_sel].x1 + (sinxos_area_get_width(&btnm->button_areas[btnm->btn_id_sel]) >> 1);

                for(area_above = btnm->btn_id_sel; area_above >= 0; area_above--) {
                    if(btnm->button_areas[area_above].y1 < btnm->button_areas[btnm->btn_id_sel].y1 &&
                       pr_center >= btnm->button_areas[area_above].x1 - col_gap &&
                       pr_center <= btnm->button_areas[area_above].x2 &&
                       button_is_inactive(btnm->ctrl_bits[area_above]) == false &&
                       button_is_hidden(btnm->ctrl_bits[area_above]) == false) {
                        break;
                    }
                }
                if(area_above >= 0) btnm->btn_id_sel = area_above;
            }
        }

        invalidate_button_area(obj, btnm->btn_id_sel);
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        draw_main(e);
    }

}

static void draw_main(sinxos_event_t * e)
{
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;
    if(btnm->btn_cnt == 0) return;

    sinxos_layer_t * layer = sinxos_event_get_layer(e);
    obj->skip_trans = 1;

    sinxos_area_t area_obj;
    sinxos_obj_get_coords(obj, &area_obj);

    sinxos_area_t btn_area;

    uint32_t btn_i = 0;
    uint32_t txt_i = 0;

    sinxos_draw_rect_dsc_t draw_rect_dsc_act;
    sinxos_draw_label_dsc_t draw_label_dsc_act;

    sinxos_draw_rect_dsc_t draw_rect_dsc_def;
    sinxos_draw_label_dsc_t draw_label_dsc_def;

    sinxos_state_t state_ori = obj->state;
    obj->state = SINXOS_STATE_DEFAULT;
    obj->skip_trans = 1;
    sinxos_draw_rect_dsc_init(&draw_rect_dsc_def);
    sinxos_draw_label_dsc_init(&draw_label_dsc_def);
    sinxos_obj_init_draw_rect_dsc(obj, SINXOS_PART_ITEMS, &draw_rect_dsc_def);
    sinxos_obj_init_draw_label_dsc(obj, SINXOS_PART_ITEMS, &draw_label_dsc_def);
    obj->skip_trans = 0;
    obj->state = state_ori;

    int32_t ptop = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_MAIN);
    int32_t pbottom = sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_MAIN);
    int32_t pleft = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN);
    int32_t pright = sinxos_obj_get_style_pad_right(obj, SINXOS_PART_MAIN);

#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
    char txt_ap[256];
#endif

    for(btn_i = 0; btn_i < btnm->btn_cnt; btn_i++, txt_i++) {
        /*Search the next valid text in the map*/
        while(strcmp(btnm->map_p[txt_i], "\n") == 0) {
            txt_i++;
        }

        /*Skip hidden buttons*/
        if(button_is_hidden(btnm->ctrl_bits[btn_i])) continue;

        /*Get the state of the button*/
        sinxos_state_t btn_state = SINXOS_STATE_DEFAULT;
        if(button_get_checked(btnm->ctrl_bits[btn_i])) btn_state |= SINXOS_STATE_CHECKED;

        if(button_is_inactive(btnm->ctrl_bits[btn_i])) btn_state |= SINXOS_STATE_DISABLED;
        else if(btn_i == btnm->btn_id_sel) {
            if(state_ori & SINXOS_STATE_PRESSED) btn_state |= SINXOS_STATE_PRESSED;
            if(state_ori & SINXOS_STATE_FOCUSED) btn_state |= SINXOS_STATE_FOCUSED;
            if(state_ori & SINXOS_STATE_FOCUS_KEY) btn_state |= SINXOS_STATE_FOCUS_KEY;
            if(state_ori & SINXOS_STATE_EDITED) btn_state |= SINXOS_STATE_EDITED;
        }

        /*Get the button's area*/
        sinxos_area_copy(&btn_area, &btnm->button_areas[btn_i]);
        btn_area.x1 += area_obj.x1;
        btn_area.y1 += area_obj.y1;
        btn_area.x2 += area_obj.x1;
        btn_area.y2 += area_obj.y1;

        /*Set up the draw descriptors*/
        if(btn_state == SINXOS_STATE_DEFAULT) {
            memcpy(&draw_rect_dsc_act, &draw_rect_dsc_def, sizeof(sinxos_draw_rect_dsc_t));
            memcpy(&draw_label_dsc_act, &draw_label_dsc_def, sizeof(sinxos_draw_label_dsc_t));
        }
        /*In other cases get the styles directly without caching them*/
        else {
            obj->state = btn_state;
            obj->skip_trans = 1;
            sinxos_draw_rect_dsc_init(&draw_rect_dsc_act);
            sinxos_draw_label_dsc_init(&draw_label_dsc_act);
            sinxos_obj_init_draw_rect_dsc(obj, SINXOS_PART_ITEMS, &draw_rect_dsc_act);
            sinxos_obj_init_draw_label_dsc(obj, SINXOS_PART_ITEMS, &draw_label_dsc_act);
            obj->state = state_ori;
            obj->skip_trans = 0;
        }

        draw_rect_dsc_act.base.id1 = btn_i;

        /*Remove borders on the edges if `SINXOS_BORDER_SIDE_INTERNAL`*/
        if(draw_rect_dsc_act.border_side & SINXOS_BORDER_SIDE_INTERNAL) {
            draw_rect_dsc_act.border_side = SINXOS_BORDER_SIDE_FULL;
            if(btn_area.x1 == obj->coords.x1 + pleft) draw_rect_dsc_act.border_side &= ~SINXOS_BORDER_SIDE_LEFT;
            if(btn_area.x2 == obj->coords.x2 - pright) draw_rect_dsc_act.border_side &= ~SINXOS_BORDER_SIDE_RIGHT;
            if(btn_area.y1 == obj->coords.y1 + ptop) draw_rect_dsc_act.border_side &= ~SINXOS_BORDER_SIDE_TOP;
            if(btn_area.y2 == obj->coords.y2 - pbottom) draw_rect_dsc_act.border_side &= ~SINXOS_BORDER_SIDE_BOTTOM;
        }

        int32_t btn_height = sinxos_area_get_height(&btn_area);

        if((btn_state & SINXOS_STATE_PRESSED) && (btnm->ctrl_bits[btn_i] & SINXOS_BUTTONMATRIX_CTRL_POPOVER)) {
            /*Push up the upper boundary of the btn area to create the popover*/
            btn_area.y1 -= btn_height;
        }

        /*Draw the background*/
        sinxos_draw_rect(layer, &draw_rect_dsc_act, &btn_area);

        /*Calculate the size of the text*/
        const sinxos_font_t * font = draw_label_dsc_act.font;
        int32_t letter_space = draw_label_dsc_act.letter_space;
        int32_t line_space = draw_label_dsc_act.line_space;
        const char * txt = btnm->map_p[txt_i];

#ifdef CONFIG_USE_ARABIC_PERSIAN_CHARS
        /*Get the size of the Arabic text and process it*/
        size_t len_ap = _sinxos_text_ap_calc_bytes_count(txt);
        if(len_ap < sizeof(txt_ap)) {
            _sinxos_text_ap_proc(txt, txt_ap);
            txt = txt_ap;
        }
#endif
        sinxos_point_t txt_size;
        sinxos_text_get_size(&txt_size, txt, font, letter_space, line_space, sinxos_area_get_width(&area_obj), draw_label_dsc_act.flag);

        btn_area.x1 += (sinxos_area_get_width(&btn_area) - txt_size.x) / 2;
        btn_area.y1 += (sinxos_area_get_height(&btn_area) - txt_size.y) / 2;
        btn_area.x2 = btn_area.x1 + txt_size.x;
        btn_area.y2 = btn_area.y1 + txt_size.y;

        if((btn_state & SINXOS_STATE_PRESSED) && (btnm->ctrl_bits[btn_i] & SINXOS_BUTTONMATRIX_CTRL_POPOVER)) {
            /*Push up the button text into the popover*/
            btn_area.y1 -= btn_height / 2;
            btn_area.y2 -= btn_height / 2;
        }

        /*Draw the text*/
        draw_label_dsc_act.text = txt;
        draw_label_dsc_act.text_local = true;
        draw_label_dsc_act.base.id1 = btn_i;
        sinxos_draw_label(layer, &draw_label_dsc_act, &btn_area);
    }

    obj->skip_trans = 0;
}
/**
 * Create the required number of buttons and control bytes according to a map
 * @param obj pointer to button matrix object
 * @param map_p pointer to a string array
 */
static void allocate_button_areas_and_controls(const sinxos_obj_t * obj, const char ** map)
{
    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;
    btnm->row_cnt = 1;
    /*Count the buttons in the map*/
    uint32_t btn_cnt = 0;
    uint32_t i       = 0;
    while(map[i] && map[i][0] != '\0') {
        if(strcmp(map[i], "\n") != 0) { /*Do not count line breaks*/
            btn_cnt++;
        }
        else {
            btnm->row_cnt++;
        }
        i++;
    }

    /*Do not allocate memory for the same amount of buttons*/
    if(btn_cnt == btnm->btn_cnt) return;

    if(btnm->button_areas != NULL) {
        free(btnm->button_areas);
        btnm->button_areas = NULL;
    }
    if(btnm->ctrl_bits != NULL) {
        free(btnm->ctrl_bits);
        btnm->ctrl_bits = NULL;
    }

    btnm->button_areas = malloc(sizeof(sinxos_area_t) * btn_cnt);
    assert(btnm->button_areas);
    btnm->ctrl_bits = malloc(sizeof(sinxos_buttonmatrix_ctrl_t) * btn_cnt);
    assert(btnm->ctrl_bits);
    if(btnm->button_areas == NULL || btnm->ctrl_bits == NULL) btn_cnt = 0;

    memset(btnm->ctrl_bits, 0, sizeof(sinxos_buttonmatrix_ctrl_t) * btn_cnt);

    btnm->btn_cnt = btn_cnt;
}

/**
 * Get the width of a button in units (default is 1).
 * @param ctrl_bits least significant 3 bits used (1..7 valid values)
 * @return the width of the button in units
 */
static uint32_t get_button_width(sinxos_buttonmatrix_ctrl_t ctrl_bits)
{
    uint32_t w = ctrl_bits & SINXOS_BUTTONMATRIX_WIDTH_MASK;
    return w != 0 ? w : 1;
}

static bool button_is_hidden(sinxos_buttonmatrix_ctrl_t ctrl_bits)
{
    return ctrl_bits & SINXOS_BUTTONMATRIX_CTRL_HIDDEN;
}

static bool button_is_checked(sinxos_buttonmatrix_ctrl_t ctrl_bits)
{
    return ctrl_bits & SINXOS_BUTTONMATRIX_CTRL_CHECKED;
}

static bool button_is_repeat_disabled(sinxos_buttonmatrix_ctrl_t ctrl_bits)
{
    return ctrl_bits & SINXOS_BUTTONMATRIX_CTRL_NO_REPEAT;
}

static bool button_is_inactive(sinxos_buttonmatrix_ctrl_t ctrl_bits)
{
    return ctrl_bits & SINXOS_BUTTONMATRIX_CTRL_DISABLED;
}

static bool button_is_click_trig(sinxos_buttonmatrix_ctrl_t ctrl_bits)
{
    return ctrl_bits & SINXOS_BUTTONMATRIX_CTRL_CLICK_TRIG;
}

static bool button_is_popover(sinxos_buttonmatrix_ctrl_t ctrl_bits)
{
    return ctrl_bits & SINXOS_BUTTONMATRIX_CTRL_POPOVER;
}

static bool button_is_checkable(sinxos_buttonmatrix_ctrl_t ctrl_bits)
{
    return ctrl_bits & SINXOS_BUTTONMATRIX_CTRL_CHECKABLE;
}

static bool button_get_checked(sinxos_buttonmatrix_ctrl_t ctrl_bits)
{
    return ctrl_bits & SINXOS_BUTTONMATRIX_CTRL_CHECKED;
}

/**
 * Gives the button id of a button under a given point
 * @param obj pointer to a button matrix object
 * @param p a point with absolute coordinates
 * @return the id of the button or SINXOS_BUTTONMATRIX_BUTTON_NONE.
 */
static uint32_t get_button_from_point(sinxos_obj_t * obj, sinxos_point_t * p)
{
    sinxos_area_t obj_cords;
    sinxos_area_t btn_area;
    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;
    uint32_t i;
    sinxos_obj_get_coords(obj, &obj_cords);

    int32_t w = sinxos_obj_get_width(obj);
    int32_t h = sinxos_obj_get_height(obj);
    int32_t pleft = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN);
    int32_t pright = sinxos_obj_get_style_pad_right(obj, SINXOS_PART_MAIN);
    int32_t ptop = sinxos_obj_get_style_pad_top(obj, SINXOS_PART_MAIN);
    int32_t pbottom = sinxos_obj_get_style_pad_bottom(obj, SINXOS_PART_MAIN);
    int32_t prow = sinxos_obj_get_style_pad_row(obj, SINXOS_PART_MAIN);
    int32_t pcol = sinxos_obj_get_style_pad_column(obj, SINXOS_PART_MAIN);

    /*Get the half gap. Button look larger with this value. (+1 for rounding error)*/
    prow = (prow / 2) + 1 + (prow & 1);
    pcol = (pcol / 2) + 1 + (pcol & 1);

    prow = MIN2(prow, BTN_EXTRA_CLICK_AREA_MAX);
    pcol = MIN2(pcol, BTN_EXTRA_CLICK_AREA_MAX);
    pright = MIN2(pright, BTN_EXTRA_CLICK_AREA_MAX);
    ptop = MIN2(ptop, BTN_EXTRA_CLICK_AREA_MAX);
    pbottom = MIN2(pbottom, BTN_EXTRA_CLICK_AREA_MAX);

    for(i = 0; i < btnm->btn_cnt; i++) {
        sinxos_area_copy(&btn_area, &btnm->button_areas[i]);
        if(btn_area.x1 <= pleft) btn_area.x1 += obj_cords.x1 - MIN2(pleft, BTN_EXTRA_CLICK_AREA_MAX);
        else btn_area.x1 += obj_cords.x1 - pcol;

        if(btn_area.y1 <= ptop) btn_area.y1 += obj_cords.y1 - MIN2(ptop, BTN_EXTRA_CLICK_AREA_MAX);
        else btn_area.y1 += obj_cords.y1 - prow;

        if(btn_area.x2 >= w - pright - 2) btn_area.x2 += obj_cords.x1 + MIN2(pright,
                                                                                   BTN_EXTRA_CLICK_AREA_MAX);  /*-2 for rounding error*/
        else btn_area.x2 += obj_cords.x1 + pcol;

        if(btn_area.y2 >= h - pbottom - 2) btn_area.y2 += obj_cords.y1 + MIN2(pbottom,
                                                                                    BTN_EXTRA_CLICK_AREA_MAX); /*-2 for rounding error*/
        else btn_area.y2 += obj_cords.y1 + prow;

        if(_sinxos_area_is_point_on(&btn_area, p, 0) != false) {
            break;
        }
    }

    if(i == btnm->btn_cnt) i = SINXOS_BUTTONMATRIX_BUTTON_NONE;

    return i;
}

static void invalidate_button_area(const sinxos_obj_t * obj, uint32_t btn_idx)
{
    if(btn_idx == SINXOS_BUTTONMATRIX_BUTTON_NONE) return;

    sinxos_area_t btn_area;
    sinxos_area_t obj_area;

    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;
    if(btn_idx >= btnm->btn_cnt) return;

    sinxos_area_copy(&btn_area, &btnm->button_areas[btn_idx]);
    sinxos_obj_get_coords(obj, &obj_area);

    /*The buttons might have outline and shadow so make the invalidation larger with the gaps between the buttons.
     *It assumes that the outline or shadow is smaller than the gaps*/
    int32_t row_gap = sinxos_obj_get_style_pad_row(obj, SINXOS_PART_MAIN);
    int32_t col_gap = sinxos_obj_get_style_pad_column(obj, SINXOS_PART_MAIN);

    /*Be sure to have a minimal extra space if row/col_gap is small*/
    int32_t dpi = sinxos_display_get_dpi(sinxos_obj_get_display(obj));
    row_gap = MAX2(row_gap, dpi / 10);
    col_gap = MAX2(col_gap, dpi / 10);

    /*Convert relative coordinates to absolute*/
    btn_area.x1 += obj_area.x1 - row_gap;
    btn_area.y1 += obj_area.y1 - col_gap;
    btn_area.x2 += obj_area.x1 + row_gap;
    btn_area.y2 += obj_area.y1 + col_gap;

    if((btn_idx == btnm->btn_id_sel) && (btnm->ctrl_bits[btn_idx] & SINXOS_BUTTONMATRIX_CTRL_POPOVER)) {
        /*Push up the upper boundary of the btn area to also invalidate the popover*/
        btn_area.y1 -= sinxos_area_get_height(&btn_area);
    }

    sinxos_obj_invalidate_area(obj, &btn_area);
}

/**
 * Enforces a single button being toggled on the button matrix.
 * It simply clears the toggle flag on other buttons.
 * @param obj Button matrix object
 * @param btn_idx Button that should remain toggled
 */
static void make_one_button_checked(sinxos_obj_t * obj, uint32_t btn_idx)
{
    /*Save whether the button was toggled*/
    bool was_toggled = sinxos_buttonmatrix_has_button_ctrl(obj, btn_idx, SINXOS_BUTTONMATRIX_CTRL_CHECKED);

    sinxos_buttonmatrix_clear_button_ctrl_all(obj, SINXOS_BUTTONMATRIX_CTRL_CHECKED);

    if(was_toggled) sinxos_buttonmatrix_set_button_ctrl(obj, btn_idx, SINXOS_BUTTONMATRIX_CTRL_CHECKED);
}

/**
 * Check if any of the buttons in the first row has the SINXOS_BUTTONMATRIX_CTRL_POPOVER control flag set.
 * @param obj Button matrix object
 * @return true if at least one button has the flag, false otherwise
 */
static bool has_popovers_in_top_row(sinxos_obj_t * obj)
{
    sinxos_buttonmatrix_t * btnm = (sinxos_buttonmatrix_t *)obj;

    if(btnm->row_cnt <= 0) {
        return false;
    }

    const char ** map_row = btnm->map_p;
    uint32_t btn_cnt = 0;

    while(map_row[btn_cnt] && strcmp(map_row[btn_cnt], "\n") != 0 && map_row[btn_cnt][0] != '\0') {
        if(button_is_popover(btnm->ctrl_bits[btn_cnt])) {
            return true;
        }
        btn_cnt++;
    }

    return false;
}

#endif
