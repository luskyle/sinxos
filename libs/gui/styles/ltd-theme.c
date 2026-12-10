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

#include "sinxos/gui/core/misc/ltd-color.h"
#include "sinxos/gui/ltd-gui-global.h"
#include "sinxos/gui/styles/ltd-theme.h"
#include "sinxos/gui/styles/ltd-style-parser.h"
#include "sinxos/gui/controls/ltd-tablist.h"
#include "sinxos/gui/controls/ltd-window.h"
#include "sinxos/gui/controls/ltd-calendar.h"
#include "sinxos/gui/controls/ltd-button.h"
#include "sinxos/gui/controls/ltd-menu.h"
#include "sinxos/gui/controls/ltd-line.h"
#include "sinxos/gui/controls/ltd-buttonmatrix.h"
#include "sinxos/gui/controls/ltd-bar.h"
#include "sinxos/gui/controls/ltd-slider.h"
#include "sinxos/gui/controls/ltd-table.h"
#include "sinxos/gui/controls/ltd-checkbox.h"
#include "sinxos/gui/controls/ltd-switch.h"
#include "sinxos/gui/controls/ltd-chart.h"
#include "sinxos/gui/controls/ltd-roller.h"
#include "sinxos/gui/controls/ltd-dropdown.h"
#include "sinxos/gui/controls/ltd-arc.h"
#include "sinxos/gui/controls/ltd-spinner.h"
#include "sinxos/gui/controls/ltd-input.h"
#include "sinxos/gui/controls/ltd-calendar-header-dropdown.h"
#include "sinxos/gui/controls/ltd-keyboard.h"
#include "sinxos/gui/controls/ltd-list.h"
#include "sinxos/gui/controls/ltd-text-action-row.h"
#include "sinxos/gui/controls/ltd-msgbox.h"
#include "sinxos/gui/controls/ltd-spinbox.h"
#include "sinxos/gui/controls/ltd-tileview.h"
#include "sinxos/gui/controls/ltd-scale.h"


static void apply_theme(ltd_theme_t * th, ltd_obj_t * obj);
static void apply_theme_recursion(ltd_theme_t * th, ltd_obj_t * obj);


ltd_theme_t  * ltd_theme_get_from_obj(ltd_obj_t * obj)
{
    ltd_display_t * disp = obj ? ltd_obj_get_display(obj) : ltd_display_get_default();
    return ltd_display_get_theme(disp);
}

void ltd_theme_apply(ltd_obj_t * obj)
{
    ltd_theme_t * th = ltd_theme_get_from_obj(obj);
    if(th == NULL) return;

    ltd_obj_remove_style_all(obj);

    apply_theme_recursion(th, obj);    /*Apply the theme including the base theme(s)*/
}

void ltd_theme_set_parent(ltd_theme_t * new_theme, ltd_theme_t * base)
{
    new_theme->parent = base;
}

void ltd_theme_set_apply_cb(ltd_theme_t * theme, ltd_theme_apply_cb_t apply_cb)
{
    theme->apply_cb = apply_cb;
}

const ltd_font_t * ltd_theme_get_font_small(ltd_obj_t * obj)
{
    ltd_theme_t * th = ltd_theme_get_from_obj(obj);
    return th ? th->font_small : CONFIG_FONT_DEFAULT;
}

const ltd_font_t * ltd_theme_get_font_normal(ltd_obj_t * obj)
{
    ltd_theme_t * th = ltd_theme_get_from_obj(obj);
    return th ? th->font_normal : CONFIG_FONT_DEFAULT;
}

const ltd_font_t * ltd_theme_get_font_large(ltd_obj_t * obj)
{
    ltd_theme_t * th = ltd_theme_get_from_obj(obj);
    return th ? th->font_large : CONFIG_FONT_DEFAULT;
}

ltd_color_t ltd_theme_get_color_primary(ltd_obj_t * obj)
{
    ltd_theme_t * th = ltd_theme_get_from_obj(obj);
    return th ? th->color_primary : ltd_palette_main(LTD_PALETTE_BLUE_GREY);
}

ltd_color_t ltd_theme_get_color_secondary(ltd_obj_t * obj)
{
    ltd_theme_t * th = ltd_theme_get_from_obj(obj);
    return th ? th->color_secondary : ltd_palette_main(LTD_PALETTE_BLUE);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void apply_theme(ltd_theme_t * th, ltd_obj_t * obj)
{
    if(th->parent) apply_theme(th->parent, obj);
    if(th->apply_cb) th->apply_cb(th, obj);
}

static void apply_theme_recursion(ltd_theme_t * th, ltd_obj_t * obj)
{
    const ltd_obj_class_t * original_class_p = obj->class_p;

    if(obj->class_p->base_class && obj->class_p->theme_inheritable == LTD_OBJ_CLASS_THEME_INHERITABLE_TRUE) {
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

#define theme_def (*(my_theme_t **)(&LTD_GLOBAL_DEFAULT()->theme_default))

#define MODE_DARK 1
#define RADIUS_DEFAULT _LTD_DPX_CALC(theme->disp_dpi, theme->disp_size == DISP_LARGE ? 12 : 8)

/*SCREEN*/
#define LIGHT_COLOR_SCR        ltd_palette_lighten(LTD_PALETTE_GREY, 4)
#define LIGHT_COLOR_CARD       ltd_color_white()
#define LIGHT_COLOR_TEXT       ltd_palette_darken(LTD_PALETTE_GREY, 4)
#define LIGHT_COLOR_GREY       ltd_palette_lighten(LTD_PALETTE_GREY, 2)
#define DARK_COLOR_SCR         ltd_get_color_from_hex(0x15171A)
#define DARK_COLOR_CARD        ltd_get_color_from_hex(0x282b30)
#define DARK_COLOR_TEXT        ltd_palette_lighten(LTD_PALETTE_GREY, 5)
#define DARK_COLOR_GREY        ltd_get_color_from_hex(0x2f3237)

#define TRANSITION_TIME         CONFIG_TRANSITION_TIME
#define BORDER_WIDTH            _LTD_DPX_CALC(theme->disp_dpi, 2)
#define OUTLINE_WIDTH           _LTD_DPX_CALC(theme->disp_dpi, 3)

#define PAD_DEF     _LTD_DPX_CALC(theme->disp_dpi, theme->disp_size == DISP_LARGE ? 24 : theme->disp_size == DISP_MEDIUM ? 20 : 16)
#define PAD_SMALL   _LTD_DPX_CALC(theme->disp_dpi, theme->disp_size == DISP_LARGE ? 14 : theme->disp_size == DISP_MEDIUM ? 12 : 10)
#define PAD_TINY    _LTD_DPX_CALC(theme->disp_dpi, theme->disp_size == DISP_LARGE ? 8 : theme->disp_size == DISP_MEDIUM ? 6 : 2)

#define MARGIN_DEF PAD_DEF
#define MARGIN_SMALL PAD_SMALL
#define MARGIN_TINY PAD_TINY

/**********************
 *      TYPEDEFS
 **********************/
typedef struct {
    ltd_style_t scr;
    ltd_style_t scrollbar;
    ltd_style_t scrollbar_scrolled;
    ltd_style_t card;
    ltd_style_t btn;

    /*Utility*/
    ltd_style_t bg_color_primary;
    ltd_style_t bg_color_primary_muted;
    ltd_style_t bg_color_secondary;
    ltd_style_t bg_color_secondary_muted;
    ltd_style_t bg_color_grey;
    ltd_style_t bg_color_white;
    ltd_style_t pressed;
    ltd_style_t disabled;
    
    ltd_style_t pad_zero;
    ltd_style_t pad_tiny;
    ltd_style_t pad_small;
    ltd_style_t pad_normal;
    ltd_style_t pad_gap;

    ltd_style_t margin_zero;
    ltd_style_t margin_tiny;
    ltd_style_t margin_small;
    ltd_style_t margin_normal;

    ltd_style_t line_space_large;
    ltd_style_t text_align_center;
    ltd_style_t outline_primary;
    ltd_style_t outline_secondary;
    ltd_style_t circle;
    ltd_style_t no_radius;
    ltd_style_t clip_corner;
#if CONFIG_GROW_ON_PRESS
    ltd_style_t grow;
#endif
    ltd_style_t transition_delayed;
    ltd_style_t transition_normal;
    ltd_style_t anim;
    ltd_style_t anim_fast;

    /*Parts*/
    ltd_style_t knob;

    // arc style
    ltd_style_t arc_indic;
    ltd_style_t arc_indic_primary;

#ifdef CONFIG_USE_CHART
    ltd_style_t chart_series, chart_indic, chart_bg;
#endif

#ifdef CONFIG_USE_DROPDOWN
    ltd_style_t dropdown_list;
#endif

#ifdef CONFIG_USE_CHECKBOX
    ltd_style_t cb_marker, cb_marker_checked;
#endif

    ltd_style_t switch_knob;

    ltd_style_t line;

#ifdef CONFIG_USE_TABLE
    ltd_style_t table_cell;
#endif

#ifdef CONFIG_USE_INPUT
    ltd_style_t ta_cursor, ta_placeholder;
#endif

#ifdef CONFIG_USE_CALENDAR
    ltd_style_t calendar_btnm_bg, calendar_btnm_day, calendar_header;
#endif

#ifdef CONFIG_USE_MENU
    ltd_style_t menu_bg, menu_cont, menu_sidebar_cont, menu_main_cont, menu_page, menu_header_cont, menu_header_btn,
               menu_section, menu_pressed, menu_separator;
#endif

#ifdef CONFIG_USE_MSGBOX
    ltd_style_t msgbox_backdrop_bg;
#endif

#ifdef CONFIG_USE_KEYBOARD
    ltd_style_t keyboard_button_bg;
#endif

#ifdef CONFIG_USE_LIST
    ltd_style_t list_bg, list_btn, list_item_grow;
#endif

#ifdef CONFIG_USE_TABVIEW
    ltd_style_t tab_bg_focus, tab_btn;
#endif

#ifdef CONFIG_USE_SCALE
    ltd_style_t scale;
#endif
} my_theme_styles_t;

typedef enum {
    DISP_SMALL = 3,
    DISP_MEDIUM = 2,
    DISP_LARGE = 1,
} disp_size_t;

struct _my_theme_t {
    ltd_theme_t base;
    disp_size_t disp_size;
    int32_t disp_dpi;
    ltd_color_t color_scr;
    ltd_color_t color_text;
    ltd_color_t color_card;
    ltd_color_t color_grey;
    bool inited;
    my_theme_styles_t styles;

    ltd_color_filter_dsc_t dark_filter;
    ltd_color_filter_dsc_t grey_filter;

#if CONFIG_TRANSITION_TIME
    ltd_style_transition_dsc_t trans_delayed;
    ltd_style_transition_dsc_t trans_normal;
#endif
};

static void theme_apply(ltd_theme_t * th, ltd_obj_t * obj);
static void style_init_reset(ltd_style_t * style);

static ltd_color_t dark_color_filter_cb(const ltd_color_filter_dsc_t * f, ltd_color_t c, ltd_opa_t opa)
{
    return ltd_color_darken(c, opa);
}

static ltd_color_t grey_filter_cb(const ltd_color_filter_dsc_t * f, ltd_color_t color, ltd_opa_t opa)
{
    if(theme_def->base.flags & MODE_DARK) return ltd_color_mix(ltd_palette_darken(LTD_PALETTE_GREY, 2), color, opa);
    else return ltd_color_mix(ltd_palette_lighten(LTD_PALETTE_GREY, 2), color, opa);
}

static void style_init(my_theme_t * theme)
{
#if TRANSITION_TIME
    static const ltd_style_prop_t trans_props[] = {
        LTD_STYLE_BG_OPA, LTD_STYLE_BG_COLOR,
        LTD_STYLE_TRANSFORM_WIDTH, LTD_STYLE_TRANSFORM_HEIGHT,
        LTD_STYLE_TRANSLATE_Y, LTD_STYLE_TRANSLATE_X,
        LTD_STYLE_TRANSFORM_ROTATION,
        LTD_STYLE_TRANSFORM_SCALE_X, LTD_STYLE_TRANSFORM_SCALE_Y,
        LTD_STYLE_COLOR_FILTER_OPA, LTD_STYLE_COLOR_FILTER_DSC,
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
    ltd_style_transition_dsc_init(&theme->trans_delayed, trans_props, ltd_anim_path_linear, TRANSITION_TIME, 70, NULL);
    ltd_style_transition_dsc_init(&theme->trans_normal, trans_props, ltd_anim_path_linear, TRANSITION_TIME, 0, NULL);

    ltd_style_set_transition(&theme->styles.transition_delayed,
                            &theme->trans_delayed); /*Go back to default state with delay*/

    ltd_style_set_transition(&theme->styles.transition_normal, &theme->trans_normal); /*Go back to default state with delay*/
#endif

    style_init_reset(&theme->styles.scrollbar);
    ltd_color_t sb_color = (theme->base.flags & MODE_DARK) ? ltd_palette_darken(LTD_PALETTE_GREY, 2) : ltd_palette_main(LTD_PALETTE_GREY);
    ltd_style_set_bg_color(&theme->styles.scrollbar, sb_color);

    ltd_style_set_radius(&theme->styles.scrollbar, LTD_RADIUS_CIRCLE);
    ltd_style_set_pad_all(&theme->styles.scrollbar, _LTD_DPX_CALC(theme->disp_dpi, 7));
    ltd_style_set_width(&theme->styles.scrollbar,  _LTD_DPX_CALC(theme->disp_dpi, 5));
    ltd_style_set_bg_opa(&theme->styles.scrollbar,  LTD_OPA_40);

    // char* css_scrollbar = "{"
    //                 "radius:0x7FFF;"
    //             "}";
    // ltd_css_node* node = ltd_style_create_from_css(css_scrollbar);
    // theme->styles.scrollbar = *(node->style);


#if TRANSITION_TIME
    ltd_style_set_transition(&theme->styles.scrollbar, &theme->trans_normal);
#endif

    style_init_reset(&theme->styles.scrollbar_scrolled);
    ltd_style_set_bg_opa(&theme->styles.scrollbar_scrolled,  LTD_OPA_COVER);

    style_init_reset(&theme->styles.scr);
    ltd_style_set_bg_opa(&theme->styles.scr, LTD_OPA_COVER);
    ltd_style_set_bg_color(&theme->styles.scr, theme->color_scr);
    ltd_style_set_text_color(&theme->styles.scr, theme->color_text);
    ltd_style_set_text_font(&theme->styles.scr, theme->base.font_normal);
    ltd_style_set_pad_row(&theme->styles.scr, PAD_SMALL);
    ltd_style_set_pad_column(&theme->styles.scr, PAD_SMALL);

    style_init_reset(&theme->styles.card);
    ltd_style_set_radius(&theme->styles.card, RADIUS_DEFAULT);
    ltd_style_set_bg_opa(&theme->styles.card, LTD_OPA_COVER);
    ltd_style_set_bg_color(&theme->styles.card, theme->color_card);
    ltd_style_set_border_color(&theme->styles.card, theme->color_grey);
    ltd_style_set_border_width(&theme->styles.card, BORDER_WIDTH);
    ltd_style_set_border_post(&theme->styles.card, true);
    ltd_style_set_text_color(&theme->styles.card, theme->color_text);
    ltd_style_set_pad_all(&theme->styles.card, PAD_DEF);
    ltd_style_set_pad_row(&theme->styles.card, PAD_SMALL);
    ltd_style_set_pad_column(&theme->styles.card, PAD_SMALL);
    ltd_style_set_line_color(&theme->styles.card, ltd_palette_main(LTD_PALETTE_GREY));
    ltd_style_set_line_width(&theme->styles.card, _LTD_DPX_CALC(theme->disp_dpi, 1));

    style_init_reset(&theme->styles.outline_primary);
    ltd_style_set_outline_color(&theme->styles.outline_primary, theme->base.color_primary);
    ltd_style_set_outline_width(&theme->styles.outline_primary, OUTLINE_WIDTH);
    ltd_style_set_outline_pad(&theme->styles.outline_primary, OUTLINE_WIDTH);
    ltd_style_set_outline_opa(&theme->styles.outline_primary, LTD_OPA_50);

    style_init_reset(&theme->styles.outline_secondary);
    ltd_style_set_outline_color(&theme->styles.outline_secondary, theme->base.color_secondary);
    ltd_style_set_outline_width(&theme->styles.outline_secondary, OUTLINE_WIDTH);
    ltd_style_set_outline_opa(&theme->styles.outline_secondary, LTD_OPA_50);

    style_init_reset(&theme->styles.btn);
    ltd_style_set_radius(&theme->styles.btn,
                        _LTD_DPX_CALC(theme->disp_dpi, theme->disp_size == DISP_LARGE ? 16 : theme->disp_size == DISP_MEDIUM ? 12 : 8));
    ltd_style_set_bg_opa(&theme->styles.btn, LTD_OPA_COVER);
    ltd_style_set_bg_color(&theme->styles.btn, theme->color_grey);
    if(!(theme->base.flags & MODE_DARK)) {
        ltd_style_set_shadow_color(&theme->styles.btn, ltd_palette_main(LTD_PALETTE_GREY));
        ltd_style_set_shadow_width(&theme->styles.btn, LTD_DPX(3));
        ltd_style_set_shadow_opa(&theme->styles.btn, LTD_OPA_50);
        ltd_style_set_shadow_offset_y(&theme->styles.btn, _LTD_DPX_CALC(theme->disp_dpi, LTD_DPX(4)));
    }
    ltd_style_set_text_color(&theme->styles.btn, theme->color_text);
    ltd_style_set_pad_hor(&theme->styles.btn, PAD_DEF);
    ltd_style_set_pad_ver(&theme->styles.btn, PAD_SMALL);
    ltd_style_set_pad_column(&theme->styles.btn, _LTD_DPX_CALC(theme->disp_dpi, 5));
    ltd_style_set_pad_row(&theme->styles.btn, _LTD_DPX_CALC(theme->disp_dpi, 5));

    ltd_color_filter_dsc_init(&theme->dark_filter, dark_color_filter_cb);
    ltd_color_filter_dsc_init(&theme->grey_filter, grey_filter_cb);

    style_init_reset(&theme->styles.pressed);
    ltd_style_set_color_filter_dsc(&theme->styles.pressed, &theme->dark_filter);
    ltd_style_set_color_filter_opa(&theme->styles.pressed, 35);

    style_init_reset(&theme->styles.disabled);
    ltd_style_set_color_filter_dsc(&theme->styles.disabled, &theme->grey_filter);
    ltd_style_set_color_filter_opa(&theme->styles.disabled, LTD_OPA_50);

    style_init_reset(&theme->styles.clip_corner);
    ltd_style_set_clip_corner(&theme->styles.clip_corner, true);
    ltd_style_set_border_post(&theme->styles.clip_corner, true);

    style_init_reset(&theme->styles.pad_normal);
    ltd_style_set_pad_all(&theme->styles.pad_normal, PAD_DEF);
    ltd_style_set_pad_row(&theme->styles.pad_normal, PAD_DEF);
    ltd_style_set_pad_column(&theme->styles.pad_normal, PAD_DEF);

    style_init_reset(&theme->styles.margin_normal);
    ltd_style_set_pad_all(&theme->styles.margin_normal, MARGIN_DEF);
    ltd_style_set_pad_row(&theme->styles.margin_normal, MARGIN_DEF);
    ltd_style_set_pad_column(&theme->styles.margin_normal, MARGIN_DEF);

    style_init_reset(&theme->styles.pad_small);
    ltd_style_set_pad_all(&theme->styles.pad_small, PAD_SMALL);
    ltd_style_set_pad_gap(&theme->styles.pad_small, PAD_SMALL);

    style_init_reset(&theme->styles.margin_small);
    ltd_style_set_margin_top(&theme->styles.margin_small, MARGIN_SMALL);
    ltd_style_set_margin_bottom(&theme->styles.margin_small, MARGIN_SMALL);
    ltd_style_set_margin_left(&theme->styles.margin_small, MARGIN_SMALL);
    ltd_style_set_margin_right(&theme->styles.margin_small, MARGIN_SMALL);

    style_init_reset(&theme->styles.pad_gap);
    ltd_style_set_pad_row(&theme->styles.pad_gap, _LTD_DPX_CALC(theme->disp_dpi, 10));
    ltd_style_set_pad_column(&theme->styles.pad_gap, _LTD_DPX_CALC(theme->disp_dpi, 10));

    style_init_reset(&theme->styles.line_space_large);
    ltd_style_set_text_line_space(&theme->styles.line_space_large, _LTD_DPX_CALC(theme->disp_dpi, 20));

    style_init_reset(&theme->styles.text_align_center);
    ltd_style_set_text_align(&theme->styles.text_align_center, LTD_TEXT_ALIGN_CENTER);

    style_init_reset(&theme->styles.pad_zero);
    ltd_style_set_pad_all(&theme->styles.pad_zero, 0);
    ltd_style_set_pad_row(&theme->styles.pad_zero, 0);
    ltd_style_set_pad_column(&theme->styles.pad_zero, 0);

    style_init_reset(&theme->styles.margin_zero);
    ltd_style_set_margin_top(&theme->styles.margin_zero, 0);
    ltd_style_set_margin_bottom(&theme->styles.margin_zero, 0);
    ltd_style_set_margin_left(&theme->styles.margin_zero, 0);
    ltd_style_set_margin_right(&theme->styles.margin_zero, 0);

    style_init_reset(&theme->styles.pad_tiny);
    ltd_style_set_pad_all(&theme->styles.pad_tiny, PAD_TINY);
    ltd_style_set_pad_row(&theme->styles.pad_tiny, PAD_TINY);
    ltd_style_set_pad_column(&theme->styles.pad_tiny, PAD_TINY);

    style_init_reset(&theme->styles.margin_tiny);
    ltd_style_set_margin_top(&theme->styles.margin_tiny, MARGIN_TINY);
    ltd_style_set_margin_bottom(&theme->styles.margin_tiny, MARGIN_TINY);
    ltd_style_set_margin_left(&theme->styles.margin_tiny, MARGIN_TINY);
    ltd_style_set_margin_right(&theme->styles.margin_tiny, MARGIN_TINY);

    style_init_reset(&theme->styles.bg_color_primary);
    ltd_style_set_bg_color(&theme->styles.bg_color_primary, theme->base.color_primary);
    ltd_style_set_text_color(&theme->styles.bg_color_primary, ltd_color_white());
    ltd_style_set_bg_opa(&theme->styles.bg_color_primary, LTD_OPA_COVER);

    style_init_reset(&theme->styles.bg_color_primary_muted);
    ltd_style_set_bg_color(&theme->styles.bg_color_primary_muted, theme->base.color_primary);
    ltd_style_set_text_color(&theme->styles.bg_color_primary_muted, theme->base.color_primary);
    ltd_style_set_bg_opa(&theme->styles.bg_color_primary_muted, LTD_OPA_20);

    style_init_reset(&theme->styles.bg_color_secondary);
    ltd_style_set_bg_color(&theme->styles.bg_color_secondary, theme->base.color_secondary);
    ltd_style_set_text_color(&theme->styles.bg_color_secondary, ltd_color_white());
    ltd_style_set_bg_opa(&theme->styles.bg_color_secondary, LTD_OPA_COVER);

    style_init_reset(&theme->styles.bg_color_secondary_muted);
    ltd_style_set_bg_color(&theme->styles.bg_color_secondary_muted, theme->base.color_secondary);
    ltd_style_set_text_color(&theme->styles.bg_color_secondary_muted, theme->base.color_secondary);
    ltd_style_set_bg_opa(&theme->styles.bg_color_secondary_muted, LTD_OPA_20);

    style_init_reset(&theme->styles.bg_color_grey);
    ltd_style_set_bg_color(&theme->styles.bg_color_grey, theme->color_grey);
    ltd_style_set_bg_opa(&theme->styles.bg_color_grey, LTD_OPA_COVER);
    ltd_style_set_text_color(&theme->styles.bg_color_grey, theme->color_text);

    style_init_reset(&theme->styles.bg_color_white);
    ltd_style_set_bg_color(&theme->styles.bg_color_white, theme->color_card);
    ltd_style_set_bg_opa(&theme->styles.bg_color_white, LTD_OPA_COVER);
    ltd_style_set_text_color(&theme->styles.bg_color_white, theme->color_text);

    style_init_reset(&theme->styles.circle);
    ltd_style_set_radius(&theme->styles.circle, LTD_RADIUS_CIRCLE);

    style_init_reset(&theme->styles.no_radius);
    ltd_style_set_radius(&theme->styles.no_radius, 0);

#if CONFIG_GROW_ON_PRESS
    style_init_reset(&theme->styles.grow);
    ltd_style_set_transform_width(&theme->styles.grow, _LTD_DPX_CALC(theme->disp_dpi, 3));
    ltd_style_set_transform_height(&theme->styles.grow, _LTD_DPX_CALC(theme->disp_dpi, 3));
#endif

    style_init_reset(&theme->styles.knob);
    ltd_style_set_bg_color(&theme->styles.knob, theme->base.color_primary);
    ltd_style_set_bg_opa(&theme->styles.knob, LTD_OPA_COVER);
    ltd_style_set_pad_all(&theme->styles.knob, _LTD_DPX_CALC(theme->disp_dpi, 6));
    ltd_style_set_radius(&theme->styles.knob, LTD_RADIUS_CIRCLE);

    style_init_reset(&theme->styles.anim);
    ltd_style_set_anim_duration(&theme->styles.anim, 200);

    style_init_reset(&theme->styles.anim_fast);
    ltd_style_set_anim_duration(&theme->styles.anim_fast, 120);

    // arc theme
    style_init_reset(&theme->styles.arc_indic);
    ltd_style_set_arc_color(&theme->styles.arc_indic, theme->color_grey);
    ltd_style_set_arc_width(&theme->styles.arc_indic, _LTD_DPX_CALC(theme->disp_dpi, 15));
    ltd_style_set_arc_rounded(&theme->styles.arc_indic, true);

    style_init_reset(&theme->styles.arc_indic_primary);
    ltd_style_set_arc_color(&theme->styles.arc_indic_primary, theme->base.color_primary);

#ifdef CONFIG_USE_DROPDOWN
    style_init_reset(&theme->styles.dropdown_list);
    ltd_style_set_max_height(&theme->styles.dropdown_list, CONFIG_DPI * 2);
#endif
#ifdef CONFIG_USE_CHECKBOX
    style_init_reset(&theme->styles.cb_marker);
    ltd_style_set_pad_all(&theme->styles.cb_marker, _LTD_DPX_CALC(theme->disp_dpi, 3));
    ltd_style_set_border_width(&theme->styles.cb_marker, BORDER_WIDTH);
    ltd_style_set_border_color(&theme->styles.cb_marker, theme->base.color_primary);
    ltd_style_set_bg_color(&theme->styles.cb_marker, theme->color_card);
    ltd_style_set_bg_opa(&theme->styles.cb_marker, LTD_OPA_COVER);
    ltd_style_set_radius(&theme->styles.cb_marker, RADIUS_DEFAULT / 2);

    style_init_reset(&theme->styles.cb_marker_checked);
    ltd_style_set_bg_image_src(&theme->styles.cb_marker_checked, LTD_SYMBOL_OK);
    ltd_style_set_text_color(&theme->styles.cb_marker_checked, ltd_color_white());
    ltd_style_set_text_font(&theme->styles.cb_marker_checked, theme->base.font_small);
#endif

    // switch theme
    style_init_reset(&theme->styles.switch_knob);
    ltd_style_set_pad_all(&theme->styles.switch_knob, - _LTD_DPX_CALC(theme->disp_dpi, 4));
    ltd_style_set_bg_color(&theme->styles.switch_knob, ltd_color_white());

    // line theme
    style_init_reset(&theme->styles.line);
    ltd_style_set_line_width(&theme->styles.line, 1);
    ltd_style_set_line_color(&theme->styles.line, theme->color_text);

#ifdef CONFIG_USE_CHART
    style_init_reset(&theme->styles.chart_bg);
    ltd_style_set_border_post(&theme->styles.chart_bg, false);
    ltd_style_set_pad_column(&theme->styles.chart_bg, _LTD_DPX_CALC(theme->disp_dpi, 10));
    ltd_style_set_line_color(&theme->styles.chart_bg, theme->color_grey);

    style_init_reset(&theme->styles.chart_series);
    ltd_style_set_line_width(&theme->styles.chart_series, _LTD_DPX_CALC(theme->disp_dpi, 3));
    ltd_style_set_radius(&theme->styles.chart_series, _LTD_DPX_CALC(theme->disp_dpi, 3));

    int32_t chart_size = _LTD_DPX_CALC(theme->disp_dpi, 8);
    ltd_style_set_size(&theme->styles.chart_series, chart_size, chart_size);
    ltd_style_set_pad_column(&theme->styles.chart_series, _LTD_DPX_CALC(theme->disp_dpi, 2));

    style_init_reset(&theme->styles.chart_indic);
    ltd_style_set_radius(&theme->styles.chart_indic, LTD_RADIUS_CIRCLE);
    ltd_style_set_size(&theme->styles.chart_indic, chart_size, chart_size);
    ltd_style_set_bg_color(&theme->styles.chart_indic, theme->base.color_primary);
    ltd_style_set_bg_opa(&theme->styles.chart_indic, LTD_OPA_COVER);
#endif

#ifdef CONFIG_USE_MENU
    style_init_reset(&theme->styles.menu_bg);
    ltd_style_set_pad_all(&theme->styles.menu_bg, 0);
    ltd_style_set_pad_gap(&theme->styles.menu_bg, 0);
    ltd_style_set_radius(&theme->styles.menu_bg, 0);
    ltd_style_set_clip_corner(&theme->styles.menu_bg, true);
    ltd_style_set_border_side(&theme->styles.menu_bg, LTD_BORDER_SIDE_NONE);

    style_init_reset(&theme->styles.menu_section);
    ltd_style_set_radius(&theme->styles.menu_section, RADIUS_DEFAULT);
    ltd_style_set_clip_corner(&theme->styles.menu_section, true);
    ltd_style_set_bg_opa(&theme->styles.menu_section, LTD_OPA_COVER);
    ltd_style_set_bg_color(&theme->styles.menu_section, theme->color_card);
    ltd_style_set_text_color(&theme->styles.menu_section, theme->color_text);

    style_init_reset(&theme->styles.menu_cont);
    ltd_style_set_pad_hor(&theme->styles.menu_cont, PAD_SMALL);
    ltd_style_set_pad_ver(&theme->styles.menu_cont, PAD_SMALL);
    ltd_style_set_pad_gap(&theme->styles.menu_cont, PAD_SMALL);
    ltd_style_set_border_width(&theme->styles.menu_cont, _LTD_DPX_CALC(theme->disp_dpi, 1));
    ltd_style_set_border_opa(&theme->styles.menu_cont, LTD_OPA_10);
    ltd_style_set_border_color(&theme->styles.menu_cont, theme->color_text);
    ltd_style_set_border_side(&theme->styles.menu_cont, LTD_BORDER_SIDE_NONE);

    style_init_reset(&theme->styles.menu_sidebar_cont);
    ltd_style_set_pad_all(&theme->styles.menu_sidebar_cont, 0);
    ltd_style_set_pad_gap(&theme->styles.menu_sidebar_cont, 0);
    ltd_style_set_border_width(&theme->styles.menu_sidebar_cont, _LTD_DPX_CALC(theme->disp_dpi, 1));
    ltd_style_set_border_opa(&theme->styles.menu_sidebar_cont, LTD_OPA_10);
    ltd_style_set_border_color(&theme->styles.menu_sidebar_cont, theme->color_text);
    ltd_style_set_border_side(&theme->styles.menu_sidebar_cont, LTD_BORDER_SIDE_RIGHT);

    style_init_reset(&theme->styles.menu_main_cont);
    ltd_style_set_pad_all(&theme->styles.menu_main_cont, 0);
    ltd_style_set_pad_gap(&theme->styles.menu_main_cont, 0);

    style_init_reset(&theme->styles.menu_header_cont);
    ltd_style_set_pad_hor(&theme->styles.menu_header_cont, PAD_SMALL);
    ltd_style_set_pad_ver(&theme->styles.menu_header_cont, PAD_TINY);
    ltd_style_set_pad_gap(&theme->styles.menu_header_cont, PAD_SMALL);

    style_init_reset(&theme->styles.menu_header_btn);
    ltd_style_set_pad_hor(&theme->styles.menu_header_btn, PAD_TINY);
    ltd_style_set_pad_ver(&theme->styles.menu_header_btn, PAD_TINY);
    ltd_style_set_shadow_opa(&theme->styles.menu_header_btn, LTD_OPA_TRANSP);
    ltd_style_set_bg_opa(&theme->styles.menu_header_btn, LTD_OPA_TRANSP);
    ltd_style_set_text_color(&theme->styles.menu_header_btn, theme->color_text);

    style_init_reset(&theme->styles.menu_page);
    ltd_style_set_pad_hor(&theme->styles.menu_page, 0);
    ltd_style_set_pad_gap(&theme->styles.menu_page, 0);

    style_init_reset(&theme->styles.menu_pressed);
    ltd_style_set_bg_opa(&theme->styles.menu_pressed, LTD_OPA_20);
    ltd_style_set_bg_color(&theme->styles.menu_pressed, ltd_palette_main(LTD_PALETTE_GREY));

    style_init_reset(&theme->styles.menu_separator);
    ltd_style_set_bg_opa(&theme->styles.menu_separator, LTD_OPA_TRANSP);
    ltd_style_set_pad_ver(&theme->styles.menu_separator, PAD_TINY);
#endif

#ifdef CONFIG_USE_TABLE
    style_init_reset(&theme->styles.table_cell);
    ltd_style_set_border_width(&theme->styles.table_cell, _LTD_DPX_CALC(theme->disp_dpi, 1));
    ltd_style_set_border_color(&theme->styles.table_cell, theme->color_grey);
    ltd_style_set_border_side(&theme->styles.table_cell, LTD_BORDER_SIDE_TOP | LTD_BORDER_SIDE_BOTTOM);
#endif

#ifdef CONFIG_USE_INPUT
    style_init_reset(&theme->styles.ta_cursor);
    ltd_style_set_border_color(&theme->styles.ta_cursor, theme->color_text);
    ltd_style_set_border_width(&theme->styles.ta_cursor, _LTD_DPX_CALC(theme->disp_dpi, 2));
    ltd_style_set_pad_left(&theme->styles.ta_cursor, - _LTD_DPX_CALC(theme->disp_dpi, 1));
    ltd_style_set_border_side(&theme->styles.ta_cursor, LTD_BORDER_SIDE_LEFT);
    ltd_style_set_anim_duration(&theme->styles.ta_cursor, 400);

    style_init_reset(&theme->styles.ta_placeholder);
    ltd_style_set_text_color(&theme->styles.ta_placeholder,
                            (theme->base.flags & MODE_DARK) ? ltd_palette_darken(LTD_PALETTE_GREY,
                                                                                2) : ltd_palette_lighten(LTD_PALETTE_GREY, 1));
#endif

#ifdef CONFIG_USE_CALENDAR
    style_init_reset(&theme->styles.calendar_btnm_bg);
    ltd_style_set_pad_all(&theme->styles.calendar_btnm_bg, PAD_SMALL);
    ltd_style_set_pad_gap(&theme->styles.calendar_btnm_bg, PAD_SMALL / 2);

    style_init_reset(&theme->styles.calendar_btnm_day);
    ltd_style_set_border_width(&theme->styles.calendar_btnm_day, _LTD_DPX_CALC(theme->disp_dpi, 1));
    ltd_style_set_border_color(&theme->styles.calendar_btnm_day, theme->color_grey);
    ltd_style_set_bg_color(&theme->styles.calendar_btnm_day, theme->color_card);
    ltd_style_set_bg_opa(&theme->styles.calendar_btnm_day, LTD_OPA_20);

    style_init_reset(&theme->styles.calendar_header);
    ltd_style_set_pad_hor(&theme->styles.calendar_header, PAD_SMALL);
    ltd_style_set_pad_top(&theme->styles.calendar_header, PAD_SMALL);
    ltd_style_set_pad_bottom(&theme->styles.calendar_header, PAD_TINY);
    ltd_style_set_pad_gap(&theme->styles.calendar_header, PAD_SMALL);
#endif

#ifdef CONFIG_USE_MSGBOX
    style_init_reset(&theme->styles.msgbox_backdrop_bg);
    ltd_style_set_bg_color(&theme->styles.msgbox_backdrop_bg, ltd_palette_main(LTD_PALETTE_GREY));
    ltd_style_set_bg_opa(&theme->styles.msgbox_backdrop_bg, LTD_OPA_50);
#endif
#ifdef CONFIG_USE_KEYBOARD
    style_init_reset(&theme->styles.keyboard_button_bg);
    ltd_style_set_shadow_width(&theme->styles.keyboard_button_bg, 0);
    ltd_style_set_radius(&theme->styles.keyboard_button_bg,
                        theme->disp_size == DISP_SMALL ? RADIUS_DEFAULT / 2 : RADIUS_DEFAULT);
#endif

#ifdef CONFIG_USE_TABVIEW
    style_init_reset(&theme->styles.tab_btn);
    ltd_style_set_border_color(&theme->styles.tab_btn, theme->base.color_primary);
    ltd_style_set_border_width(&theme->styles.tab_btn, BORDER_WIDTH * 2);
    ltd_style_set_border_side(&theme->styles.tab_btn, LTD_BORDER_SIDE_BOTTOM);
    ltd_style_set_pad_top(&theme->styles.tab_btn, BORDER_WIDTH * 2);

    style_init_reset(&theme->styles.tab_bg_focus);
    ltd_style_set_outline_pad(&theme->styles.tab_bg_focus, -BORDER_WIDTH);
#endif

#ifdef CONFIG_USE_LIST
    style_init_reset(&theme->styles.list_bg);
    ltd_style_set_pad_hor(&theme->styles.list_bg, PAD_DEF);
    ltd_style_set_pad_ver(&theme->styles.list_bg, 0);
    ltd_style_set_pad_gap(&theme->styles.list_bg, 0);
    ltd_style_set_clip_corner(&theme->styles.list_bg, true);

    style_init_reset(&theme->styles.list_btn);
    ltd_style_set_border_color(&theme->styles.list_btn, theme->color_grey);
    ltd_style_set_border_side(&theme->styles.list_btn, LTD_BORDER_SIDE_BOTTOM);
    ltd_style_set_pad_all(&theme->styles.list_btn, PAD_SMALL);
    ltd_style_set_pad_column(&theme->styles.list_btn, PAD_SMALL);
    // ltd_style_set_border_width(&theme->styles.list_btn, _LTD_DPX_CALC(theme->disp_dpi, 1));
    ltd_style_set_border_width(&theme->styles.list_btn, 0);

    style_init_reset(&theme->styles.list_item_grow);
    ltd_style_set_transform_width(&theme->styles.list_item_grow, PAD_DEF);
#endif

#ifdef CONFIG_USE_SCALE
    style_init_reset(&theme->styles.scale);
    ltd_style_set_line_color(&theme->styles.scale, theme->color_text);
    ltd_style_set_line_width(&theme->styles.scale, LTD_DPX(2));
    ltd_style_set_arc_color(&theme->styles.scale, theme->color_text);
    ltd_style_set_arc_width(&theme->styles.scale, LTD_DPX(2));
#endif
}

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

ltd_theme_t * ltd_theme_default_init(ltd_display_t * disp, ltd_color_t color_primary, ltd_color_t color_secondary, bool dark,
                                   const ltd_font_t * font)
{
    /*This trick is required only to avoid the garbage collection of
     *styles' data if sinxos is used in a binding (e.g. Micropython)
     *In a general case styles could be in a simple `static ltd_style_t my_style...` variables*/

    if(!ltd_theme_default_is_inited()) {
        theme_def = calloc(1, sizeof(my_theme_t));
    }

    my_theme_t * theme = theme_def;

    ltd_display_t * new_disp = disp == NULL ? ltd_display_get_default() : disp;
    int32_t new_dpi = ltd_display_get_dpi(new_disp);
    int32_t hor_res = ltd_display_get_horizontal_resolution(new_disp);
    disp_size_t new_size;

    if(hor_res <= 320) new_size = DISP_SMALL;
    else if(hor_res < 720) new_size = DISP_MEDIUM;
    else new_size = DISP_LARGE;

    /* check theme information whether will change or not*/
    if(theme->inited && theme->disp_dpi == new_dpi &&
       theme->disp_size == new_size &&
       ltd_color_eq(theme->base.color_primary, color_primary) &&
       ltd_color_eq(theme->base.color_secondary, color_secondary) &&
       (theme->base.flags == dark ? MODE_DARK : 0) &&
       theme->base.font_small == font) {
        return (ltd_theme_t *) theme;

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

    if(disp == NULL || ltd_display_get_theme(disp) == (ltd_theme_t *)theme) ltd_obj_report_style_change(NULL);

    theme->inited = true;

    return (ltd_theme_t *) theme;
}

void ltd_theme_default_deinit(void)
{
    my_theme_t * theme = theme_def;
    if(theme) {
        if(theme->inited) {
            ltd_style_t * theme_styles = (ltd_style_t *)(&(theme->styles));
            uint32_t i;
            for(i = 0; i < sizeof(my_theme_styles_t) / sizeof(ltd_style_t); i++) {
                ltd_style_reset(theme_styles + i);
            }

        }
        free(theme_def);
        theme_def = NULL;
    }
}

ltd_theme_t * ltd_theme_default_get(void)
{
    if(!ltd_theme_default_is_inited()) {
        return NULL;
    }

    return (ltd_theme_t *)theme_def;
}

bool ltd_theme_default_is_inited(void)
{
    my_theme_t * theme = theme_def;
    if(theme == NULL) return false;
    return theme->inited;
}

static void theme_apply(ltd_theme_t * th, ltd_obj_t * obj)
{
    my_theme_t * theme = theme_def;

    if(ltd_obj_get_parent(obj) == NULL) {
        ltd_obj_add_style(obj, &theme->styles.scr, 0);
        ltd_obj_add_style(obj, &theme->styles.scrollbar, LTD_PART_SCROLLBAR);
        ltd_obj_add_style(obj, &theme->styles.scrollbar_scrolled, LTD_PART_SCROLLBAR | LTD_STATE_SCROLLED);
        return;
    }

    if(ltd_obj_check_type(obj, &ltd_obj_class)) {
#ifdef CONFIG_USE_TABVIEW
        ltd_obj_t * parent = ltd_obj_get_parent(obj);
        /*Tabview content area*/
        if(parent && ltd_obj_check_type(parent, &ltd_tablist_class) && ltd_obj_get_index(obj) == 1) {
            return;
        }
        /*Tabview button container*/
        else if(ltd_obj_check_type(parent, &ltd_tablist_class) && ltd_obj_get_index(obj) == 0) {
            ltd_obj_add_style(obj, &theme->styles.bg_color_white, 0);
            ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_STATE_FOCUS_KEY);
            ltd_obj_add_style(obj, &theme->styles.tab_bg_focus, LTD_STATE_FOCUS_KEY);
            return;
        }
        /*Tabview pages*/
        else if(parent && ltd_obj_check_type(ltd_obj_get_parent(parent), &ltd_tablist_class)) {
            ltd_obj_add_style(obj, &theme->styles.pad_normal, 0);
            ltd_obj_add_style(obj, &theme->styles.scrollbar, LTD_PART_SCROLLBAR);
            ltd_obj_add_style(obj, &theme->styles.scrollbar_scrolled, LTD_PART_SCROLLBAR | LTD_STATE_SCROLLED);
            return;
        }
#endif

#ifdef CONFIG_USE_WIN
        /*Header*/
        if(ltd_obj_get_index(obj) == 0 && ltd_obj_check_type(ltd_obj_get_parent(obj), &ltd_win_class)) {
            ltd_obj_add_style(obj, &theme->styles.bg_color_grey, 0);
            ltd_obj_add_style(obj, &theme->styles.pad_tiny, 0);
            return;
        }
        /*Content*/
        else if(ltd_obj_get_index(obj) == 1 && ltd_obj_check_type(ltd_obj_get_parent(obj), &ltd_win_class)) {
            ltd_obj_add_style(obj, &theme->styles.scr, 0);
            ltd_obj_add_style(obj, &theme->styles.pad_normal, 0);
            ltd_obj_add_style(obj, &theme->styles.scrollbar, LTD_PART_SCROLLBAR);
            ltd_obj_add_style(obj, &theme->styles.scrollbar_scrolled, LTD_PART_SCROLLBAR | LTD_STATE_SCROLLED);
            return;
        }
#endif

#ifdef CONFIG_USE_CALENDAR
        if(ltd_obj_check_type(ltd_obj_get_parent(obj), &ltd_calendar_class)) {
            /*No style*/
            return;
        }
#endif

        ltd_obj_add_style(obj, &theme->styles.card, 0);
        ltd_obj_add_style(obj, &theme->styles.scrollbar, LTD_PART_SCROLLBAR);
        ltd_obj_add_style(obj, &theme->styles.scrollbar_scrolled, LTD_PART_SCROLLBAR | LTD_STATE_SCROLLED);
    }
#ifdef CONFIG_USE_BUTTON
    else if(ltd_obj_check_type(obj, &ltd_button_class)) {

#ifdef CONFIG_USE_TABVIEW
        ltd_obj_t * parent = ltd_obj_get_parent(obj);
        if(parent && ltd_obj_get_index(parent) == 0) { /*Tabview header*/
            if(ltd_obj_check_type(ltd_obj_get_parent(parent), &ltd_tablist_class)) {
                ltd_obj_add_style(obj, &theme->styles.pressed, LTD_STATE_PRESSED);
                ltd_obj_add_style(obj, &theme->styles.bg_color_primary_muted, LTD_STATE_CHECKED);
                ltd_obj_add_style(obj, &theme->styles.tab_btn, LTD_STATE_CHECKED);
                ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_STATE_FOCUS_KEY);
                ltd_obj_add_style(obj, &theme->styles.outline_secondary, LTD_STATE_EDITED);
                ltd_obj_add_style(obj, &theme->styles.tab_bg_focus, LTD_STATE_FOCUS_KEY);
                return;
            }
        }
#endif
        ltd_obj_add_style(obj, &theme->styles.btn, 0);
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary, 0);
        ltd_obj_add_style(obj, &theme->styles.transition_delayed, 0);
        ltd_obj_add_style(obj, &theme->styles.pressed, LTD_STATE_PRESSED);
        ltd_obj_add_style(obj, &theme->styles.transition_normal, LTD_STATE_PRESSED);
        ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_STATE_FOCUS_KEY);

#if CONFIG_GROW_ON_PRESS
        ltd_obj_add_style(obj, &theme->styles.grow, LTD_STATE_PRESSED);
#endif
        ltd_obj_add_style(obj, &theme->styles.bg_color_secondary, LTD_STATE_CHECKED);
        ltd_obj_add_style(obj, &theme->styles.disabled, LTD_STATE_DISABLED);

#ifdef CONFIG_USE_MENU
        if(ltd_obj_check_type(ltd_obj_get_parent(obj), &ltd_menu_sidebar_header_cont_class) ||
            ltd_obj_check_type(ltd_obj_get_parent(obj), &ltd_menu_main_header_cont_class)) {
            ltd_obj_add_style(obj, &theme->styles.menu_header_btn, 0);
            ltd_obj_add_style(obj, &theme->styles.menu_pressed, LTD_STATE_PRESSED);
        }
#endif
    }
#endif


    // apply line theme
    else if(ltd_obj_check_type(obj, &ltd_line_class)) {
        ltd_obj_add_style(obj, &theme->styles.line, 0);
    }

#ifdef CONFIG_USE_BUTTONMATRIX
    else if(ltd_obj_check_type(obj, &ltd_buttonmatrix_class)) {

#ifdef CONFIG_USE_CALENDAR
        if(ltd_obj_check_type(ltd_obj_get_parent(obj), &ltd_calendar_class)) {
            ltd_obj_add_style(obj, &theme->styles.calendar_btnm_bg, 0);
            ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_STATE_FOCUS_KEY);
            ltd_obj_add_style(obj, &theme->styles.outline_secondary, LTD_STATE_EDITED);
            ltd_obj_add_style(obj, &theme->styles.calendar_btnm_day, LTD_PART_ITEMS);
            ltd_obj_add_style(obj, &theme->styles.pressed, LTD_PART_ITEMS | LTD_STATE_PRESSED);
            ltd_obj_add_style(obj, &theme->styles.disabled, LTD_PART_ITEMS | LTD_STATE_DISABLED);
            ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_PART_ITEMS | LTD_STATE_FOCUS_KEY);
            ltd_obj_add_style(obj, &theme->styles.outline_secondary, LTD_PART_ITEMS | LTD_STATE_EDITED);
            return;
        }
#endif
        ltd_obj_add_style(obj, &theme->styles.card, 0);
        ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_STATE_FOCUS_KEY);
        ltd_obj_add_style(obj, &theme->styles.outline_secondary, LTD_STATE_EDITED);
        ltd_obj_add_style(obj, &theme->styles.btn, LTD_PART_ITEMS);
        ltd_obj_add_style(obj, &theme->styles.disabled, LTD_PART_ITEMS | LTD_STATE_DISABLED);
        ltd_obj_add_style(obj, &theme->styles.pressed, LTD_PART_ITEMS | LTD_STATE_PRESSED);
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary, LTD_PART_ITEMS | LTD_STATE_CHECKED);
        ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_PART_ITEMS | LTD_STATE_FOCUS_KEY);
        ltd_obj_add_style(obj, &theme->styles.outline_secondary, LTD_PART_ITEMS | LTD_STATE_EDITED);
    }
#endif

#ifdef CONFIG_USE_BAR
    else if(ltd_obj_check_type(obj, &ltd_bar_class)) {
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary_muted, 0);
        ltd_obj_add_style(obj, &theme->styles.circle, 0);
        ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_STATE_FOCUS_KEY);
        ltd_obj_add_style(obj, &theme->styles.outline_secondary, LTD_STATE_EDITED);
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary, LTD_PART_INDICATOR);
        ltd_obj_add_style(obj, &theme->styles.circle, LTD_PART_INDICATOR);
    }
#endif

#ifdef CONFIG_USE_SLIDER
    else if(ltd_obj_check_type(obj, &ltd_slider_class)) {
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary_muted, 0);
        ltd_obj_add_style(obj, &theme->styles.circle, 0);
        ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_STATE_FOCUS_KEY);
        ltd_obj_add_style(obj, &theme->styles.outline_secondary, LTD_STATE_EDITED);
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary, LTD_PART_INDICATOR);
        ltd_obj_add_style(obj, &theme->styles.circle, LTD_PART_INDICATOR);
        ltd_obj_add_style(obj, &theme->styles.knob, LTD_PART_KNOB);
#if CONFIG_GROW_ON_PRESS
        ltd_obj_add_style(obj, &theme->styles.grow, LTD_PART_KNOB | LTD_STATE_PRESSED);
#endif
        ltd_obj_add_style(obj, &theme->styles.transition_delayed, LTD_PART_KNOB);
        ltd_obj_add_style(obj, &theme->styles.transition_normal, LTD_PART_KNOB | LTD_STATE_PRESSED);
    }
#endif

#ifdef CONFIG_USE_TABLE
    else if(ltd_obj_check_type(obj, &ltd_table_class)) {
        ltd_obj_add_style(obj, &theme->styles.card, 0);
        ltd_obj_add_style(obj, &theme->styles.pad_zero, 0);
        ltd_obj_add_style(obj, &theme->styles.no_radius, 0);
        ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_STATE_FOCUS_KEY);
        ltd_obj_add_style(obj, &theme->styles.outline_secondary, LTD_STATE_EDITED);
        ltd_obj_add_style(obj, &theme->styles.scrollbar, LTD_PART_SCROLLBAR);
        ltd_obj_add_style(obj, &theme->styles.scrollbar_scrolled, LTD_PART_SCROLLBAR | LTD_STATE_SCROLLED);
        ltd_obj_add_style(obj, &theme->styles.bg_color_white, LTD_PART_ITEMS);
        ltd_obj_add_style(obj, &theme->styles.table_cell, LTD_PART_ITEMS);
        ltd_obj_add_style(obj, &theme->styles.pad_normal, LTD_PART_ITEMS);
        ltd_obj_add_style(obj, &theme->styles.pressed, LTD_PART_ITEMS | LTD_STATE_PRESSED);
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary, LTD_PART_ITEMS | LTD_STATE_FOCUS_KEY);
        ltd_obj_add_style(obj, &theme->styles.bg_color_secondary, LTD_PART_ITEMS | LTD_STATE_EDITED);
    }
#endif

#ifdef CONFIG_USE_CHECKBOX
    else if(ltd_obj_check_type(obj, &ltd_checkbox_class)) {
        ltd_obj_add_style(obj, &theme->styles.pad_gap, 0);
        ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_STATE_FOCUS_KEY);
        ltd_obj_add_style(obj, &theme->styles.disabled, LTD_PART_INDICATOR | LTD_STATE_DISABLED);
        ltd_obj_add_style(obj, &theme->styles.cb_marker, LTD_PART_INDICATOR);
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary, LTD_PART_INDICATOR | LTD_STATE_CHECKED);
        ltd_obj_add_style(obj, &theme->styles.cb_marker_checked, LTD_PART_INDICATOR | LTD_STATE_CHECKED);
        ltd_obj_add_style(obj, &theme->styles.pressed, LTD_PART_INDICATOR | LTD_STATE_PRESSED);
#if CONFIG_GROW_ON_PRESS
        ltd_obj_add_style(obj, &theme->styles.grow, LTD_PART_INDICATOR | LTD_STATE_PRESSED);
#endif
        ltd_obj_add_style(obj, &theme->styles.transition_normal, LTD_PART_INDICATOR | LTD_STATE_PRESSED);
        ltd_obj_add_style(obj, &theme->styles.transition_delayed, LTD_PART_INDICATOR);
    }
#endif

    // switch theme settings
    else if(ltd_obj_check_type(obj, &ltd_switch_class)) {
        ltd_obj_add_style(obj, &theme->styles.bg_color_grey, 0);
        ltd_obj_add_style(obj, &theme->styles.circle, 0);
        ltd_obj_add_style(obj, &theme->styles.anim_fast, 0);
        ltd_obj_add_style(obj, &theme->styles.disabled, LTD_STATE_DISABLED);
        ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_STATE_FOCUS_KEY);
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary, LTD_PART_INDICATOR | LTD_STATE_CHECKED);
        ltd_obj_add_style(obj, &theme->styles.circle, LTD_PART_INDICATOR);
        ltd_obj_add_style(obj, &theme->styles.disabled, LTD_PART_INDICATOR | LTD_STATE_DISABLED);
        ltd_obj_add_style(obj, &theme->styles.knob, LTD_PART_KNOB);
        ltd_obj_add_style(obj, &theme->styles.bg_color_white, LTD_PART_KNOB);
        ltd_obj_add_style(obj, &theme->styles.switch_knob, LTD_PART_KNOB);
        ltd_obj_add_style(obj, &theme->styles.disabled, LTD_PART_KNOB | LTD_STATE_DISABLED);

        ltd_obj_add_style(obj, &theme->styles.transition_normal, LTD_PART_INDICATOR | LTD_STATE_CHECKED);
        ltd_obj_add_style(obj, &theme->styles.transition_normal, LTD_PART_INDICATOR);
    }

#ifdef CONFIG_USE_CHART
    else if(ltd_obj_check_type(obj, &ltd_chart_class)) {
        ltd_obj_add_style(obj, &theme->styles.card, 0);
        ltd_obj_add_style(obj, &theme->styles.pad_small, 0);
        ltd_obj_add_style(obj, &theme->styles.chart_bg, 0);
        ltd_obj_add_style(obj, &theme->styles.scrollbar, LTD_PART_SCROLLBAR);
        ltd_obj_add_style(obj, &theme->styles.scrollbar_scrolled, LTD_PART_SCROLLBAR | LTD_STATE_SCROLLED);
        ltd_obj_add_style(obj, &theme->styles.chart_series, LTD_PART_ITEMS);
        ltd_obj_add_style(obj, &theme->styles.chart_indic, LTD_PART_INDICATOR);
        ltd_obj_add_style(obj, &theme->styles.chart_series, LTD_PART_CURSOR);
    }
#endif

#ifdef CONFIG_USE_ROLLER
    else if(ltd_obj_check_type(obj, &ltd_roller_class)) {
        ltd_obj_add_style(obj, &theme->styles.card, 0);
        ltd_obj_add_style(obj, &theme->styles.anim, 0);
        ltd_obj_add_style(obj, &theme->styles.line_space_large, 0);
        ltd_obj_add_style(obj, &theme->styles.text_align_center, 0);
        ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_STATE_FOCUS_KEY);
        ltd_obj_add_style(obj, &theme->styles.outline_secondary, LTD_STATE_EDITED);
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary, LTD_PART_SELECTED);
    }
#endif

#ifdef CONFIG_USE_DROPDOWN
    else if(ltd_obj_check_type(obj, &ltd_dropdown_class)) {
        ltd_obj_add_style(obj, &theme->styles.card, 0);
        ltd_obj_add_style(obj, &theme->styles.pad_small, 0);
        ltd_obj_add_style(obj, &theme->styles.transition_delayed, 0);
        ltd_obj_add_style(obj, &theme->styles.transition_normal, LTD_STATE_PRESSED);
        ltd_obj_add_style(obj, &theme->styles.pressed, LTD_STATE_PRESSED);
        ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_STATE_FOCUS_KEY);
        ltd_obj_add_style(obj, &theme->styles.outline_secondary, LTD_STATE_EDITED);
        ltd_obj_add_style(obj, &theme->styles.transition_normal, LTD_PART_INDICATOR);
        ltd_obj_add_style(obj, &theme->styles.disabled, LTD_STATE_DISABLED);
    }
    else if(ltd_obj_check_type(obj, &ltd_dropdownlist_class)) {
        ltd_obj_add_style(obj, &theme->styles.card, 0);
        ltd_obj_add_style(obj, &theme->styles.clip_corner, 0);
        ltd_obj_add_style(obj, &theme->styles.line_space_large, 0);
        ltd_obj_add_style(obj, &theme->styles.dropdown_list, 0);
        ltd_obj_add_style(obj, &theme->styles.scrollbar, LTD_PART_SCROLLBAR);
        ltd_obj_add_style(obj, &theme->styles.scrollbar_scrolled, LTD_PART_SCROLLBAR | LTD_STATE_SCROLLED);
        ltd_obj_add_style(obj, &theme->styles.bg_color_white, LTD_PART_SELECTED);
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary, LTD_PART_SELECTED | LTD_STATE_CHECKED);
        ltd_obj_add_style(obj, &theme->styles.pressed, LTD_PART_SELECTED | LTD_STATE_PRESSED);
    }
#endif

    // apply arc theme
    else if(ltd_obj_check_type(obj, &ltd_arc_class)) {
        ltd_obj_add_style(obj, &theme->styles.arc_indic, 0);
        ltd_obj_add_style(obj, &theme->styles.arc_indic, LTD_PART_INDICATOR);
        ltd_obj_add_style(obj, &theme->styles.arc_indic_primary, LTD_PART_INDICATOR);
        ltd_obj_add_style(obj, &theme->styles.knob, LTD_PART_KNOB);
    }

#ifdef CONFIG_USE_SPINNER
    else if(ltd_obj_check_type(obj, &ltd_spinner_class)) {
        ltd_obj_add_style(obj, &theme->styles.arc_indic, 0);
        ltd_obj_add_style(obj, &theme->styles.arc_indic, LTD_PART_INDICATOR);
        ltd_obj_add_style(obj, &theme->styles.arc_indic_primary, LTD_PART_INDICATOR);
    }
#endif

#ifdef CONFIG_USE_INPUT
    else if(ltd_obj_check_type(obj, &ltd_input_class)) {
        ltd_obj_add_style(obj, &theme->styles.card, 0);
        ltd_obj_add_style(obj, &theme->styles.pad_small, 0);
        ltd_obj_add_style(obj, &theme->styles.disabled, LTD_STATE_DISABLED);
        ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_STATE_FOCUS_KEY);
        ltd_obj_add_style(obj, &theme->styles.outline_secondary, LTD_STATE_EDITED);
        ltd_obj_add_style(obj, &theme->styles.scrollbar, LTD_PART_SCROLLBAR);
        ltd_obj_add_style(obj, &theme->styles.scrollbar_scrolled, LTD_PART_SCROLLBAR | LTD_STATE_SCROLLED);
        ltd_obj_add_style(obj, &theme->styles.ta_cursor, LTD_PART_CURSOR | LTD_STATE_FOCUSED);
        ltd_obj_add_style(obj, &theme->styles.ta_placeholder, LTD_PART_INPUT_PLACEHOLDER);
    }
#endif

#ifdef CONFIG_USE_CALENDAR
    else if(ltd_obj_check_type(obj, &ltd_calendar_class)) {
        ltd_obj_add_style(obj, &theme->styles.card, 0);
        ltd_obj_add_style(obj, &theme->styles.pad_zero, 0);
    }

#ifdef CONFIG_USE_CALENDAR_HEADER_ARROW
    else if(ltd_obj_check_type(obj, &ltd_calendar_header_arrow_class)) {
        ltd_obj_add_style(obj, &theme->styles.calendar_header, 0);
    }
#endif

#ifdef CONFIG_USE_CALENDAR_HEADER_DROPDOWN
    else if(ltd_obj_check_type(obj, &ltd_calendar_header_dropdown_class)) {
        ltd_obj_add_style(obj, &theme->styles.calendar_header, 0);
    }
#endif
#endif

#ifdef CONFIG_USE_KEYBOARD
    else if(ltd_obj_check_type(obj, &ltd_keyboard_class)) {
        ltd_obj_add_style(obj, &theme->styles.scr, 0);
        ltd_obj_add_style(obj, theme->disp_size == DISP_LARGE ? &theme->styles.pad_small : &theme->styles.pad_tiny, 0);
        ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_STATE_FOCUS_KEY);
        ltd_obj_add_style(obj, &theme->styles.outline_secondary, LTD_STATE_EDITED);
        ltd_obj_add_style(obj, &theme->styles.btn, LTD_PART_ITEMS);
        ltd_obj_add_style(obj, &theme->styles.disabled, LTD_PART_ITEMS | LTD_STATE_DISABLED);
        ltd_obj_add_style(obj, &theme->styles.bg_color_white, LTD_PART_ITEMS);
        ltd_obj_add_style(obj, &theme->styles.keyboard_button_bg, LTD_PART_ITEMS);
        ltd_obj_add_style(obj, &theme->styles.pressed, LTD_PART_ITEMS | LTD_STATE_PRESSED);
        ltd_obj_add_style(obj, &theme->styles.bg_color_grey, LTD_PART_ITEMS | LTD_STATE_CHECKED);
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary_muted, LTD_PART_ITEMS | LTD_STATE_FOCUS_KEY);
        ltd_obj_add_style(obj, &theme->styles.bg_color_secondary_muted, LTD_PART_ITEMS | LTD_STATE_EDITED);
    }
#endif

#ifdef CONFIG_USE_LIST
    else if(ltd_obj_check_type(obj, &ltd_list_class)) {
        ltd_obj_add_style(obj, &theme->styles.card, 0);
        ltd_obj_add_style(obj, &theme->styles.list_bg, 0);
        // ltd_obj_add_style(obj, &theme->styles.scrollbar, LTD_PART_SCROLLBAR);
        // ltd_obj_add_style(obj, &theme->styles.scrollbar_scrolled, LTD_PART_SCROLLBAR | LTD_STATE_SCROLLED);
        return;
    }
    else if(ltd_obj_check_type(obj, &ltd_list_text_class)) {
        ltd_obj_add_style(obj, &theme->styles.bg_color_grey, 0);
        ltd_obj_add_style(obj, &theme->styles.list_item_grow, 0);
    }
    else if(ltd_obj_check_type(obj, &ltd_list_button_class)) {
        ltd_obj_add_style(obj, &theme->styles.bg_color_white, 0);
        ltd_obj_add_style(obj, &theme->styles.list_btn, 0);
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary, LTD_STATE_FOCUS_KEY);
        ltd_obj_add_style(obj, &theme->styles.list_item_grow, LTD_STATE_FOCUS_KEY);
        ltd_obj_add_style(obj, &theme->styles.list_item_grow, LTD_STATE_PRESSED);
        ltd_obj_add_style(obj, &theme->styles.pressed, LTD_STATE_PRESSED);
    }
#endif

    else if(ltd_obj_check_type(obj, &ltd_text_row_class))
    {
        ltd_obj_add_style(obj, &theme->styles.btn, 0);
        ltd_obj_set_style_margin_left(obj, -PAD_DEF, 0);
        ltd_obj_add_style(obj, &theme->styles.pressed, LTD_STATE_PRESSED);
    }
    else if(ltd_obj_check_type(obj, &ltd_text_row_text_class)) {
        ltd_obj_add_style(obj, &theme->styles.list_item_grow, 0);
        ltd_obj_add_style(obj, &theme->styles.margin_tiny, 0);
    }

#ifdef CONFIG_USE_MENU
    else if(ltd_obj_check_type(obj, &ltd_menu_class)) {
        ltd_obj_add_style(obj, &theme->styles.card, 0);
        ltd_obj_add_style(obj, &theme->styles.menu_bg, 0);
    }
    else if(ltd_obj_check_type(obj, &ltd_menu_sidebar_cont_class)) {
        ltd_obj_add_style(obj, &theme->styles.menu_sidebar_cont, 0);
        ltd_obj_add_style(obj, &theme->styles.scrollbar, LTD_PART_SCROLLBAR);
        ltd_obj_add_style(obj, &theme->styles.scrollbar_scrolled, LTD_PART_SCROLLBAR | LTD_STATE_SCROLLED);
    }
    else if(ltd_obj_check_type(obj, &ltd_menu_main_cont_class)) {
        ltd_obj_add_style(obj, &theme->styles.menu_main_cont, 0);
        ltd_obj_add_style(obj, &theme->styles.scrollbar, LTD_PART_SCROLLBAR);
        ltd_obj_add_style(obj, &theme->styles.scrollbar_scrolled, LTD_PART_SCROLLBAR | LTD_STATE_SCROLLED);
    }
    else if(ltd_obj_check_type(obj, &ltd_menu_cont_class)) {
        ltd_obj_add_style(obj, &theme->styles.menu_cont, 0);
        ltd_obj_add_style(obj, &theme->styles.menu_pressed, LTD_STATE_PRESSED);
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary_muted, LTD_STATE_PRESSED | LTD_STATE_CHECKED);
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary_muted, LTD_STATE_CHECKED);
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary, LTD_STATE_FOCUS_KEY);
    }
    else if(ltd_obj_check_type(obj, &ltd_menu_sidebar_header_cont_class) ||
            ltd_obj_check_type(obj, &ltd_menu_main_header_cont_class)) {
        ltd_obj_add_style(obj, &theme->styles.menu_header_cont, 0);
    }
    else if(ltd_obj_check_type(obj, &ltd_menu_page_class)) {
        ltd_obj_add_style(obj, &theme->styles.menu_page, 0);
        ltd_obj_add_style(obj, &theme->styles.scrollbar, LTD_PART_SCROLLBAR);
        ltd_obj_add_style(obj, &theme->styles.scrollbar_scrolled, LTD_PART_SCROLLBAR | LTD_STATE_SCROLLED);
    }
    else if(ltd_obj_check_type(obj, &ltd_menu_section_class)) {
        ltd_obj_add_style(obj, &theme->styles.menu_section, 0);
    }
    else if(ltd_obj_check_type(obj, &ltd_menu_separator_class)) {
        ltd_obj_add_style(obj, &theme->styles.menu_separator, 0);
    }
#endif
#ifdef CONFIG_USE_MSGBOX
    else if(ltd_obj_check_type(obj, &ltd_msgbox_class)) {
        ltd_obj_add_style(obj, &theme->styles.card, 0);
        ltd_obj_add_style(obj, &theme->styles.pad_zero, 0);
        return;
    }
    else if(ltd_obj_check_type(obj, &ltd_msgbox_backdrop_class)) {
        ltd_obj_add_style(obj, &theme->styles.msgbox_backdrop_bg, 0);
        return;
    }
    else if(ltd_obj_check_type(obj, &ltd_msgbox_header_class)) {
        ltd_obj_add_style(obj, &theme->styles.pad_tiny, 0);
        ltd_obj_add_style(obj, &theme->styles.bg_color_grey, 0);
        return;
    }
    else if(ltd_obj_check_type(obj, &ltd_msgbox_footer_class)) {
        ltd_obj_add_style(obj, &theme->styles.pad_tiny, 0);
        return;
    }
    else if(ltd_obj_check_type(obj, &ltd_msgbox_header_button_class) ||
            ltd_obj_check_type(obj, &ltd_msgbox_footer_button_class)) {
        ltd_obj_add_style(obj, &theme->styles.btn, 0);
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary, 0);
        ltd_obj_add_style(obj, &theme->styles.transition_delayed, 0);
        ltd_obj_add_style(obj, &theme->styles.pressed, LTD_STATE_PRESSED);
        ltd_obj_add_style(obj, &theme->styles.transition_normal, LTD_STATE_PRESSED);
        ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_STATE_FOCUS_KEY);
        ltd_obj_add_style(obj, &theme->styles.bg_color_secondary, LTD_STATE_CHECKED);
        ltd_obj_add_style(obj, &theme->styles.disabled, LTD_STATE_DISABLED);
        return;
    }

    if(ltd_obj_check_type(ltd_obj_get_parent(obj), &ltd_msgbox_class)) {
        ltd_obj_add_style(obj, &theme->styles.pad_tiny, 0);
        return;
    }

#endif

#ifdef CONFIG_USE_SPINBOX
    else if(ltd_obj_check_type(obj, &ltd_spinbox_class)) {
        ltd_obj_add_style(obj, &theme->styles.card, 0);
        ltd_obj_add_style(obj, &theme->styles.pad_small, 0);
        ltd_obj_add_style(obj, &theme->styles.outline_primary, LTD_STATE_FOCUS_KEY);
        ltd_obj_add_style(obj, &theme->styles.outline_secondary, LTD_STATE_EDITED);
        ltd_obj_add_style(obj, &theme->styles.bg_color_primary, LTD_PART_CURSOR);
    }
#endif
#ifdef CONFIG_USE_TILEVIEW
    else if(ltd_obj_check_type(obj, &ltd_tileview_class)) {
        ltd_obj_add_style(obj, &theme->styles.scr, 0);
        ltd_obj_add_style(obj, &theme->styles.scrollbar, LTD_PART_SCROLLBAR);
        ltd_obj_add_style(obj, &theme->styles.scrollbar_scrolled, LTD_PART_SCROLLBAR | LTD_STATE_SCROLLED);
    }
    else if(ltd_obj_check_type(obj, &ltd_tileview_tile_class)) {
        ltd_obj_add_style(obj, &theme->styles.scrollbar, LTD_PART_SCROLLBAR);
        ltd_obj_add_style(obj, &theme->styles.scrollbar_scrolled, LTD_PART_SCROLLBAR | LTD_STATE_SCROLLED);
    }
#endif

#ifdef CONFIG_USE_TABVIEW
    else if(ltd_obj_check_type(obj, &ltd_tablist_class)) {
        ltd_obj_add_style(obj, &theme->styles.scr, 0);
        ltd_obj_add_style(obj, &theme->styles.pad_zero, 0);
    }
#endif

#ifdef CONFIG_USE_WIN
    else if(ltd_obj_check_type(obj, &ltd_win_class)) {
        ltd_obj_add_style(obj, &theme->styles.clip_corner, 0);
    }
#endif

#ifdef CONFIG_USE_SCALE
    else if(ltd_obj_check_type(obj, &ltd_scale_class)) {
        ltd_obj_add_style(obj, &theme->styles.scale, LTD_PART_MAIN);
        ltd_obj_add_style(obj, &theme->styles.scale, LTD_PART_INDICATOR);
        ltd_obj_add_style(obj, &theme->styles.scale, LTD_PART_ITEMS);
    }
#endif
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void style_init_reset(ltd_style_t * style)
{
    if(theme_def->inited) {
        ltd_style_reset(style);
    }
    else {
        ltd_style_init(style);
    }
}
