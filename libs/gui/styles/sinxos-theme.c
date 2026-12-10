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

#include "sinxos/gui/core/misc/sinxos-color.h"
#include "sinxos/gui/sinxos-gui-global.h"
#include "sinxos/gui/styles/sinxos-theme.h"
#include "sinxos/gui/styles/sinxos-style-parser.h"
#include "sinxos/gui/controls/sinxos-tablist.h"
#include "sinxos/gui/controls/sinxos-window.h"
#include "sinxos/gui/controls/sinxos-calendar.h"
#include "sinxos/gui/controls/sinxos-button.h"
#include "sinxos/gui/controls/sinxos-menu.h"
#include "sinxos/gui/controls/sinxos-line.h"
#include "sinxos/gui/controls/sinxos-buttonmatrix.h"
#include "sinxos/gui/controls/sinxos-bar.h"
#include "sinxos/gui/controls/sinxos-slider.h"
#include "sinxos/gui/controls/sinxos-table.h"
#include "sinxos/gui/controls/sinxos-checkbox.h"
#include "sinxos/gui/controls/sinxos-switch.h"
#include "sinxos/gui/controls/sinxos-chart.h"
#include "sinxos/gui/controls/sinxos-roller.h"
#include "sinxos/gui/controls/sinxos-dropdown.h"
#include "sinxos/gui/controls/sinxos-arc.h"
#include "sinxos/gui/controls/sinxos-spinner.h"
#include "sinxos/gui/controls/sinxos-input.h"
#include "sinxos/gui/controls/sinxos-calendar-header-dropdown.h"
#include "sinxos/gui/controls/sinxos-keyboard.h"
#include "sinxos/gui/controls/sinxos-list.h"
#include "sinxos/gui/controls/sinxos-text-action-row.h"
#include "sinxos/gui/controls/sinxos-msgbox.h"
#include "sinxos/gui/controls/sinxos-spinbox.h"
#include "sinxos/gui/controls/sinxos-tileview.h"
#include "sinxos/gui/controls/sinxos-scale.h"


static void apply_theme(sinxos_theme_t * th, sinxos_obj_t * obj);
static void apply_theme_recursion(sinxos_theme_t * th, sinxos_obj_t * obj);


sinxos_theme_t  * sinxos_theme_get_from_obj(sinxos_obj_t * obj)
{
    sinxos_display_t * disp = obj ? sinxos_obj_get_display(obj) : sinxos_display_get_default();
    return sinxos_display_get_theme(disp);
}

void sinxos_theme_apply(sinxos_obj_t * obj)
{
    sinxos_theme_t * th = sinxos_theme_get_from_obj(obj);
    if(th == NULL) return;

    sinxos_obj_remove_style_all(obj);

    apply_theme_recursion(th, obj);    /*Apply the theme including the base theme(s)*/
}

void sinxos_theme_set_parent(sinxos_theme_t * new_theme, sinxos_theme_t * base)
{
    new_theme->parent = base;
}

void sinxos_theme_set_apply_cb(sinxos_theme_t * theme, sinxos_theme_apply_cb_t apply_cb)
{
    theme->apply_cb = apply_cb;
}

const sinxos_font_t * sinxos_theme_get_font_small(sinxos_obj_t * obj)
{
    sinxos_theme_t * th = sinxos_theme_get_from_obj(obj);
    return th ? th->font_small : CONFIG_FONT_DEFAULT;
}

const sinxos_font_t * sinxos_theme_get_font_normal(sinxos_obj_t * obj)
{
    sinxos_theme_t * th = sinxos_theme_get_from_obj(obj);
    return th ? th->font_normal : CONFIG_FONT_DEFAULT;
}

const sinxos_font_t * sinxos_theme_get_font_large(sinxos_obj_t * obj)
{
    sinxos_theme_t * th = sinxos_theme_get_from_obj(obj);
    return th ? th->font_large : CONFIG_FONT_DEFAULT;
}

sinxos_color_t sinxos_theme_get_color_primary(sinxos_obj_t * obj)
{
    sinxos_theme_t * th = sinxos_theme_get_from_obj(obj);
    return th ? th->color_primary : sinxos_palette_main(SINXOS_PALETTE_BLUE_GREY);
}

sinxos_color_t sinxos_theme_get_color_secondary(sinxos_obj_t * obj)
{
    sinxos_theme_t * th = sinxos_theme_get_from_obj(obj);
    return th ? th->color_secondary : sinxos_palette_main(SINXOS_PALETTE_BLUE);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void apply_theme(sinxos_theme_t * th, sinxos_obj_t * obj)
{
    if(th->parent) apply_theme(th->parent, obj);
    if(th->apply_cb) th->apply_cb(th, obj);
}

static void apply_theme_recursion(sinxos_theme_t * th, sinxos_obj_t * obj)
{
    const sinxos_obj_class_t * original_class_p = obj->class_p;

    if(obj->class_p->base_class && obj->class_p->theme_inheritable == SINXOS_OBJ_CLASS_THEME_INHERITABLE_TRUE) {
        /*Apply the base class theme in obj*/
        obj->class_p = obj->class_p->base_class;

        /*apply the base first*/
        apply_theme_recursion(th, obj);
    }

    /*Restore the original class*/
    obj->class_p = original_class_p;

    apply_theme(th, obj);
}





struct _my_theme_t;
typedef struct _my_theme_t my_theme_t;

#define theme_def (*(my_theme_t **)(&SINXOS_GLOBAL_DEFAULT()->theme_default))

#define MODE_DARK 1
#define RADIUS_DEFAULT _SINXOS_DPX_CALC(theme->disp_dpi, theme->disp_size == DISP_LARGE ? 12 : 8)

/*SCREEN*/
#define LIGHT_COLOR_SCR        sinxos_palette_lighten(SINXOS_PALETTE_GREY, 4)
#define LIGHT_COLOR_CARD       sinxos_color_white()
#define LIGHT_COLOR_TEXT       sinxos_palette_darken(SINXOS_PALETTE_GREY, 4)
#define LIGHT_COLOR_GREY       sinxos_palette_lighten(SINXOS_PALETTE_GREY, 2)
#define DARK_COLOR_SCR         sinxos_get_color_from_hex(0x15171A)
#define DARK_COLOR_CARD        sinxos_get_color_from_hex(0x282b30)
#define DARK_COLOR_TEXT        sinxos_palette_lighten(SINXOS_PALETTE_GREY, 5)
#define DARK_COLOR_GREY        sinxos_get_color_from_hex(0x2f3237)

#define TRANSITION_TIME         CONFIG_TRANSITION_TIME
#define BORDER_WIDTH            _SINXOS_DPX_CALC(theme->disp_dpi, 2)
#define OUTLINE_WIDTH           _SINXOS_DPX_CALC(theme->disp_dpi, 3)

#define PAD_DEF     _SINXOS_DPX_CALC(theme->disp_dpi, theme->disp_size == DISP_LARGE ? 24 : theme->disp_size == DISP_MEDIUM ? 20 : 16)
#define PAD_SMALL   _SINXOS_DPX_CALC(theme->disp_dpi, theme->disp_size == DISP_LARGE ? 14 : theme->disp_size == DISP_MEDIUM ? 12 : 10)
#define PAD_TINY    _SINXOS_DPX_CALC(theme->disp_dpi, theme->disp_size == DISP_LARGE ? 8 : theme->disp_size == DISP_MEDIUM ? 6 : 2)

#define MARGIN_DEF PAD_DEF
#define MARGIN_SMALL PAD_SMALL
#define MARGIN_TINY PAD_TINY

/**********************
 *      TYPEDEFS
 **********************/
typedef struct {
    sinxos_style_t scr;
    sinxos_style_t scrollbar;
    sinxos_style_t scrollbar_scrolled;
    sinxos_style_t card;
    sinxos_style_t btn;

    /*Utility*/
    sinxos_style_t bg_color_primary;
    sinxos_style_t bg_color_primary_muted;
    sinxos_style_t bg_color_secondary;
    sinxos_style_t bg_color_secondary_muted;
    sinxos_style_t bg_color_grey;
    sinxos_style_t bg_color_white;
    sinxos_style_t pressed;
    sinxos_style_t disabled;
    
    sinxos_style_t pad_zero;
    sinxos_style_t pad_tiny;
    sinxos_style_t pad_small;
    sinxos_style_t pad_normal;
    sinxos_style_t pad_gap;

    sinxos_style_t margin_zero;
    sinxos_style_t margin_tiny;
    sinxos_style_t margin_small;
    sinxos_style_t margin_normal;

    sinxos_style_t line_space_large;
    sinxos_style_t text_align_center;
    sinxos_style_t outline_primary;
    sinxos_style_t outline_secondary;
    sinxos_style_t circle;
    sinxos_style_t no_radius;
    sinxos_style_t clip_corner;
#if CONFIG_GROW_ON_PRESS
    sinxos_style_t grow;
#endif
    sinxos_style_t transition_delayed;
    sinxos_style_t transition_normal;
    sinxos_style_t anim;
    sinxos_style_t anim_fast;

    /*Parts*/
    sinxos_style_t knob;

    // arc style
    sinxos_style_t arc_indic;
    sinxos_style_t arc_indic_primary;

#ifdef CONFIG_USE_CHART
    sinxos_style_t chart_series, chart_indic, chart_bg;
#endif

#ifdef CONFIG_USE_DROPDOWN
    sinxos_style_t dropdown_list;
#endif

#ifdef CONFIG_USE_CHECKBOX
    sinxos_style_t cb_marker, cb_marker_checked;
#endif

    sinxos_style_t switch_knob;

    sinxos_style_t line;

#ifdef CONFIG_USE_TABLE
    sinxos_style_t table_cell;
#endif

#ifdef CONFIG_USE_INPUT
    sinxos_style_t ta_cursor, ta_placeholder;
#endif

#ifdef CONFIG_USE_CALENDAR
    sinxos_style_t calendar_btnm_bg, calendar_btnm_day, calendar_header;
#endif

#ifdef CONFIG_USE_MENU
    sinxos_style_t menu_bg, menu_cont, menu_sidebar_cont, menu_main_cont, menu_page, menu_header_cont, menu_header_btn,
               menu_section, menu_pressed, menu_separator;
#endif

#ifdef CONFIG_USE_MSGBOX
    sinxos_style_t msgbox_backdrop_bg;
#endif

#ifdef CONFIG_USE_KEYBOARD
    sinxos_style_t keyboard_button_bg;
#endif

#ifdef CONFIG_USE_LIST
    sinxos_style_t list_bg, list_btn, list_item_grow;
#endif

#ifdef CONFIG_USE_TABVIEW
    sinxos_style_t tab_bg_focus, tab_btn;
#endif

#ifdef CONFIG_USE_SCALE
    sinxos_style_t scale;
#endif
} my_theme_styles_t;

typedef enum {
    DISP_SMALL = 3,
    DISP_MEDIUM = 2,
    DISP_LARGE = 1,
} disp_size_t;

struct _my_theme_t {
    sinxos_theme_t base;
    disp_size_t disp_size;
    int32_t disp_dpi;
    sinxos_color_t color_scr;
    sinxos_color_t color_text;
    sinxos_color_t color_card;
    sinxos_color_t color_grey;
    bool inited;
    my_theme_styles_t styles;

    sinxos_color_filter_dsc_t dark_filter;
    sinxos_color_filter_dsc_t grey_filter;

#if CONFIG_TRANSITION_TIME
    sinxos_style_transition_dsc_t trans_delayed;
    sinxos_style_transition_dsc_t trans_normal;
#endif
};

static void theme_apply(sinxos_theme_t * th, sinxos_obj_t * obj);
static void style_init_reset(sinxos_style_t * style);

static sinxos_color_t dark_color_filter_cb(const sinxos_color_filter_dsc_t * f, sinxos_color_t c, sinxos_opa_t opa)
{
    return sinxos_color_darken(c, opa);
}

static sinxos_color_t grey_filter_cb(const sinxos_color_filter_dsc_t * f, sinxos_color_t color, sinxos_opa_t opa)
{
    if(theme_def->base.flags & MODE_DARK) return sinxos_color_mix(sinxos_palette_darken(SINXOS_PALETTE_GREY, 2), color, opa);
    else return sinxos_color_mix(sinxos_palette_lighten(SINXOS_PALETTE_GREY, 2), color, opa);
}

static void style_init(my_theme_t * theme)
{
#if TRANSITION_TIME
    static const sinxos_style_prop_t trans_props[] = {
        SINXOS_STYLE_BG_OPA, SINXOS_STYLE_BG_COLOR,
        SINXOS_STYLE_TRANSFORM_WIDTH, SINXOS_STYLE_TRANSFORM_HEIGHT,
        SINXOS_STYLE_TRANSLATE_Y, SINXOS_STYLE_TRANSLATE_X,
        SINXOS_STYLE_TRANSFORM_ROTATION,
        SINXOS_STYLE_TRANSFORM_SCALE_X, SINXOS_STYLE_TRANSFORM_SCALE_Y,
        SINXOS_STYLE_COLOR_FILTER_OPA, SINXOS_STYLE_COLOR_FILTER_DSC,
        0
    };
#endif

    theme->color_scr = theme->base.flags & MODE_DARK ? DARK_COLOR_SCR : LIGHT_COLOR_SCR;
    theme->color_text = theme->base.flags & MODE_DARK ? DARK_COLOR_TEXT : LIGHT_COLOR_TEXT;
    theme->color_card = theme->base.flags & MODE_DARK ? DARK_COLOR_CARD : LIGHT_COLOR_CARD;
    theme->color_grey = theme->base.flags & MODE_DARK ? DARK_COLOR_GREY : LIGHT_COLOR_GREY;

    style_init_reset(&theme->styles.transition_delayed);
    style_init_reset(&theme->styles.transition_normal);

#if TRANSITION_TIME
    sinxos_style_transition_dsc_init(&theme->trans_delayed, trans_props, sinxos_anim_path_linear, TRANSITION_TIME, 70, NULL);
    sinxos_style_transition_dsc_init(&theme->trans_normal, trans_props, sinxos_anim_path_linear, TRANSITION_TIME, 0, NULL);

    sinxos_style_set_transition(&theme->styles.transition_delayed,
                            &theme->trans_delayed); /*Go back to default state with delay*/

    sinxos_style_set_transition(&theme->styles.transition_normal, &theme->trans_normal); /*Go back to default state with delay*/
#endif

    style_init_reset(&theme->styles.scrollbar);
    sinxos_color_t sb_color = (theme->base.flags & MODE_DARK) ? sinxos_palette_darken(SINXOS_PALETTE_GREY, 2) : sinxos_palette_main(SINXOS_PALETTE_GREY);
    sinxos_style_set_bg_color(&theme->styles.scrollbar, sb_color);

    sinxos_style_set_radius(&theme->styles.scrollbar, SINXOS_RADIUS_CIRCLE);
    sinxos_style_set_pad_all(&theme->styles.scrollbar, _SINXOS_DPX_CALC(theme->disp_dpi, 7));
    sinxos_style_set_width(&theme->styles.scrollbar,  _SINXOS_DPX_CALC(theme->disp_dpi, 5));
    sinxos_style_set_bg_opa(&theme->styles.scrollbar,  SINXOS_OPA_40);

    // char* css_scrollbar = "{"
    //                 "radius:0x7FFF;"
    //             "}";
    // sinxos_css_node* node = sinxos_style_create_from_css(css_scrollbar);
    // theme->styles.scrollbar = *(node->style);


#if TRANSITION_TIME
    sinxos_style_set_transition(&theme->styles.scrollbar, &theme->trans_normal);
#endif

    style_init_reset(&theme->styles.scrollbar_scrolled);
    sinxos_style_set_bg_opa(&theme->styles.scrollbar_scrolled,  SINXOS_OPA_COVER);

    style_init_reset(&theme->styles.scr);
    sinxos_style_set_bg_opa(&theme->styles.scr, SINXOS_OPA_COVER);
    sinxos_style_set_bg_color(&theme->styles.scr, theme->color_scr);
    sinxos_style_set_text_color(&theme->styles.scr, theme->color_text);
    sinxos_style_set_text_font(&theme->styles.scr, theme->base.font_normal);
    sinxos_style_set_pad_row(&theme->styles.scr, PAD_SMALL);
    sinxos_style_set_pad_column(&theme->styles.scr, PAD_SMALL);

    style_init_reset(&theme->styles.card);
    sinxos_style_set_radius(&theme->styles.card, RADIUS_DEFAULT);
    sinxos_style_set_bg_opa(&theme->styles.card, SINXOS_OPA_COVER);
    sinxos_style_set_bg_color(&theme->styles.card, theme->color_card);
    sinxos_style_set_border_color(&theme->styles.card, theme->color_grey);
    sinxos_style_set_border_width(&theme->styles.card, BORDER_WIDTH);
    sinxos_style_set_border_post(&theme->styles.card, true);
    sinxos_style_set_text_color(&theme->styles.card, theme->color_text);
    sinxos_style_set_pad_all(&theme->styles.card, PAD_DEF);
    sinxos_style_set_pad_row(&theme->styles.card, PAD_SMALL);
    sinxos_style_set_pad_column(&theme->styles.card, PAD_SMALL);
    sinxos_style_set_line_color(&theme->styles.card, sinxos_palette_main(SINXOS_PALETTE_GREY));
    sinxos_style_set_line_width(&theme->styles.card, _SINXOS_DPX_CALC(theme->disp_dpi, 1));

    style_init_reset(&theme->styles.outline_primary);
    sinxos_style_set_outline_color(&theme->styles.outline_primary, theme->base.color_primary);
    sinxos_style_set_outline_width(&theme->styles.outline_primary, OUTLINE_WIDTH);
    sinxos_style_set_outline_pad(&theme->styles.outline_primary, OUTLINE_WIDTH);
    sinxos_style_set_outline_opa(&theme->styles.outline_primary, SINXOS_OPA_50);

    style_init_reset(&theme->styles.outline_secondary);
    sinxos_style_set_outline_color(&theme->styles.outline_secondary, theme->base.color_secondary);
    sinxos_style_set_outline_width(&theme->styles.outline_secondary, OUTLINE_WIDTH);
    sinxos_style_set_outline_opa(&theme->styles.outline_secondary, SINXOS_OPA_50);

    style_init_reset(&theme->styles.btn);
    sinxos_style_set_radius(&theme->styles.btn,
                        _SINXOS_DPX_CALC(theme->disp_dpi, theme->disp_size == DISP_LARGE ? 16 : theme->disp_size == DISP_MEDIUM ? 12 : 8));
    sinxos_style_set_bg_opa(&theme->styles.btn, SINXOS_OPA_COVER);
    sinxos_style_set_bg_color(&theme->styles.btn, theme->color_grey);
    if(!(theme->base.flags & MODE_DARK)) {
        sinxos_style_set_shadow_color(&theme->styles.btn, sinxos_palette_main(SINXOS_PALETTE_GREY));
        sinxos_style_set_shadow_width(&theme->styles.btn, SINXOS_DPX(3));
        sinxos_style_set_shadow_opa(&theme->styles.btn, SINXOS_OPA_50);
        sinxos_style_set_shadow_offset_y(&theme->styles.btn, _SINXOS_DPX_CALC(theme->disp_dpi, SINXOS_DPX(4)));
    }
    sinxos_style_set_text_color(&theme->styles.btn, theme->color_text);
    sinxos_style_set_pad_hor(&theme->styles.btn, PAD_DEF);
    sinxos_style_set_pad_ver(&theme->styles.btn, PAD_SMALL);
    sinxos_style_set_pad_column(&theme->styles.btn, _SINXOS_DPX_CALC(theme->disp_dpi, 5));
    sinxos_style_set_pad_row(&theme->styles.btn, _SINXOS_DPX_CALC(theme->disp_dpi, 5));

    sinxos_color_filter_dsc_init(&theme->dark_filter, dark_color_filter_cb);
    sinxos_color_filter_dsc_init(&theme->grey_filter, grey_filter_cb);

    style_init_reset(&theme->styles.pressed);
    sinxos_style_set_color_filter_dsc(&theme->styles.pressed, &theme->dark_filter);
    sinxos_style_set_color_filter_opa(&theme->styles.pressed, 35);

    style_init_reset(&theme->styles.disabled);
    sinxos_style_set_color_filter_dsc(&theme->styles.disabled, &theme->grey_filter);
    sinxos_style_set_color_filter_opa(&theme->styles.disabled, SINXOS_OPA_50);

    style_init_reset(&theme->styles.clip_corner);
    sinxos_style_set_clip_corner(&theme->styles.clip_corner, true);
    sinxos_style_set_border_post(&theme->styles.clip_corner, true);

    style_init_reset(&theme->styles.pad_normal);
    sinxos_style_set_pad_all(&theme->styles.pad_normal, PAD_DEF);
    sinxos_style_set_pad_row(&theme->styles.pad_normal, PAD_DEF);
    sinxos_style_set_pad_column(&theme->styles.pad_normal, PAD_DEF);

    style_init_reset(&theme->styles.margin_normal);
    sinxos_style_set_pad_all(&theme->styles.margin_normal, MARGIN_DEF);
    sinxos_style_set_pad_row(&theme->styles.margin_normal, MARGIN_DEF);
    sinxos_style_set_pad_column(&theme->styles.margin_normal, MARGIN_DEF);

    style_init_reset(&theme->styles.pad_small);
    sinxos_style_set_pad_all(&theme->styles.pad_small, PAD_SMALL);
    sinxos_style_set_pad_gap(&theme->styles.pad_small, PAD_SMALL);

    style_init_reset(&theme->styles.margin_small);
    sinxos_style_set_margin_top(&theme->styles.margin_small, MARGIN_SMALL);
    sinxos_style_set_margin_bottom(&theme->styles.margin_small, MARGIN_SMALL);
    sinxos_style_set_margin_left(&theme->styles.margin_small, MARGIN_SMALL);
    sinxos_style_set_margin_right(&theme->styles.margin_small, MARGIN_SMALL);

    style_init_reset(&theme->styles.pad_gap);
    sinxos_style_set_pad_row(&theme->styles.pad_gap, _SINXOS_DPX_CALC(theme->disp_dpi, 10));
    sinxos_style_set_pad_column(&theme->styles.pad_gap, _SINXOS_DPX_CALC(theme->disp_dpi, 10));

    style_init_reset(&theme->styles.line_space_large);
    sinxos_style_set_text_line_space(&theme->styles.line_space_large, _SINXOS_DPX_CALC(theme->disp_dpi, 20));

    style_init_reset(&theme->styles.text_align_center);
    sinxos_style_set_text_align(&theme->styles.text_align_center, SINXOS_TEXT_ALIGN_CENTER);

    style_init_reset(&theme->styles.pad_zero);
    sinxos_style_set_pad_all(&theme->styles.pad_zero, 0);
    sinxos_style_set_pad_row(&theme->styles.pad_zero, 0);
    sinxos_style_set_pad_column(&theme->styles.pad_zero, 0);

    style_init_reset(&theme->styles.margin_zero);
    sinxos_style_set_margin_top(&theme->styles.margin_zero, 0);
    sinxos_style_set_margin_bottom(&theme->styles.margin_zero, 0);
    sinxos_style_set_margin_left(&theme->styles.margin_zero, 0);
    sinxos_style_set_margin_right(&theme->styles.margin_zero, 0);

    style_init_reset(&theme->styles.pad_tiny);
    sinxos_style_set_pad_all(&theme->styles.pad_tiny, PAD_TINY);
    sinxos_style_set_pad_row(&theme->styles.pad_tiny, PAD_TINY);
    sinxos_style_set_pad_column(&theme->styles.pad_tiny, PAD_TINY);

    style_init_reset(&theme->styles.margin_tiny);
    sinxos_style_set_margin_top(&theme->styles.margin_tiny, MARGIN_TINY);
    sinxos_style_set_margin_bottom(&theme->styles.margin_tiny, MARGIN_TINY);
    sinxos_style_set_margin_left(&theme->styles.margin_tiny, MARGIN_TINY);
    sinxos_style_set_margin_right(&theme->styles.margin_tiny, MARGIN_TINY);

    style_init_reset(&theme->styles.bg_color_primary);
    sinxos_style_set_bg_color(&theme->styles.bg_color_primary, theme->base.color_primary);
    sinxos_style_set_text_color(&theme->styles.bg_color_primary, sinxos_color_white());
    sinxos_style_set_bg_opa(&theme->styles.bg_color_primary, SINXOS_OPA_COVER);

    style_init_reset(&theme->styles.bg_color_primary_muted);
    sinxos_style_set_bg_color(&theme->styles.bg_color_primary_muted, theme->base.color_primary);
    sinxos_style_set_text_color(&theme->styles.bg_color_primary_muted, theme->base.color_primary);
    sinxos_style_set_bg_opa(&theme->styles.bg_color_primary_muted, SINXOS_OPA_20);

    style_init_reset(&theme->styles.bg_color_secondary);
    sinxos_style_set_bg_color(&theme->styles.bg_color_secondary, theme->base.color_secondary);
    sinxos_style_set_text_color(&theme->styles.bg_color_secondary, sinxos_color_white());
    sinxos_style_set_bg_opa(&theme->styles.bg_color_secondary, SINXOS_OPA_COVER);

    style_init_reset(&theme->styles.bg_color_secondary_muted);
    sinxos_style_set_bg_color(&theme->styles.bg_color_secondary_muted, theme->base.color_secondary);
    sinxos_style_set_text_color(&theme->styles.bg_color_secondary_muted, theme->base.color_secondary);
    sinxos_style_set_bg_opa(&theme->styles.bg_color_secondary_muted, SINXOS_OPA_20);

    style_init_reset(&theme->styles.bg_color_grey);
    sinxos_style_set_bg_color(&theme->styles.bg_color_grey, theme->color_grey);
    sinxos_style_set_bg_opa(&theme->styles.bg_color_grey, SINXOS_OPA_COVER);
    sinxos_style_set_text_color(&theme->styles.bg_color_grey, theme->color_text);

    style_init_reset(&theme->styles.bg_color_white);
    sinxos_style_set_bg_color(&theme->styles.bg_color_white, theme->color_card);
    sinxos_style_set_bg_opa(&theme->styles.bg_color_white, SINXOS_OPA_COVER);
    sinxos_style_set_text_color(&theme->styles.bg_color_white, theme->color_text);

    style_init_reset(&theme->styles.circle);
    sinxos_style_set_radius(&theme->styles.circle, SINXOS_RADIUS_CIRCLE);

    style_init_reset(&theme->styles.no_radius);
    sinxos_style_set_radius(&theme->styles.no_radius, 0);

#if CONFIG_GROW_ON_PRESS
    style_init_reset(&theme->styles.grow);
    sinxos_style_set_transform_width(&theme->styles.grow, _SINXOS_DPX_CALC(theme->disp_dpi, 3));
    sinxos_style_set_transform_height(&theme->styles.grow, _SINXOS_DPX_CALC(theme->disp_dpi, 3));
#endif

    style_init_reset(&theme->styles.knob);
    sinxos_style_set_bg_color(&theme->styles.knob, theme->base.color_primary);
    sinxos_style_set_bg_opa(&theme->styles.knob, SINXOS_OPA_COVER);
    sinxos_style_set_pad_all(&theme->styles.knob, _SINXOS_DPX_CALC(theme->disp_dpi, 6));
    sinxos_style_set_radius(&theme->styles.knob, SINXOS_RADIUS_CIRCLE);

    style_init_reset(&theme->styles.anim);
    sinxos_style_set_anim_duration(&theme->styles.anim, 200);

    style_init_reset(&theme->styles.anim_fast);
    sinxos_style_set_anim_duration(&theme->styles.anim_fast, 120);

    // arc theme
    style_init_reset(&theme->styles.arc_indic);
    sinxos_style_set_arc_color(&theme->styles.arc_indic, theme->color_grey);
    sinxos_style_set_arc_width(&theme->styles.arc_indic, _SINXOS_DPX_CALC(theme->disp_dpi, 15));
    sinxos_style_set_arc_rounded(&theme->styles.arc_indic, true);

    style_init_reset(&theme->styles.arc_indic_primary);
    sinxos_style_set_arc_color(&theme->styles.arc_indic_primary, theme->base.color_primary);

#ifdef CONFIG_USE_DROPDOWN
    style_init_reset(&theme->styles.dropdown_list);
    sinxos_style_set_max_height(&theme->styles.dropdown_list, CONFIG_DPI * 2);
#endif
#ifdef CONFIG_USE_CHECKBOX
    style_init_reset(&theme->styles.cb_marker);
    sinxos_style_set_pad_all(&theme->styles.cb_marker, _SINXOS_DPX_CALC(theme->disp_dpi, 3));
    sinxos_style_set_border_width(&theme->styles.cb_marker, BORDER_WIDTH);
    sinxos_style_set_border_color(&theme->styles.cb_marker, theme->base.color_primary);
    sinxos_style_set_bg_color(&theme->styles.cb_marker, theme->color_card);
    sinxos_style_set_bg_opa(&theme->styles.cb_marker, SINXOS_OPA_COVER);
    sinxos_style_set_radius(&theme->styles.cb_marker, RADIUS_DEFAULT / 2);

    style_init_reset(&theme->styles.cb_marker_checked);
    sinxos_style_set_bg_image_src(&theme->styles.cb_marker_checked, SINXOS_SYMBOL_OK);
    sinxos_style_set_text_color(&theme->styles.cb_marker_checked, sinxos_color_white());
    sinxos_style_set_text_font(&theme->styles.cb_marker_checked, theme->base.font_small);
#endif

    // switch theme
    style_init_reset(&theme->styles.switch_knob);
    sinxos_style_set_pad_all(&theme->styles.switch_knob, - _SINXOS_DPX_CALC(theme->disp_dpi, 4));
    sinxos_style_set_bg_color(&theme->styles.switch_knob, sinxos_color_white());

    // line theme
    style_init_reset(&theme->styles.line);
    sinxos_style_set_line_width(&theme->styles.line, 1);
    sinxos_style_set_line_color(&theme->styles.line, theme->color_text);

#ifdef CONFIG_USE_CHART
    style_init_reset(&theme->styles.chart_bg);
    sinxos_style_set_border_post(&theme->styles.chart_bg, false);
    sinxos_style_set_pad_column(&theme->styles.chart_bg, _SINXOS_DPX_CALC(theme->disp_dpi, 10));
    sinxos_style_set_line_color(&theme->styles.chart_bg, theme->color_grey);

    style_init_reset(&theme->styles.chart_series);
    sinxos_style_set_line_width(&theme->styles.chart_series, _SINXOS_DPX_CALC(theme->disp_dpi, 3));
    sinxos_style_set_radius(&theme->styles.chart_series, _SINXOS_DPX_CALC(theme->disp_dpi, 3));

    int32_t chart_size = _SINXOS_DPX_CALC(theme->disp_dpi, 8);
    sinxos_style_set_size(&theme->styles.chart_series, chart_size, chart_size);
    sinxos_style_set_pad_column(&theme->styles.chart_series, _SINXOS_DPX_CALC(theme->disp_dpi, 2));

    style_init_reset(&theme->styles.chart_indic);
    sinxos_style_set_radius(&theme->styles.chart_indic, SINXOS_RADIUS_CIRCLE);
    sinxos_style_set_size(&theme->styles.chart_indic, chart_size, chart_size);
    sinxos_style_set_bg_color(&theme->styles.chart_indic, theme->base.color_primary);
    sinxos_style_set_bg_opa(&theme->styles.chart_indic, SINXOS_OPA_COVER);
#endif

#ifdef CONFIG_USE_MENU
    style_init_reset(&theme->styles.menu_bg);
    sinxos_style_set_pad_all(&theme->styles.menu_bg, 0);
    sinxos_style_set_pad_gap(&theme->styles.menu_bg, 0);
    sinxos_style_set_radius(&theme->styles.menu_bg, 0);
    sinxos_style_set_clip_corner(&theme->styles.menu_bg, true);
    sinxos_style_set_border_side(&theme->styles.menu_bg, SINXOS_BORDER_SIDE_NONE);

    style_init_reset(&theme->styles.menu_section);
    sinxos_style_set_radius(&theme->styles.menu_section, RADIUS_DEFAULT);
    sinxos_style_set_clip_corner(&theme->styles.menu_section, true);
    sinxos_style_set_bg_opa(&theme->styles.menu_section, SINXOS_OPA_COVER);
    sinxos_style_set_bg_color(&theme->styles.menu_section, theme->color_card);
    sinxos_style_set_text_color(&theme->styles.menu_section, theme->color_text);

    style_init_reset(&theme->styles.menu_cont);
    sinxos_style_set_pad_hor(&theme->styles.menu_cont, PAD_SMALL);
    sinxos_style_set_pad_ver(&theme->styles.menu_cont, PAD_SMALL);
    sinxos_style_set_pad_gap(&theme->styles.menu_cont, PAD_SMALL);
    sinxos_style_set_border_width(&theme->styles.menu_cont, _SINXOS_DPX_CALC(theme->disp_dpi, 1));
    sinxos_style_set_border_opa(&theme->styles.menu_cont, SINXOS_OPA_10);
    sinxos_style_set_border_color(&theme->styles.menu_cont, theme->color_text);
    sinxos_style_set_border_side(&theme->styles.menu_cont, SINXOS_BORDER_SIDE_NONE);

    style_init_reset(&theme->styles.menu_sidebar_cont);
    sinxos_style_set_pad_all(&theme->styles.menu_sidebar_cont, 0);
    sinxos_style_set_pad_gap(&theme->styles.menu_sidebar_cont, 0);
    sinxos_style_set_border_width(&theme->styles.menu_sidebar_cont, _SINXOS_DPX_CALC(theme->disp_dpi, 1));
    sinxos_style_set_border_opa(&theme->styles.menu_sidebar_cont, SINXOS_OPA_10);
    sinxos_style_set_border_color(&theme->styles.menu_sidebar_cont, theme->color_text);
    sinxos_style_set_border_side(&theme->styles.menu_sidebar_cont, SINXOS_BORDER_SIDE_RIGHT);

    style_init_reset(&theme->styles.menu_main_cont);
    sinxos_style_set_pad_all(&theme->styles.menu_main_cont, 0);
    sinxos_style_set_pad_gap(&theme->styles.menu_main_cont, 0);

    style_init_reset(&theme->styles.menu_header_cont);
    sinxos_style_set_pad_hor(&theme->styles.menu_header_cont, PAD_SMALL);
    sinxos_style_set_pad_ver(&theme->styles.menu_header_cont, PAD_TINY);
    sinxos_style_set_pad_gap(&theme->styles.menu_header_cont, PAD_SMALL);

    style_init_reset(&theme->styles.menu_header_btn);
    sinxos_style_set_pad_hor(&theme->styles.menu_header_btn, PAD_TINY);
    sinxos_style_set_pad_ver(&theme->styles.menu_header_btn, PAD_TINY);
    sinxos_style_set_shadow_opa(&theme->styles.menu_header_btn, SINXOS_OPA_TRANSP);
    sinxos_style_set_bg_opa(&theme->styles.menu_header_btn, SINXOS_OPA_TRANSP);
    sinxos_style_set_text_color(&theme->styles.menu_header_btn, theme->color_text);

    style_init_reset(&theme->styles.menu_page);
    sinxos_style_set_pad_hor(&theme->styles.menu_page, 0);
    sinxos_style_set_pad_gap(&theme->styles.menu_page, 0);

    style_init_reset(&theme->styles.menu_pressed);
    sinxos_style_set_bg_opa(&theme->styles.menu_pressed, SINXOS_OPA_20);
    sinxos_style_set_bg_color(&theme->styles.menu_pressed, sinxos_palette_main(SINXOS_PALETTE_GREY));

    style_init_reset(&theme->styles.menu_separator);
    sinxos_style_set_bg_opa(&theme->styles.menu_separator, SINXOS_OPA_TRANSP);
    sinxos_style_set_pad_ver(&theme->styles.menu_separator, PAD_TINY);
#endif

#ifdef CONFIG_USE_TABLE
    style_init_reset(&theme->styles.table_cell);
    sinxos_style_set_border_width(&theme->styles.table_cell, _SINXOS_DPX_CALC(theme->disp_dpi, 1));
    sinxos_style_set_border_color(&theme->styles.table_cell, theme->color_grey);
    sinxos_style_set_border_side(&theme->styles.table_cell, SINXOS_BORDER_SIDE_TOP | SINXOS_BORDER_SIDE_BOTTOM);
#endif

#ifdef CONFIG_USE_INPUT
    style_init_reset(&theme->styles.ta_cursor);
    sinxos_style_set_border_color(&theme->styles.ta_cursor, theme->color_text);
    sinxos_style_set_border_width(&theme->styles.ta_cursor, _SINXOS_DPX_CALC(theme->disp_dpi, 2));
    sinxos_style_set_pad_left(&theme->styles.ta_cursor, - _SINXOS_DPX_CALC(theme->disp_dpi, 1));
    sinxos_style_set_border_side(&theme->styles.ta_cursor, SINXOS_BORDER_SIDE_LEFT);
    sinxos_style_set_anim_duration(&theme->styles.ta_cursor, 400);

    style_init_reset(&theme->styles.ta_placeholder);
    sinxos_style_set_text_color(&theme->styles.ta_placeholder,
                            (theme->base.flags & MODE_DARK) ? sinxos_palette_darken(SINXOS_PALETTE_GREY,
                                                                                2) : sinxos_palette_lighten(SINXOS_PALETTE_GREY, 1));
#endif

#ifdef CONFIG_USE_CALENDAR
    style_init_reset(&theme->styles.calendar_btnm_bg);
    sinxos_style_set_pad_all(&theme->styles.calendar_btnm_bg, PAD_SMALL);
    sinxos_style_set_pad_gap(&theme->styles.calendar_btnm_bg, PAD_SMALL / 2);

    style_init_reset(&theme->styles.calendar_btnm_day);
    sinxos_style_set_border_width(&theme->styles.calendar_btnm_day, _SINXOS_DPX_CALC(theme->disp_dpi, 1));
    sinxos_style_set_border_color(&theme->styles.calendar_btnm_day, theme->color_grey);
    sinxos_style_set_bg_color(&theme->styles.calendar_btnm_day, theme->color_card);
    sinxos_style_set_bg_opa(&theme->styles.calendar_btnm_day, SINXOS_OPA_20);

    style_init_reset(&theme->styles.calendar_header);
    sinxos_style_set_pad_hor(&theme->styles.calendar_header, PAD_SMALL);
    sinxos_style_set_pad_top(&theme->styles.calendar_header, PAD_SMALL);
    sinxos_style_set_pad_bottom(&theme->styles.calendar_header, PAD_TINY);
    sinxos_style_set_pad_gap(&theme->styles.calendar_header, PAD_SMALL);
#endif

#ifdef CONFIG_USE_MSGBOX
    style_init_reset(&theme->styles.msgbox_backdrop_bg);
    sinxos_style_set_bg_color(&theme->styles.msgbox_backdrop_bg, sinxos_palette_main(SINXOS_PALETTE_GREY));
    sinxos_style_set_bg_opa(&theme->styles.msgbox_backdrop_bg, SINXOS_OPA_50);
#endif
#ifdef CONFIG_USE_KEYBOARD
    style_init_reset(&theme->styles.keyboard_button_bg);
    sinxos_style_set_shadow_width(&theme->styles.keyboard_button_bg, 0);
    sinxos_style_set_radius(&theme->styles.keyboard_button_bg,
                        theme->disp_size == DISP_SMALL ? RADIUS_DEFAULT / 2 : RADIUS_DEFAULT);
#endif

#ifdef CONFIG_USE_TABVIEW
    style_init_reset(&theme->styles.tab_btn);
    sinxos_style_set_border_color(&theme->styles.tab_btn, theme->base.color_primary);
    sinxos_style_set_border_width(&theme->styles.tab_btn, BORDER_WIDTH * 2);
    sinxos_style_set_border_side(&theme->styles.tab_btn, SINXOS_BORDER_SIDE_BOTTOM);
    sinxos_style_set_pad_top(&theme->styles.tab_btn, BORDER_WIDTH * 2);

    style_init_reset(&theme->styles.tab_bg_focus);
    sinxos_style_set_outline_pad(&theme->styles.tab_bg_focus, -BORDER_WIDTH);
#endif

#ifdef CONFIG_USE_LIST
    style_init_reset(&theme->styles.list_bg);
    sinxos_style_set_pad_hor(&theme->styles.list_bg, PAD_DEF);
    sinxos_style_set_pad_ver(&theme->styles.list_bg, 0);
    sinxos_style_set_pad_gap(&theme->styles.list_bg, 0);
    sinxos_style_set_clip_corner(&theme->styles.list_bg, true);

    style_init_reset(&theme->styles.list_btn);
    sinxos_style_set_border_color(&theme->styles.list_btn, theme->color_grey);
    sinxos_style_set_border_side(&theme->styles.list_btn, SINXOS_BORDER_SIDE_BOTTOM);
    sinxos_style_set_pad_all(&theme->styles.list_btn, PAD_SMALL);
    sinxos_style_set_pad_column(&theme->styles.list_btn, PAD_SMALL);
    // sinxos_style_set_border_width(&theme->styles.list_btn, _SINXOS_DPX_CALC(theme->disp_dpi, 1));
    sinxos_style_set_border_width(&theme->styles.list_btn, 0);

    style_init_reset(&theme->styles.list_item_grow);
    sinxos_style_set_transform_width(&theme->styles.list_item_grow, PAD_DEF);
#endif

#ifdef CONFIG_USE_SCALE
    style_init_reset(&theme->styles.scale);
    sinxos_style_set_line_color(&theme->styles.scale, theme->color_text);
    sinxos_style_set_line_width(&theme->styles.scale, SINXOS_DPX(2));
    sinxos_style_set_arc_color(&theme->styles.scale, theme->color_text);
    sinxos_style_set_arc_width(&theme->styles.scale, SINXOS_DPX(2));
#endif
}

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

sinxos_theme_t * sinxos_theme_default_init(sinxos_display_t * disp, sinxos_color_t color_primary, sinxos_color_t color_secondary, bool dark,
                                   const sinxos_font_t * font)
{
    /*This trick is required only to avoid the garbage collection of
     *styles' data if sinxos is used in a binding (e.g. Micropython)
     *In a general case styles could be in a simple `static sinxos_style_t my_style...` variables*/

    if(!sinxos_theme_default_is_inited()) {
        theme_def = calloc(1, sizeof(my_theme_t));
    }

    my_theme_t * theme = theme_def;

    sinxos_display_t * new_disp = disp == NULL ? sinxos_display_get_default() : disp;
    int32_t new_dpi = sinxos_display_get_dpi(new_disp);
    int32_t hor_res = sinxos_display_get_horizontal_resolution(new_disp);
    disp_size_t new_size;

    if(hor_res <= 320) new_size = DISP_SMALL;
    else if(hor_res < 720) new_size = DISP_MEDIUM;
    else new_size = DISP_LARGE;

    /* check theme information whether will change or not*/
    if(theme->inited && theme->disp_dpi == new_dpi &&
       theme->disp_size == new_size &&
       sinxos_color_eq(theme->base.color_primary, color_primary) &&
       sinxos_color_eq(theme->base.color_secondary, color_secondary) &&
       (theme->base.flags == dark ? MODE_DARK : 0) &&
       theme->base.font_small == font) {
        return (sinxos_theme_t *) theme;

    }

    theme->disp_size = new_size;
    theme->disp_dpi = new_dpi;
    theme->base.disp = new_disp;
    theme->base.color_primary = color_primary;
    theme->base.color_secondary = color_secondary;
    theme->base.font_small = font;
    theme->base.font_normal = font;
    theme->base.font_large = font;
    theme->base.apply_cb = theme_apply;
    theme->base.flags = dark ? MODE_DARK : 0;

    style_init(theme);

    if(disp == NULL || sinxos_display_get_theme(disp) == (sinxos_theme_t *)theme) sinxos_obj_report_style_change(NULL);

    theme->inited = true;

    return (sinxos_theme_t *) theme;
}

void sinxos_theme_default_deinit(void)
{
    my_theme_t * theme = theme_def;
    if(theme) {
        if(theme->inited) {
            sinxos_style_t * theme_styles = (sinxos_style_t *)(&(theme->styles));
            uint32_t i;
            for(i = 0; i < sizeof(my_theme_styles_t) / sizeof(sinxos_style_t); i++) {
                sinxos_style_reset(theme_styles + i);
            }

        }
        free(theme_def);
        theme_def = NULL;
    }
}

sinxos_theme_t * sinxos_theme_default_get(void)
{
    if(!sinxos_theme_default_is_inited()) {
        return NULL;
    }

    return (sinxos_theme_t *)theme_def;
}

bool sinxos_theme_default_is_inited(void)
{
    my_theme_t * theme = theme_def;
    if(theme == NULL) return false;
    return theme->inited;
}

static void theme_apply(sinxos_theme_t * th, sinxos_obj_t * obj)
{
    my_theme_t * theme = theme_def;

    if(sinxos_obj_get_parent(obj) == NULL) {
        sinxos_obj_add_style(obj, &theme->styles.scr, 0);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar, SINXOS_PART_SCROLLBAR);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar_scrolled, SINXOS_PART_SCROLLBAR | SINXOS_STATE_SCROLLED);
        return;
    }

    if(sinxos_obj_check_type(obj, &sinxos_obj_class)) {
#ifdef CONFIG_USE_TABVIEW
        sinxos_obj_t * parent = sinxos_obj_get_parent(obj);
        /*Tabview content area*/
        if(parent && sinxos_obj_check_type(parent, &sinxos_tablist_class) && sinxos_obj_get_index(obj) == 1) {
            return;
        }
        /*Tabview button container*/
        else if(sinxos_obj_check_type(parent, &sinxos_tablist_class) && sinxos_obj_get_index(obj) == 0) {
            sinxos_obj_add_style(obj, &theme->styles.bg_color_white, 0);
            sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_STATE_FOCUS_KEY);
            sinxos_obj_add_style(obj, &theme->styles.tab_bg_focus, SINXOS_STATE_FOCUS_KEY);
            return;
        }
        /*Tabview pages*/
        else if(parent && sinxos_obj_check_type(sinxos_obj_get_parent(parent), &sinxos_tablist_class)) {
            sinxos_obj_add_style(obj, &theme->styles.pad_normal, 0);
            sinxos_obj_add_style(obj, &theme->styles.scrollbar, SINXOS_PART_SCROLLBAR);
            sinxos_obj_add_style(obj, &theme->styles.scrollbar_scrolled, SINXOS_PART_SCROLLBAR | SINXOS_STATE_SCROLLED);
            return;
        }
#endif

#ifdef CONFIG_USE_WIN
        /*Header*/
        if(sinxos_obj_get_index(obj) == 0 && sinxos_obj_check_type(sinxos_obj_get_parent(obj), &sinxos_win_class)) {
            sinxos_obj_add_style(obj, &theme->styles.bg_color_grey, 0);
            sinxos_obj_add_style(obj, &theme->styles.pad_tiny, 0);
            return;
        }
        /*Content*/
        else if(sinxos_obj_get_index(obj) == 1 && sinxos_obj_check_type(sinxos_obj_get_parent(obj), &sinxos_win_class)) {
            sinxos_obj_add_style(obj, &theme->styles.scr, 0);
            sinxos_obj_add_style(obj, &theme->styles.pad_normal, 0);
            sinxos_obj_add_style(obj, &theme->styles.scrollbar, SINXOS_PART_SCROLLBAR);
            sinxos_obj_add_style(obj, &theme->styles.scrollbar_scrolled, SINXOS_PART_SCROLLBAR | SINXOS_STATE_SCROLLED);
            return;
        }
#endif

#ifdef CONFIG_USE_CALENDAR
        if(sinxos_obj_check_type(sinxos_obj_get_parent(obj), &sinxos_calendar_class)) {
            /*No style*/
            return;
        }
#endif

        sinxos_obj_add_style(obj, &theme->styles.card, 0);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar, SINXOS_PART_SCROLLBAR);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar_scrolled, SINXOS_PART_SCROLLBAR | SINXOS_STATE_SCROLLED);
    }
#ifdef CONFIG_USE_BUTTON
    else if(sinxos_obj_check_type(obj, &sinxos_button_class)) {

#ifdef CONFIG_USE_TABVIEW
        sinxos_obj_t * parent = sinxos_obj_get_parent(obj);
        if(parent && sinxos_obj_get_index(parent) == 0) { /*Tabview header*/
            if(sinxos_obj_check_type(sinxos_obj_get_parent(parent), &sinxos_tablist_class)) {
                sinxos_obj_add_style(obj, &theme->styles.pressed, SINXOS_STATE_PRESSED);
                sinxos_obj_add_style(obj, &theme->styles.bg_color_primary_muted, SINXOS_STATE_CHECKED);
                sinxos_obj_add_style(obj, &theme->styles.tab_btn, SINXOS_STATE_CHECKED);
                sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_STATE_FOCUS_KEY);
                sinxos_obj_add_style(obj, &theme->styles.outline_secondary, SINXOS_STATE_EDITED);
                sinxos_obj_add_style(obj, &theme->styles.tab_bg_focus, SINXOS_STATE_FOCUS_KEY);
                return;
            }
        }
#endif
        sinxos_obj_add_style(obj, &theme->styles.btn, 0);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary, 0);
        sinxos_obj_add_style(obj, &theme->styles.transition_delayed, 0);
        sinxos_obj_add_style(obj, &theme->styles.pressed, SINXOS_STATE_PRESSED);
        sinxos_obj_add_style(obj, &theme->styles.transition_normal, SINXOS_STATE_PRESSED);
        sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_STATE_FOCUS_KEY);

#if CONFIG_GROW_ON_PRESS
        sinxos_obj_add_style(obj, &theme->styles.grow, SINXOS_STATE_PRESSED);
#endif
        sinxos_obj_add_style(obj, &theme->styles.bg_color_secondary, SINXOS_STATE_CHECKED);
        sinxos_obj_add_style(obj, &theme->styles.disabled, SINXOS_STATE_DISABLED);

#ifdef CONFIG_USE_MENU
        if(sinxos_obj_check_type(sinxos_obj_get_parent(obj), &sinxos_menu_sidebar_header_cont_class) ||
            sinxos_obj_check_type(sinxos_obj_get_parent(obj), &sinxos_menu_main_header_cont_class)) {
            sinxos_obj_add_style(obj, &theme->styles.menu_header_btn, 0);
            sinxos_obj_add_style(obj, &theme->styles.menu_pressed, SINXOS_STATE_PRESSED);
        }
#endif
    }
#endif


    // apply line theme
    else if(sinxos_obj_check_type(obj, &sinxos_line_class)) {
        sinxos_obj_add_style(obj, &theme->styles.line, 0);
    }

#ifdef CONFIG_USE_BUTTONMATRIX
    else if(sinxos_obj_check_type(obj, &sinxos_buttonmatrix_class)) {

#ifdef CONFIG_USE_CALENDAR
        if(sinxos_obj_check_type(sinxos_obj_get_parent(obj), &sinxos_calendar_class)) {
            sinxos_obj_add_style(obj, &theme->styles.calendar_btnm_bg, 0);
            sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_STATE_FOCUS_KEY);
            sinxos_obj_add_style(obj, &theme->styles.outline_secondary, SINXOS_STATE_EDITED);
            sinxos_obj_add_style(obj, &theme->styles.calendar_btnm_day, SINXOS_PART_ITEMS);
            sinxos_obj_add_style(obj, &theme->styles.pressed, SINXOS_PART_ITEMS | SINXOS_STATE_PRESSED);
            sinxos_obj_add_style(obj, &theme->styles.disabled, SINXOS_PART_ITEMS | SINXOS_STATE_DISABLED);
            sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_PART_ITEMS | SINXOS_STATE_FOCUS_KEY);
            sinxos_obj_add_style(obj, &theme->styles.outline_secondary, SINXOS_PART_ITEMS | SINXOS_STATE_EDITED);
            return;
        }
#endif
        sinxos_obj_add_style(obj, &theme->styles.card, 0);
        sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_STATE_FOCUS_KEY);
        sinxos_obj_add_style(obj, &theme->styles.outline_secondary, SINXOS_STATE_EDITED);
        sinxos_obj_add_style(obj, &theme->styles.btn, SINXOS_PART_ITEMS);
        sinxos_obj_add_style(obj, &theme->styles.disabled, SINXOS_PART_ITEMS | SINXOS_STATE_DISABLED);
        sinxos_obj_add_style(obj, &theme->styles.pressed, SINXOS_PART_ITEMS | SINXOS_STATE_PRESSED);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary, SINXOS_PART_ITEMS | SINXOS_STATE_CHECKED);
        sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_PART_ITEMS | SINXOS_STATE_FOCUS_KEY);
        sinxos_obj_add_style(obj, &theme->styles.outline_secondary, SINXOS_PART_ITEMS | SINXOS_STATE_EDITED);
    }
#endif

#ifdef CONFIG_USE_BAR
    else if(sinxos_obj_check_type(obj, &sinxos_bar_class)) {
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary_muted, 0);
        sinxos_obj_add_style(obj, &theme->styles.circle, 0);
        sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_STATE_FOCUS_KEY);
        sinxos_obj_add_style(obj, &theme->styles.outline_secondary, SINXOS_STATE_EDITED);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary, SINXOS_PART_INDICATOR);
        sinxos_obj_add_style(obj, &theme->styles.circle, SINXOS_PART_INDICATOR);
    }
#endif

#ifdef CONFIG_USE_SLIDER
    else if(sinxos_obj_check_type(obj, &sinxos_slider_class)) {
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary_muted, 0);
        sinxos_obj_add_style(obj, &theme->styles.circle, 0);
        sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_STATE_FOCUS_KEY);
        sinxos_obj_add_style(obj, &theme->styles.outline_secondary, SINXOS_STATE_EDITED);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary, SINXOS_PART_INDICATOR);
        sinxos_obj_add_style(obj, &theme->styles.circle, SINXOS_PART_INDICATOR);
        sinxos_obj_add_style(obj, &theme->styles.knob, SINXOS_PART_KNOB);
#if CONFIG_GROW_ON_PRESS
        sinxos_obj_add_style(obj, &theme->styles.grow, SINXOS_PART_KNOB | SINXOS_STATE_PRESSED);
#endif
        sinxos_obj_add_style(obj, &theme->styles.transition_delayed, SINXOS_PART_KNOB);
        sinxos_obj_add_style(obj, &theme->styles.transition_normal, SINXOS_PART_KNOB | SINXOS_STATE_PRESSED);
    }
#endif

#ifdef CONFIG_USE_TABLE
    else if(sinxos_obj_check_type(obj, &sinxos_table_class)) {
        sinxos_obj_add_style(obj, &theme->styles.card, 0);
        sinxos_obj_add_style(obj, &theme->styles.pad_zero, 0);
        sinxos_obj_add_style(obj, &theme->styles.no_radius, 0);
        sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_STATE_FOCUS_KEY);
        sinxos_obj_add_style(obj, &theme->styles.outline_secondary, SINXOS_STATE_EDITED);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar, SINXOS_PART_SCROLLBAR);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar_scrolled, SINXOS_PART_SCROLLBAR | SINXOS_STATE_SCROLLED);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_white, SINXOS_PART_ITEMS);
        sinxos_obj_add_style(obj, &theme->styles.table_cell, SINXOS_PART_ITEMS);
        sinxos_obj_add_style(obj, &theme->styles.pad_normal, SINXOS_PART_ITEMS);
        sinxos_obj_add_style(obj, &theme->styles.pressed, SINXOS_PART_ITEMS | SINXOS_STATE_PRESSED);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary, SINXOS_PART_ITEMS | SINXOS_STATE_FOCUS_KEY);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_secondary, SINXOS_PART_ITEMS | SINXOS_STATE_EDITED);
    }
#endif

#ifdef CONFIG_USE_CHECKBOX
    else if(sinxos_obj_check_type(obj, &sinxos_checkbox_class)) {
        sinxos_obj_add_style(obj, &theme->styles.pad_gap, 0);
        sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_STATE_FOCUS_KEY);
        sinxos_obj_add_style(obj, &theme->styles.disabled, SINXOS_PART_INDICATOR | SINXOS_STATE_DISABLED);
        sinxos_obj_add_style(obj, &theme->styles.cb_marker, SINXOS_PART_INDICATOR);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary, SINXOS_PART_INDICATOR | SINXOS_STATE_CHECKED);
        sinxos_obj_add_style(obj, &theme->styles.cb_marker_checked, SINXOS_PART_INDICATOR | SINXOS_STATE_CHECKED);
        sinxos_obj_add_style(obj, &theme->styles.pressed, SINXOS_PART_INDICATOR | SINXOS_STATE_PRESSED);
#if CONFIG_GROW_ON_PRESS
        sinxos_obj_add_style(obj, &theme->styles.grow, SINXOS_PART_INDICATOR | SINXOS_STATE_PRESSED);
#endif
        sinxos_obj_add_style(obj, &theme->styles.transition_normal, SINXOS_PART_INDICATOR | SINXOS_STATE_PRESSED);
        sinxos_obj_add_style(obj, &theme->styles.transition_delayed, SINXOS_PART_INDICATOR);
    }
#endif

    // switch theme settings
    else if(sinxos_obj_check_type(obj, &sinxos_switch_class)) {
        sinxos_obj_add_style(obj, &theme->styles.bg_color_grey, 0);
        sinxos_obj_add_style(obj, &theme->styles.circle, 0);
        sinxos_obj_add_style(obj, &theme->styles.anim_fast, 0);
        sinxos_obj_add_style(obj, &theme->styles.disabled, SINXOS_STATE_DISABLED);
        sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_STATE_FOCUS_KEY);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary, SINXOS_PART_INDICATOR | SINXOS_STATE_CHECKED);
        sinxos_obj_add_style(obj, &theme->styles.circle, SINXOS_PART_INDICATOR);
        sinxos_obj_add_style(obj, &theme->styles.disabled, SINXOS_PART_INDICATOR | SINXOS_STATE_DISABLED);
        sinxos_obj_add_style(obj, &theme->styles.knob, SINXOS_PART_KNOB);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_white, SINXOS_PART_KNOB);
        sinxos_obj_add_style(obj, &theme->styles.switch_knob, SINXOS_PART_KNOB);
        sinxos_obj_add_style(obj, &theme->styles.disabled, SINXOS_PART_KNOB | SINXOS_STATE_DISABLED);

        sinxos_obj_add_style(obj, &theme->styles.transition_normal, SINXOS_PART_INDICATOR | SINXOS_STATE_CHECKED);
        sinxos_obj_add_style(obj, &theme->styles.transition_normal, SINXOS_PART_INDICATOR);
    }

#ifdef CONFIG_USE_CHART
    else if(sinxos_obj_check_type(obj, &sinxos_chart_class)) {
        sinxos_obj_add_style(obj, &theme->styles.card, 0);
        sinxos_obj_add_style(obj, &theme->styles.pad_small, 0);
        sinxos_obj_add_style(obj, &theme->styles.chart_bg, 0);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar, SINXOS_PART_SCROLLBAR);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar_scrolled, SINXOS_PART_SCROLLBAR | SINXOS_STATE_SCROLLED);
        sinxos_obj_add_style(obj, &theme->styles.chart_series, SINXOS_PART_ITEMS);
        sinxos_obj_add_style(obj, &theme->styles.chart_indic, SINXOS_PART_INDICATOR);
        sinxos_obj_add_style(obj, &theme->styles.chart_series, SINXOS_PART_CURSOR);
    }
#endif

#ifdef CONFIG_USE_ROLLER
    else if(sinxos_obj_check_type(obj, &sinxos_roller_class)) {
        sinxos_obj_add_style(obj, &theme->styles.card, 0);
        sinxos_obj_add_style(obj, &theme->styles.anim, 0);
        sinxos_obj_add_style(obj, &theme->styles.line_space_large, 0);
        sinxos_obj_add_style(obj, &theme->styles.text_align_center, 0);
        sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_STATE_FOCUS_KEY);
        sinxos_obj_add_style(obj, &theme->styles.outline_secondary, SINXOS_STATE_EDITED);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary, SINXOS_PART_SELECTED);
    }
#endif

#ifdef CONFIG_USE_DROPDOWN
    else if(sinxos_obj_check_type(obj, &sinxos_dropdown_class)) {
        sinxos_obj_add_style(obj, &theme->styles.card, 0);
        sinxos_obj_add_style(obj, &theme->styles.pad_small, 0);
        sinxos_obj_add_style(obj, &theme->styles.transition_delayed, 0);
        sinxos_obj_add_style(obj, &theme->styles.transition_normal, SINXOS_STATE_PRESSED);
        sinxos_obj_add_style(obj, &theme->styles.pressed, SINXOS_STATE_PRESSED);
        sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_STATE_FOCUS_KEY);
        sinxos_obj_add_style(obj, &theme->styles.outline_secondary, SINXOS_STATE_EDITED);
        sinxos_obj_add_style(obj, &theme->styles.transition_normal, SINXOS_PART_INDICATOR);
        sinxos_obj_add_style(obj, &theme->styles.disabled, SINXOS_STATE_DISABLED);
    }
    else if(sinxos_obj_check_type(obj, &sinxos_dropdownlist_class)) {
        sinxos_obj_add_style(obj, &theme->styles.card, 0);
        sinxos_obj_add_style(obj, &theme->styles.clip_corner, 0);
        sinxos_obj_add_style(obj, &theme->styles.line_space_large, 0);
        sinxos_obj_add_style(obj, &theme->styles.dropdown_list, 0);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar, SINXOS_PART_SCROLLBAR);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar_scrolled, SINXOS_PART_SCROLLBAR | SINXOS_STATE_SCROLLED);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_white, SINXOS_PART_SELECTED);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary, SINXOS_PART_SELECTED | SINXOS_STATE_CHECKED);
        sinxos_obj_add_style(obj, &theme->styles.pressed, SINXOS_PART_SELECTED | SINXOS_STATE_PRESSED);
    }
#endif

    // apply arc theme
    else if(sinxos_obj_check_type(obj, &sinxos_arc_class)) {
        sinxos_obj_add_style(obj, &theme->styles.arc_indic, 0);
        sinxos_obj_add_style(obj, &theme->styles.arc_indic, SINXOS_PART_INDICATOR);
        sinxos_obj_add_style(obj, &theme->styles.arc_indic_primary, SINXOS_PART_INDICATOR);
        sinxos_obj_add_style(obj, &theme->styles.knob, SINXOS_PART_KNOB);
    }

#ifdef CONFIG_USE_SPINNER
    else if(sinxos_obj_check_type(obj, &sinxos_spinner_class)) {
        sinxos_obj_add_style(obj, &theme->styles.arc_indic, 0);
        sinxos_obj_add_style(obj, &theme->styles.arc_indic, SINXOS_PART_INDICATOR);
        sinxos_obj_add_style(obj, &theme->styles.arc_indic_primary, SINXOS_PART_INDICATOR);
    }
#endif

#ifdef CONFIG_USE_INPUT
    else if(sinxos_obj_check_type(obj, &sinxos_input_class)) {
        sinxos_obj_add_style(obj, &theme->styles.card, 0);
        sinxos_obj_add_style(obj, &theme->styles.pad_small, 0);
        sinxos_obj_add_style(obj, &theme->styles.disabled, SINXOS_STATE_DISABLED);
        sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_STATE_FOCUS_KEY);
        sinxos_obj_add_style(obj, &theme->styles.outline_secondary, SINXOS_STATE_EDITED);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar, SINXOS_PART_SCROLLBAR);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar_scrolled, SINXOS_PART_SCROLLBAR | SINXOS_STATE_SCROLLED);
        sinxos_obj_add_style(obj, &theme->styles.ta_cursor, SINXOS_PART_CURSOR | SINXOS_STATE_FOCUSED);
        sinxos_obj_add_style(obj, &theme->styles.ta_placeholder, SINXOS_PART_INPUT_PLACEHOLDER);
    }
#endif

#ifdef CONFIG_USE_CALENDAR
    else if(sinxos_obj_check_type(obj, &sinxos_calendar_class)) {
        sinxos_obj_add_style(obj, &theme->styles.card, 0);
        sinxos_obj_add_style(obj, &theme->styles.pad_zero, 0);
    }

#ifdef CONFIG_USE_CALENDAR_HEADER_ARROW
    else if(sinxos_obj_check_type(obj, &sinxos_calendar_header_arrow_class)) {
        sinxos_obj_add_style(obj, &theme->styles.calendar_header, 0);
    }
#endif

#ifdef CONFIG_USE_CALENDAR_HEADER_DROPDOWN
    else if(sinxos_obj_check_type(obj, &sinxos_calendar_header_dropdown_class)) {
        sinxos_obj_add_style(obj, &theme->styles.calendar_header, 0);
    }
#endif
#endif

#ifdef CONFIG_USE_KEYBOARD
    else if(sinxos_obj_check_type(obj, &sinxos_keyboard_class)) {
        sinxos_obj_add_style(obj, &theme->styles.scr, 0);
        sinxos_obj_add_style(obj, theme->disp_size == DISP_LARGE ? &theme->styles.pad_small : &theme->styles.pad_tiny, 0);
        sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_STATE_FOCUS_KEY);
        sinxos_obj_add_style(obj, &theme->styles.outline_secondary, SINXOS_STATE_EDITED);
        sinxos_obj_add_style(obj, &theme->styles.btn, SINXOS_PART_ITEMS);
        sinxos_obj_add_style(obj, &theme->styles.disabled, SINXOS_PART_ITEMS | SINXOS_STATE_DISABLED);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_white, SINXOS_PART_ITEMS);
        sinxos_obj_add_style(obj, &theme->styles.keyboard_button_bg, SINXOS_PART_ITEMS);
        sinxos_obj_add_style(obj, &theme->styles.pressed, SINXOS_PART_ITEMS | SINXOS_STATE_PRESSED);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_grey, SINXOS_PART_ITEMS | SINXOS_STATE_CHECKED);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary_muted, SINXOS_PART_ITEMS | SINXOS_STATE_FOCUS_KEY);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_secondary_muted, SINXOS_PART_ITEMS | SINXOS_STATE_EDITED);
    }
#endif

#ifdef CONFIG_USE_LIST
    else if(sinxos_obj_check_type(obj, &sinxos_list_class)) {
        sinxos_obj_add_style(obj, &theme->styles.card, 0);
        sinxos_obj_add_style(obj, &theme->styles.list_bg, 0);
        // sinxos_obj_add_style(obj, &theme->styles.scrollbar, SINXOS_PART_SCROLLBAR);
        // sinxos_obj_add_style(obj, &theme->styles.scrollbar_scrolled, SINXOS_PART_SCROLLBAR | SINXOS_STATE_SCROLLED);
        return;
    }
    else if(sinxos_obj_check_type(obj, &sinxos_list_text_class)) {
        sinxos_obj_add_style(obj, &theme->styles.bg_color_grey, 0);
        sinxos_obj_add_style(obj, &theme->styles.list_item_grow, 0);
    }
    else if(sinxos_obj_check_type(obj, &sinxos_list_button_class)) {
        sinxos_obj_add_style(obj, &theme->styles.bg_color_white, 0);
        sinxos_obj_add_style(obj, &theme->styles.list_btn, 0);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary, SINXOS_STATE_FOCUS_KEY);
        sinxos_obj_add_style(obj, &theme->styles.list_item_grow, SINXOS_STATE_FOCUS_KEY);
        sinxos_obj_add_style(obj, &theme->styles.list_item_grow, SINXOS_STATE_PRESSED);
        sinxos_obj_add_style(obj, &theme->styles.pressed, SINXOS_STATE_PRESSED);
    }
#endif

    else if(sinxos_obj_check_type(obj, &sinxos_text_row_class))
    {
        sinxos_obj_add_style(obj, &theme->styles.btn, 0);
        sinxos_obj_set_style_margin_left(obj, -PAD_DEF, 0);
        sinxos_obj_add_style(obj, &theme->styles.pressed, SINXOS_STATE_PRESSED);
    }
    else if(sinxos_obj_check_type(obj, &sinxos_text_row_text_class)) {
        sinxos_obj_add_style(obj, &theme->styles.list_item_grow, 0);
        sinxos_obj_add_style(obj, &theme->styles.margin_tiny, 0);
    }

#ifdef CONFIG_USE_MENU
    else if(sinxos_obj_check_type(obj, &sinxos_menu_class)) {
        sinxos_obj_add_style(obj, &theme->styles.card, 0);
        sinxos_obj_add_style(obj, &theme->styles.menu_bg, 0);
    }
    else if(sinxos_obj_check_type(obj, &sinxos_menu_sidebar_cont_class)) {
        sinxos_obj_add_style(obj, &theme->styles.menu_sidebar_cont, 0);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar, SINXOS_PART_SCROLLBAR);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar_scrolled, SINXOS_PART_SCROLLBAR | SINXOS_STATE_SCROLLED);
    }
    else if(sinxos_obj_check_type(obj, &sinxos_menu_main_cont_class)) {
        sinxos_obj_add_style(obj, &theme->styles.menu_main_cont, 0);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar, SINXOS_PART_SCROLLBAR);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar_scrolled, SINXOS_PART_SCROLLBAR | SINXOS_STATE_SCROLLED);
    }
    else if(sinxos_obj_check_type(obj, &sinxos_menu_cont_class)) {
        sinxos_obj_add_style(obj, &theme->styles.menu_cont, 0);
        sinxos_obj_add_style(obj, &theme->styles.menu_pressed, SINXOS_STATE_PRESSED);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary_muted, SINXOS_STATE_PRESSED | SINXOS_STATE_CHECKED);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary_muted, SINXOS_STATE_CHECKED);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary, SINXOS_STATE_FOCUS_KEY);
    }
    else if(sinxos_obj_check_type(obj, &sinxos_menu_sidebar_header_cont_class) ||
            sinxos_obj_check_type(obj, &sinxos_menu_main_header_cont_class)) {
        sinxos_obj_add_style(obj, &theme->styles.menu_header_cont, 0);
    }
    else if(sinxos_obj_check_type(obj, &sinxos_menu_page_class)) {
        sinxos_obj_add_style(obj, &theme->styles.menu_page, 0);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar, SINXOS_PART_SCROLLBAR);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar_scrolled, SINXOS_PART_SCROLLBAR | SINXOS_STATE_SCROLLED);
    }
    else if(sinxos_obj_check_type(obj, &sinxos_menu_section_class)) {
        sinxos_obj_add_style(obj, &theme->styles.menu_section, 0);
    }
    else if(sinxos_obj_check_type(obj, &sinxos_menu_separator_class)) {
        sinxos_obj_add_style(obj, &theme->styles.menu_separator, 0);
    }
#endif
#ifdef CONFIG_USE_MSGBOX
    else if(sinxos_obj_check_type(obj, &sinxos_msgbox_class)) {
        sinxos_obj_add_style(obj, &theme->styles.card, 0);
        sinxos_obj_add_style(obj, &theme->styles.pad_zero, 0);
        return;
    }
    else if(sinxos_obj_check_type(obj, &sinxos_msgbox_backdrop_class)) {
        sinxos_obj_add_style(obj, &theme->styles.msgbox_backdrop_bg, 0);
        return;
    }
    else if(sinxos_obj_check_type(obj, &sinxos_msgbox_header_class)) {
        sinxos_obj_add_style(obj, &theme->styles.pad_tiny, 0);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_grey, 0);
        return;
    }
    else if(sinxos_obj_check_type(obj, &sinxos_msgbox_footer_class)) {
        sinxos_obj_add_style(obj, &theme->styles.pad_tiny, 0);
        return;
    }
    else if(sinxos_obj_check_type(obj, &sinxos_msgbox_header_button_class) ||
            sinxos_obj_check_type(obj, &sinxos_msgbox_footer_button_class)) {
        sinxos_obj_add_style(obj, &theme->styles.btn, 0);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary, 0);
        sinxos_obj_add_style(obj, &theme->styles.transition_delayed, 0);
        sinxos_obj_add_style(obj, &theme->styles.pressed, SINXOS_STATE_PRESSED);
        sinxos_obj_add_style(obj, &theme->styles.transition_normal, SINXOS_STATE_PRESSED);
        sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_STATE_FOCUS_KEY);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_secondary, SINXOS_STATE_CHECKED);
        sinxos_obj_add_style(obj, &theme->styles.disabled, SINXOS_STATE_DISABLED);
        return;
    }

    if(sinxos_obj_check_type(sinxos_obj_get_parent(obj), &sinxos_msgbox_class)) {
        sinxos_obj_add_style(obj, &theme->styles.pad_tiny, 0);
        return;
    }

#endif

#ifdef CONFIG_USE_SPINBOX
    else if(sinxos_obj_check_type(obj, &sinxos_spinbox_class)) {
        sinxos_obj_add_style(obj, &theme->styles.card, 0);
        sinxos_obj_add_style(obj, &theme->styles.pad_small, 0);
        sinxos_obj_add_style(obj, &theme->styles.outline_primary, SINXOS_STATE_FOCUS_KEY);
        sinxos_obj_add_style(obj, &theme->styles.outline_secondary, SINXOS_STATE_EDITED);
        sinxos_obj_add_style(obj, &theme->styles.bg_color_primary, SINXOS_PART_CURSOR);
    }
#endif
#ifdef CONFIG_USE_TILEVIEW
    else if(sinxos_obj_check_type(obj, &sinxos_tileview_class)) {
        sinxos_obj_add_style(obj, &theme->styles.scr, 0);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar, SINXOS_PART_SCROLLBAR);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar_scrolled, SINXOS_PART_SCROLLBAR | SINXOS_STATE_SCROLLED);
    }
    else if(sinxos_obj_check_type(obj, &sinxos_tileview_tile_class)) {
        sinxos_obj_add_style(obj, &theme->styles.scrollbar, SINXOS_PART_SCROLLBAR);
        sinxos_obj_add_style(obj, &theme->styles.scrollbar_scrolled, SINXOS_PART_SCROLLBAR | SINXOS_STATE_SCROLLED);
    }
#endif

#ifdef CONFIG_USE_TABVIEW
    else if(sinxos_obj_check_type(obj, &sinxos_tablist_class)) {
        sinxos_obj_add_style(obj, &theme->styles.scr, 0);
        sinxos_obj_add_style(obj, &theme->styles.pad_zero, 0);
    }
#endif

#ifdef CONFIG_USE_WIN
    else if(sinxos_obj_check_type(obj, &sinxos_win_class)) {
        sinxos_obj_add_style(obj, &theme->styles.clip_corner, 0);
    }
#endif

#ifdef CONFIG_USE_SCALE
    else if(sinxos_obj_check_type(obj, &sinxos_scale_class)) {
        sinxos_obj_add_style(obj, &theme->styles.scale, SINXOS_PART_MAIN);
        sinxos_obj_add_style(obj, &theme->styles.scale, SINXOS_PART_INDICATOR);
        sinxos_obj_add_style(obj, &theme->styles.scale, SINXOS_PART_ITEMS);
    }
#endif
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void style_init_reset(sinxos_style_t * style)
{
    if(theme_def->inited) {
        sinxos_style_reset(style);
    }
    else {
        sinxos_style_init(style);
    }
}
