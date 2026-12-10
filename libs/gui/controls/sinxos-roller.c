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

#include "sinxos/gui/controls/sinxos-roller.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/sinxos-group.h"
#include "sinxos/gui/core/draw/sinxos-draw.h"
#include "sinxos/gui/controls/sinxos-text-private.h"

#ifdef CONFIG_USE_ROLLER

#define MY_CLASS &sinxos_roller_class
#define MY_CLASS_LABEL &sinxos_roller_label_class
#define EXTRA_INF_SIZE      1000 /*[px]: add the options multiple times until getting this height*/

static void sinxos_roller_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_roller_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);
static void sinxos_roller_label_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);
static void draw_main(sinxos_event_t * e);
static void draw_label(sinxos_event_t * e);
static void get_sel_area(sinxos_obj_t * obj, sinxos_area_t * sel_area);
static void refr_position(sinxos_obj_t * obj, sinxos_anim_enable_t animen);
static bool release_handler(sinxos_obj_t * obj);
static void inf_normalize(sinxos_obj_t * obj_scrl);
static sinxos_obj_t * get_label(const sinxos_obj_t * obj);
static int32_t get_selected_label_width(const sinxos_obj_t * obj);
static void scroll_anim_completed_cb(sinxos_anim_t * a);
static void set_y_anim(void * obj, int32_t v);
static void transform_vect_recursive(sinxos_obj_t * roller, sinxos_point_t * vect);

/**********************
 *  STATIC VARIABLES
 **********************/
const sinxos_obj_class_t sinxos_roller_class = {
    .constructor_cb = sinxos_roller_constructor,
    .event_cb = sinxos_roller_event,
    .width_def = SINXOS_SIZE_CONTENT,
    .height_def = CONFIG_DPI,
    .instance_size = sizeof(sinxos_roller_t),
    .editable = SINXOS_OBJ_CLASS_EDITABLE_TRUE,
    .group_def = SINXOS_OBJ_CLASS_GROUP_DEF_TRUE,
    .base_class = &sinxos_obj_class,
    .name = "roller",
};

const sinxos_obj_class_t sinxos_roller_label_class  = {
    .event_cb = sinxos_roller_label_event,
    .instance_size = sizeof(sinxos_text_t),
    .base_class = &sinxos_text_class,
    .name = "roller-label",
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

sinxos_obj_t * sinxos_roller_create(sinxos_obj_t * parent)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void sinxos_roller_set_options(sinxos_obj_t * obj, const char * options, sinxos_roller_mode_t mode)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);
    assert(options);

    sinxos_roller_t * roller = (sinxos_roller_t *)obj;
    sinxos_obj_t * label = get_label(obj);

    roller->sel_opt_id     = 0;
    roller->sel_opt_id_ori = 0;

    /*Count the '\n'-s to determine the number of options*/
    roller->option_cnt = 0;
    uint32_t cnt;
    for(cnt = 0; options[cnt] != '\0'; cnt++) {
        if(options[cnt] == '\n') roller->option_cnt++;
    }
    roller->option_cnt++; /*Last option has no `\n`*/

    if(mode == SINXOS_ROLLER_MODE_NORMAL) {
        roller->mode = SINXOS_ROLLER_MODE_NORMAL;
        sinxos_text_set_text(label, options);
    }
    else {
        roller->mode = SINXOS_ROLLER_MODE_INFINITE;

        const sinxos_font_t * font = sinxos_obj_get_style_text_font(obj, 0);
        int32_t normal_h = roller->option_cnt * (sinxos_font_get_line_height(font) + sinxos_obj_get_style_text_letter_space(obj, 0));
        roller->inf_page_cnt = CLAMP(3, EXTRA_INF_SIZE / normal_h, 15);
        if(!(roller->inf_page_cnt & 1)) roller->inf_page_cnt++;   /*Make it odd*/
        SINXOS_LOG_INFO("Using %" PRIu32 " pages to make the roller look infinite", roller->inf_page_cnt);

        size_t opt_len = strlen(options) + 1; /*+1 to add '\n' after option lists*/
        char * opt_extra = malloc(opt_len * roller->inf_page_cnt);
        uint32_t i;
        for(i = 0; i < roller->inf_page_cnt; i++) {
            strcpy(&opt_extra[opt_len * i], options);
            opt_extra[opt_len * (i + 1) - 1] = '\n';
        }
        opt_extra[opt_len * roller->inf_page_cnt - 1] = '\0';
        sinxos_text_set_text(label, opt_extra);
        free(opt_extra);

        roller->sel_opt_id = ((roller->inf_page_cnt / 2) + 0) * roller->option_cnt;

        roller->option_cnt = roller->option_cnt * roller->inf_page_cnt;
        inf_normalize(obj);
    }

    roller->sel_opt_id_ori = roller->sel_opt_id;

    /*If the selected text has larger font the label needs some extra draw padding to draw it.*/
    sinxos_obj_refresh_ext_draw_size(label);

}

void sinxos_roller_set_selected(sinxos_obj_t * obj, uint32_t sel_opt, sinxos_anim_enable_t anim)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    /*Set the value even if it's the same as the current value because
     *if moving to the next option with an animation which was just deleted in the PRESS Call the ancestor's event handler
     *nothing will continue the animation.*/

    sinxos_roller_t * roller = (sinxos_roller_t *)obj;

    /*In infinite mode interpret the new ID relative to the currently visible "page"*/
    if(roller->mode == SINXOS_ROLLER_MODE_INFINITE) {
        uint32_t real_option_cnt = roller->option_cnt / roller->inf_page_cnt;
        uint32_t current_page = roller->sel_opt_id / real_option_cnt;
        /*Set by the user to e.g. 0, 1, 2, 3...
         *Upscale the value to the current page*/
        if(sel_opt < real_option_cnt) {
            uint32_t act_opt = roller->sel_opt_id - current_page * real_option_cnt;
            int32_t sel_opt_signed = sel_opt;
            /*Huge jump? Probably from last to first or first to last option.*/
            if((uint32_t)fabsf((int16_t)(act_opt - sel_opt)) > real_option_cnt / 2) {
                if(act_opt > sel_opt) sel_opt_signed += real_option_cnt;
                else sel_opt_signed -= real_option_cnt;
            }
            sel_opt = sel_opt_signed + real_option_cnt * current_page;
        }
    }

    roller->sel_opt_id     = sel_opt < roller->option_cnt ? sel_opt : roller->option_cnt - 1;
    roller->sel_opt_id_ori = roller->sel_opt_id;

    refr_position(obj, anim);
}

void sinxos_roller_set_visible_row_count(sinxos_obj_t * obj, uint32_t row_cnt)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    const sinxos_font_t * font = sinxos_obj_get_style_text_font(obj, SINXOS_PART_MAIN);
    int32_t line_space = sinxos_obj_get_style_text_line_space(obj, SINXOS_PART_MAIN);
    int32_t border_width = sinxos_obj_get_style_border_width(obj, SINXOS_PART_MAIN);
    sinxos_obj_set_height(obj, (sinxos_font_get_line_height(font) + line_space) * row_cnt + 2 * border_width);
}

/*=====================
 * Getter functions
 *====================*/

uint32_t sinxos_roller_get_selected(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_roller_t * roller = (sinxos_roller_t *)obj;
    if(roller->mode == SINXOS_ROLLER_MODE_INFINITE) {
        uint32_t real_id_cnt = roller->option_cnt / roller->inf_page_cnt;
        return roller->sel_opt_id % real_id_cnt;
    }
    else {
        return roller->sel_opt_id;
    }
}

void sinxos_roller_get_selected_str(const sinxos_obj_t * obj, char * buf, uint32_t buf_size)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_roller_t * roller = (sinxos_roller_t *)obj;
    sinxos_obj_t * label = get_label(obj);
    uint32_t i;
    uint32_t line        = 0;
    const char * opt_txt = sinxos_text_get_text(label);
    size_t txt_len     = strlen(opt_txt);

    for(i = 0; i < txt_len && line != roller->sel_opt_id; i++) {
        if(opt_txt[i] == '\n') line++;
    }

    uint32_t c;
    for(c = 0; i < txt_len && opt_txt[i] != '\n'; c++, i++) {
        if(buf_size && c >= buf_size - 1) {
            SINXOS_LOG_WARN("the buffer was too small");
            break;
        }
        buf[c] = opt_txt[i];
    }

    buf[c] = '\0';
}

/**
 * Get the options of a roller
 * @param roller pointer to roller object
 * @return the options separated by '\n'-s (E.g. "Option1\nOption2\nOption3")
 */
const char * sinxos_roller_get_options(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    return sinxos_text_get_text(get_label(obj));
}

uint32_t sinxos_roller_get_option_count(const sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_roller_t * roller = (sinxos_roller_t *)obj;
    if(roller->mode == SINXOS_ROLLER_MODE_INFINITE) {
        return roller->option_cnt / roller->inf_page_cnt;
    }
    else {
        return roller->option_cnt;
    }
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_roller_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_roller_t * roller = (sinxos_roller_t *)obj;

    roller->mode = SINXOS_ROLLER_MODE_NORMAL;
    roller->option_cnt = 0;
    roller->sel_opt_id = 0;
    roller->sel_opt_id_ori = 0;

    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_SCROLLABLE);
    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_SCROLL_CHAIN_VER);

    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * label = sinxos_obj_class_create_obj(&sinxos_roller_label_class, obj);
    sinxos_obj_class_init_obj(label);
#if CONFIG_CONTROLS_HAS_DEFAULT_VALUE
    sinxos_roller_set_options(obj, "Option 1\nOption 2\nOption 3\nOption 4\nOption 5", SINXOS_ROLLER_MODE_NORMAL);
#endif
    SINXOS_LOG_TRACE("finished");
}

static void sinxos_roller_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    bool res;

    /*Call the ancestor's event handler*/
    res = sinxos_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    const sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_roller_t * roller = (sinxos_roller_t *)obj;

    if(code == GUI_EVENT_GET_SELF_SIZE) {
        sinxos_point_t * p = sinxos_event_get_param(e);
        p->x = get_selected_label_width(obj);
    }
    else if(code == GUI_EVENT_STYLE_CHANGED) {
        sinxos_obj_t * label = get_label(obj);
        /*Be sure the label's style is updated before processing the roller*/
        if(label) sinxos_obj_send_event(label, GUI_EVENT_STYLE_CHANGED, NULL);
        sinxos_obj_refresh_self_size(obj);
        refr_position(obj, SINXOS_ANIM_OFF);
    }
    else if(code == GUI_EVENT_SIZE_CHANGED) {
        refr_position(obj, SINXOS_ANIM_OFF);
    }
    else if(code == GUI_EVENT_PRESSED) {
        roller->moved = 0;
        sinxos_anim_delete(get_label(obj), set_y_anim);
    }
    else if(code == GUI_EVENT_PRESSING) {
        sinxos_indev_t * indev = sinxos_indev_active();
        sinxos_point_t p;
        sinxos_indev_get_vect(indev, &p);

        transform_vect_recursive(obj, &p);
        if(p.y) {
            sinxos_obj_t * label = get_label(obj);
            sinxos_obj_set_y(label, sinxos_obj_get_y(label) + p.y);
            roller->moved = 1;
        }
    }
    else if(code == GUI_EVENT_RELEASED || code == GUI_EVENT_PRESS_LOST) {
        release_handler(obj);
    }
    else if(code == GUI_EVENT_FOCUSED) {
        sinxos_group_t * g             = sinxos_obj_get_group(obj);
        sinxos_indev_type_t indev_type = sinxos_indev_get_type(sinxos_indev_active());

        /*Encoders need special handling*/
        if(indev_type == SINXOS_INDEV_TYPE_ENCODER) {
            const bool editing = sinxos_group_get_editing(g);

            /*Save the current state when entered to edit mode*/
            if(editing) {
                roller->sel_opt_id_ori = roller->sel_opt_id;
            }
            else { /*In navigate mode revert the original value*/
                if(roller->sel_opt_id != roller->sel_opt_id_ori) {
                    roller->sel_opt_id = roller->sel_opt_id_ori;
                    refr_position(obj, SINXOS_ANIM_ON);
                }
            }
        }
        else {
            /*Save the current value. Used to revert this
             *state if ENTER won't be pressed*/
            roller->sel_opt_id_ori = roller->sel_opt_id;
        }
    }
    else if(code == GUI_EVENT_DEFOCUSED) {
        /*Revert the original state*/
        if(roller->sel_opt_id != roller->sel_opt_id_ori) {
            roller->sel_opt_id = roller->sel_opt_id_ori;
            refr_position(obj, SINXOS_ANIM_ON);
        }
    }
    else if(code == GUI_EVENT_KEY) {
        uint32_t c = sinxos_event_get_key(e);
        if(c == SINXOS_KEY_RIGHT || c == SINXOS_KEY_DOWN) {
            if(roller->sel_opt_id + 1 < roller->option_cnt) {
                uint32_t ori_id = roller->sel_opt_id_ori; /*sinxos_roller_set_selected will overwrite this*/
                sinxos_roller_set_selected(obj, roller->sel_opt_id + 1, SINXOS_ANIM_ON);
                roller->sel_opt_id_ori = ori_id;
            }
        }
        else if(c == SINXOS_KEY_LEFT || c == SINXOS_KEY_UP) {
            if(roller->sel_opt_id > 0) {
                uint32_t ori_id = roller->sel_opt_id_ori; /*sinxos_roller_set_selected will overwrite this*/
                sinxos_roller_set_selected(obj, roller->sel_opt_id - 1, SINXOS_ANIM_ON);
                roller->sel_opt_id_ori = ori_id;
            }
        }
    }
    else if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {
        sinxos_obj_t * label = get_label(obj);
        sinxos_obj_refresh_ext_draw_size(label);
    }
    else if(code == GUI_EVENT_DRAW_MAIN || code == GUI_EVENT_DRAW_POST) {
        draw_main(e);
    }
}

static void sinxos_roller_label_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    bool res;

    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    /*GUI_EVENT_DRAW_MAIN will be called in the draw function*/
    if(code != GUI_EVENT_DRAW_MAIN) {
        /* Call the ancestor's event handler */
        res = sinxos_obj_event_base(MY_CLASS_LABEL, e);
        if(res != true) return;
    }

    sinxos_obj_t * label = sinxos_event_get_current_target(e);
    if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {
        /*If the selected text has a larger font it needs some extra space to draw it*/
        int32_t * s = sinxos_event_get_param(e);
        sinxos_obj_t * obj = sinxos_obj_get_parent(label);
        int32_t sel_w = get_selected_label_width(obj);
        int32_t label_w = sinxos_obj_get_width(label);
        *s = MAX2(*s, sel_w - label_w);
    }
    else if(code == GUI_EVENT_SIZE_CHANGED) {
        refr_position(sinxos_obj_get_parent(label), SINXOS_ANIM_OFF);
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {
        draw_label(e);
    }
}

static void draw_main(sinxos_event_t * e)
{
    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    if(code == GUI_EVENT_DRAW_MAIN) {
        /*Draw the selected rectangle*/
        sinxos_layer_t * layer = sinxos_event_get_layer(e);
        sinxos_area_t sel_area;
        get_sel_area(obj, &sel_area);
        sinxos_draw_rect_dsc_t sel_dsc;
        sinxos_draw_rect_dsc_init(&sel_dsc);
        sinxos_obj_init_draw_rect_dsc(obj, SINXOS_PART_SELECTED, &sel_dsc);
        sinxos_draw_rect(layer, &sel_dsc, &sel_area);
    }
    /*Post draw when the children are drawn*/
    else if(code == GUI_EVENT_DRAW_POST) {
        sinxos_layer_t * layer = sinxos_event_get_layer(e);

        sinxos_draw_label_dsc_t label_dsc;
        sinxos_draw_label_dsc_init(&label_dsc);
        sinxos_obj_init_draw_label_dsc(obj, SINXOS_PART_SELECTED, &label_dsc);

        /*Redraw the text on the selected area*/
        sinxos_area_t sel_area;
        get_sel_area(obj, &sel_area);
        sinxos_area_t mask_sel;
        bool area_ok;
        area_ok = _sinxos_area_intersect(&mask_sel, &layer->_clip_area, &sel_area);
        if(area_ok) {
            sinxos_obj_t * label = get_label(obj);

            /*Get the size of the "selected text"*/
            sinxos_point_t res_p;
            sinxos_text_get_size(&res_p, sinxos_text_get_text(label), label_dsc.font, label_dsc.letter_space, label_dsc.line_space,
                             sinxos_obj_get_width(obj), SINXOS_TEXT_FLAG_EXPAND);

            /*Move the selected label proportionally with the background label*/
            int32_t roller_h = sinxos_obj_get_height(obj);
            int32_t label_y_prop = label->coords.y1 - (roller_h / 2 +
                                                       obj->coords.y1); /*label offset from the middle line of the roller*/
            label_y_prop = (label_y_prop * 16384) / sinxos_obj_get_height(
                               label); /*Proportional position from the middle line (upscaled by << 14)*/

            /*Apply a correction with different line heights*/
            const sinxos_font_t * normal_label_font = sinxos_obj_get_style_text_font(obj, SINXOS_PART_MAIN);
            int32_t corr = (label_dsc.font->line_height - normal_label_font->line_height) / 2;

            /*Apply the proportional position to the selected text*/
            res_p.y -= corr;
            int32_t label_sel_y = roller_h / 2 + obj->coords.y1;
            label_sel_y += (label_y_prop * res_p.y) >> 14;
            label_sel_y -= corr;

            int32_t bwidth = sinxos_obj_get_style_border_width(obj, SINXOS_PART_MAIN);
            int32_t pleft = sinxos_obj_get_style_pad_left(obj, SINXOS_PART_MAIN);
            int32_t pright = sinxos_obj_get_style_pad_right(obj, SINXOS_PART_MAIN);

            /*Draw the selected text*/
            sinxos_area_t label_sel_area;
            label_sel_area.x1 = obj->coords.x1 + pleft + bwidth;
            label_sel_area.y1 = label_sel_y;
            label_sel_area.x2 = obj->coords.x2 - pright - bwidth;
            label_sel_area.y2 = label_sel_area.y1 + res_p.y;

            label_dsc.flag |= SINXOS_TEXT_FLAG_EXPAND;
            const sinxos_area_t clip_area_ori = layer->_clip_area;
            layer->_clip_area = mask_sel;
            label_dsc.text = sinxos_text_get_text(label);
            sinxos_draw_label(layer, &label_dsc, &label_sel_area);
            layer->_clip_area = clip_area_ori;
        }
    }
}

static void draw_label(sinxos_event_t * e)
{
    /* Split the drawing of the label into  an upper (above the selected area)
     * and a lower (below the selected area)*/
    sinxos_obj_t * label_obj = sinxos_event_get_current_target(e);
    sinxos_obj_t * roller = sinxos_obj_get_parent(label_obj);
    sinxos_draw_label_dsc_t label_draw_dsc;
    sinxos_draw_label_dsc_init(&label_draw_dsc);
    sinxos_obj_init_draw_label_dsc(roller, SINXOS_PART_MAIN, &label_draw_dsc);

    sinxos_layer_t * layer = sinxos_event_get_layer(e);

    /*If the roller has shadow or outline it has some ext. draw size
     *therefore the label can overflow the roller's boundaries.
     *To solve this limit the clip area to the "plain" roller.*/
    const sinxos_area_t clip_area_ori = layer->_clip_area;
    sinxos_area_t roller_clip_area;
    if(!_sinxos_area_intersect(&roller_clip_area, &layer->_clip_area, &roller->coords)) return;
    layer->_clip_area = roller_clip_area;

    sinxos_area_t sel_area;
    get_sel_area(roller, &sel_area);

    sinxos_area_t clip2;
    clip2.x1 = label_obj->coords.x1;
    clip2.y1 = label_obj->coords.y1;
    clip2.x2 = label_obj->coords.x2;
    clip2.y2 = sel_area.y1;
    if(_sinxos_area_intersect(&clip2, &layer->_clip_area, &clip2)) {
        const sinxos_area_t clip_area_ori2 = layer->_clip_area;
        layer->_clip_area = clip2;
        label_draw_dsc.text = sinxos_text_get_text(label_obj);
        sinxos_draw_label(layer, &label_draw_dsc, &label_obj->coords);
        layer->_clip_area = clip_area_ori2;
    }

    clip2.x1 = label_obj->coords.x1;
    clip2.y1 = sel_area.y2;
    clip2.x2 = label_obj->coords.x2;
    clip2.y2 = label_obj->coords.y2;
    if(_sinxos_area_intersect(&clip2, &layer->_clip_area, &clip2)) {
        const sinxos_area_t clip_area_ori2 = layer->_clip_area;
        layer->_clip_area = clip2;
        label_draw_dsc.text = sinxos_text_get_text(label_obj);
        sinxos_draw_label(layer, &label_draw_dsc, &label_obj->coords);
        layer->_clip_area = clip_area_ori2;
    }

    layer->_clip_area = clip_area_ori;
}

static void get_sel_area(sinxos_obj_t * obj, sinxos_area_t * sel_area)
{

    const sinxos_font_t * font_main = sinxos_obj_get_style_text_font(obj, SINXOS_PART_MAIN);
    const sinxos_font_t * font_sel = sinxos_obj_get_style_text_font(obj, SINXOS_PART_SELECTED);
    int32_t font_main_h        = sinxos_font_get_line_height(font_main);
    int32_t font_sel_h        = sinxos_font_get_line_height(font_sel);
    int32_t line_space = sinxos_obj_get_style_text_line_space(obj, SINXOS_PART_MAIN);
    int32_t d = (font_sel_h + font_main_h) / 2 + line_space;
    sel_area->y1 = obj->coords.y1 + sinxos_obj_get_height(obj) / 2 - d / 2;
    sel_area->y2 = sel_area->y1 + d;
    sinxos_area_t roller_coords;
    sinxos_obj_get_coords(obj, &roller_coords);

    sel_area->x1 = roller_coords.x1;
    sel_area->x2 = roller_coords.x2;

}

/**
 * Refresh the position of the roller. It uses the id stored in: roller->ddlist.selected_option_id
 * @param roller pointer to a roller object
 * @param anim_en SINXOS_ANIM_ON: refresh with animation; SINXOS_ANIM_OFF: without animation
 */
static void refr_position(sinxos_obj_t * obj, sinxos_anim_enable_t anim_en)
{
    sinxos_obj_t * label = get_label(obj);
    if(label == NULL) return;

    const sinxos_text_align_t align = sinxos_obj_calculate_style_text_align(label, SINXOS_PART_MAIN, sinxos_text_get_text(label));

    int32_t x = 0;
    switch(align) {
        case SINXOS_TEXT_ALIGN_CENTER:
            x = (sinxos_obj_get_content_width(obj) - sinxos_obj_get_width(label)) / 2;
            break;
        case SINXOS_TEXT_ALIGN_RIGHT:
            x = sinxos_obj_get_content_width(obj) - sinxos_obj_get_width(label);
            break;
        case SINXOS_TEXT_ALIGN_LEFT:
            x = 0;
            break;
        default:
            /* Invalid alignment */
            break;
    }
    sinxos_obj_set_x(label, x);

    const sinxos_font_t * font = sinxos_obj_get_style_text_font(obj, SINXOS_PART_MAIN);
    const int32_t line_space = sinxos_obj_get_style_text_line_space(obj, SINXOS_PART_MAIN);
    const int32_t font_h = sinxos_font_get_line_height(font);
    const int32_t h = sinxos_obj_get_content_height(obj);
    uint32_t anim_time = sinxos_obj_get_style_anim_duration(obj, SINXOS_PART_MAIN);

    /*Normally the animation's `end_cb` sets correct position of the roller if infinite.
     *But without animations we have to do it manually*/
    if(anim_en == SINXOS_ANIM_OFF || anim_time == 0) {
        inf_normalize(obj);
    }

    /* Calculate animation configuration */
    sinxos_roller_t * roller = (sinxos_roller_t *)obj;
    int32_t id = roller->sel_opt_id;
    const int32_t sel_y1 = id * (font_h + line_space);
    const int32_t mid_y1 = h / 2 - font_h / 2;
    const int32_t new_y = mid_y1 - sel_y1;

    if(anim_en == SINXOS_ANIM_OFF || anim_time == 0) {
        sinxos_anim_delete(label, set_y_anim);
        sinxos_obj_set_y(label, new_y);
    }
    else {
        sinxos_anim_t a;
        sinxos_anim_init(&a);
        sinxos_anim_set_var(&a, label);
        sinxos_anim_set_exec_cb(&a, set_y_anim);
        sinxos_anim_set_values(&a, sinxos_obj_get_y(label), new_y);
        sinxos_anim_set_duration(&a, anim_time);
        sinxos_anim_set_completed_cb(&a, scroll_anim_completed_cb);
        sinxos_anim_set_path_cb(&a, sinxos_anim_path_ease_out);
        sinxos_anim_start(&a);
    }
}

static bool release_handler(sinxos_obj_t * obj)
{
    sinxos_obj_t * label = get_label(obj);
    if(label == NULL) return true;

    sinxos_indev_t * indev = sinxos_indev_active();
    sinxos_roller_t * roller = (sinxos_roller_t *)obj;

    /*Leave edit mode once a new option is selected*/
    sinxos_indev_type_t indev_type = sinxos_indev_get_type(indev);
    if(indev_type == SINXOS_INDEV_TYPE_ENCODER || indev_type == SINXOS_INDEV_TYPE_KEYPAD) {
        roller->sel_opt_id_ori = roller->sel_opt_id;

        if(indev_type == SINXOS_INDEV_TYPE_ENCODER) {
            sinxos_group_t * g      = sinxos_obj_get_group(obj);
            if(sinxos_group_get_editing(g)) {
                sinxos_group_set_editing(g, false);
            }
        }
    }

    if(sinxos_indev_get_type(indev) == SINXOS_INDEV_TYPE_POINTER || sinxos_indev_get_type(indev) == SINXOS_INDEV_TYPE_BUTTON) {
        /*Search the clicked option (For KEYPAD and ENCODER the new value should be already set)*/
        int16_t new_opt  = -1;
        if(roller->moved == 0) {
            new_opt = 0;
            sinxos_point_t p;
            sinxos_indev_get_point(indev, &p);
            p.y -= label->coords.y1;
            p.x -= label->coords.x1;
            uint32_t letter_i;
            letter_i = sinxos_text_get_letter_on(label, &p, true);

            const char * txt  = sinxos_text_get_text(label);
            uint32_t i        = 0;
            uint32_t i_prev   = 0;

            uint32_t letter_cnt = 0;
            for(letter_cnt = 0; letter_cnt < letter_i; letter_cnt++) {
                uint32_t letter = _sinxos_text_encoded_next(txt, &i);
                /*Count he lines to reach the clicked letter. But ignore the last '\n' because it
                 * still belongs to the clicked line*/
                if(letter == '\n' && i_prev != letter_i) new_opt++;
                i_prev = i;
            }
        }
        else {
            /*If dragged then align the list to have an element in the middle*/
            const sinxos_font_t * font = sinxos_obj_get_style_text_font(obj, SINXOS_PART_MAIN);
            int32_t line_space = sinxos_obj_get_style_text_line_space(obj, SINXOS_PART_MAIN);
            int32_t font_h              = sinxos_font_get_line_height(font);

            int32_t label_unit = font_h + line_space;
            int32_t mid        = obj->coords.y1 + (obj->coords.y2 - obj->coords.y1) / 2;

            sinxos_point_t p = indev->pointer.scroll_throw_vect_ori;
            transform_vect_recursive(obj, &p);

            int32_t scroll_throw = indev->scroll_throw;
            int32_t sum = 0;
            int32_t v = p.y;
            while(v) {
                sum += v;
                v = v * (100 - scroll_throw) / 100;
            }

            int32_t label_y1 = label->coords.y1 + sum;
            int32_t id = (mid - label_y1) / label_unit;

            if(id < 0) id = 0;
            if(id >= (int32_t)roller->option_cnt) id = roller->option_cnt - 1;

            new_opt = id;
        }

        if(new_opt >= 0) {
            sinxos_roller_set_selected(obj, new_opt, SINXOS_ANIM_ON);
        }
    }

    uint32_t id  = roller->sel_opt_id; /*Just to use uint32_t in event data*/
    bool res = sinxos_obj_send_event(obj, GUI_EVENT_VALUE_CHANGED, &id);
    return res;
}

/**
 * Set the middle page for the roller if infinite is enabled
 * @param roller pointer to a roller object
 */
static void inf_normalize(sinxos_obj_t * obj)
{
    sinxos_roller_t * roller = (sinxos_roller_t *)obj;

    if(roller->mode == SINXOS_ROLLER_MODE_INFINITE) {
        uint32_t real_id_cnt = roller->option_cnt / roller->inf_page_cnt;
        roller->sel_opt_id = roller->sel_opt_id % real_id_cnt;
        roller->sel_opt_id += (roller->inf_page_cnt / 2) * real_id_cnt; /*Select the middle page*/

        roller->sel_opt_id_ori = roller->sel_opt_id % real_id_cnt;
        roller->sel_opt_id_ori += (roller->inf_page_cnt / 2) * real_id_cnt; /*Select the middle page*/

        /*Move to the new id*/
        const sinxos_font_t * font = sinxos_obj_get_style_text_font(obj, SINXOS_PART_MAIN);
        int32_t line_space = sinxos_obj_get_style_text_line_space(obj, SINXOS_PART_MAIN);
        int32_t font_h              = sinxos_font_get_line_height(font);
        int32_t h                   = sinxos_obj_get_content_height(obj);

        sinxos_obj_t * label = get_label(obj);

        int32_t sel_y1 = roller->sel_opt_id * (font_h + line_space);
        int32_t mid_y1 = h / 2 - font_h / 2;
        int32_t new_y = mid_y1 - sel_y1;
        sinxos_obj_set_y(label, new_y);
    }
}

static sinxos_obj_t * get_label(const sinxos_obj_t * obj)
{
    return sinxos_obj_get_child(obj, 0);
}

static int32_t get_selected_label_width(const sinxos_obj_t * obj)
{
    sinxos_obj_t * label = get_label(obj);
    if(label == NULL) return 0;

    const sinxos_font_t * font = sinxos_obj_get_style_text_font(obj, SINXOS_PART_SELECTED);
    int32_t letter_space = sinxos_obj_get_style_text_letter_space(obj, SINXOS_PART_SELECTED);
    const char * txt = sinxos_text_get_text(label);
    sinxos_point_t size;
    sinxos_text_get_size(&size, txt, font, letter_space, 0, SINXOS_COORD_MAX,  SINXOS_TEXT_FLAG_NONE);
    return size.x;
}

static void scroll_anim_completed_cb(sinxos_anim_t * a)
{
    sinxos_obj_t * obj = sinxos_obj_get_parent(a->var); /*The label is animated*/
    inf_normalize(obj);
}

static void set_y_anim(void * obj, int32_t v)
{
    sinxos_obj_set_y(obj, v);
}

static void transform_vect_recursive(sinxos_obj_t * roller, sinxos_point_t * vect)
{
    int16_t angle = 0;
    int32_t scale_x = 256;
    int32_t scale_y = 256;
    sinxos_obj_t * parent = roller;
    while(parent) {
        angle += sinxos_obj_get_style_transform_rotation(parent, 0);
        int32_t zoom_act_x = sinxos_obj_get_style_transform_scale_x_safe(parent, 0);
        int32_t zoom_act_y = sinxos_obj_get_style_transform_scale_y_safe(parent, 0);
        scale_x = (scale_y * zoom_act_x) >> 8;
        scale_y = (scale_y * zoom_act_y) >> 8;
        parent = sinxos_obj_get_parent(parent);
    }
    sinxos_point_t pivot = { 0, 0 };

    scale_x = 256 * 256 / scale_x;
    scale_y = 256 * 256 / scale_y;
    sinxos_point_transform(vect, -angle, scale_x, scale_y, &pivot, false);
}

#endif
