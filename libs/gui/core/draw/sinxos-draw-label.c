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

#include "sinxos/math/math.h"
#include "sinxos/assert.h"
#include "sinxos/string.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/ltd-obj.h"
#include "sinxos/gui/core/misc/ltd-bidi.h"
#include "sinxos/gui/events/ltd-obj-event.h"
#include "sinxos/gui/core/draw/ltd-draw-label.h"
#include "sinxos/stdlib.h"


#define LABEL_RECOLOR_PAR_LENGTH 6
#define LTD_LABEL_HINT_UPDATE_TH 1024 /*Update the "hint" if the label's y coordinates have changed more then this*/


static void draw_letter(ltd_draw_unit_t * draw_unit, ltd_draw_glyph_dsc_t * dsc,  const ltd_point_t * pos,
                        const ltd_font_t * font, uint32_t letter, ltd_draw_glyph_cb_t cb);


void ltd_draw_label_dsc_init(ltd_draw_label_dsc_t * dsc)
{
    memset(dsc, 0, sizeof(ltd_draw_label_dsc_t));
    dsc->opa = LTD_OPA_COVER;
    dsc->color = ltd_color_black();
    dsc->font = CONFIG_FONT_DEFAULT;
    dsc->sel_start = LTD_DRAW_LABEL_NO_TXT_SEL;
    dsc->sel_end = LTD_DRAW_LABEL_NO_TXT_SEL;
    dsc->sel_color = ltd_color_black();
    dsc->sel_bg_color = ltd_palette_main(LTD_PALETTE_BLUE);
    dsc->bidi_dir = LTD_BASE_DIR_LTR;
    dsc->base.dsc_size = sizeof(ltd_draw_label_dsc_t);
}

void ltd_draw_glyph_dsc_init(ltd_draw_glyph_dsc_t * dsc)
{
    memset(dsc, 0, sizeof(ltd_draw_glyph_dsc_t));
}

void ltd_draw_label(ltd_layer_t * layer, const ltd_draw_label_dsc_t * dsc,
                                         const ltd_area_t * coords)
{
    if(dsc->opa <= LTD_OPA_MIN) return;
    if(dsc->text == NULL || dsc->text[0] == '\0') return;
    if(dsc->font == NULL) {
        LTD_LOG_WARN("dsc->font == NULL");
        return;
    }

    ;
    ltd_draw_task_t * t = ltd_draw_add_task(layer, coords);

    t->draw_dsc = malloc(sizeof(*dsc));
    memcpy(t->draw_dsc, dsc, sizeof(*dsc));
    t->type = LTD_DRAW_TASK_TYPE_LABEL;

    /*The text is stored in a local variable so malloc memory for it*/
    if(dsc->text_local) {
        ltd_draw_label_dsc_t * new_dsc = t->draw_dsc;
        new_dsc->text = strdup(dsc->text);
    }

    ltd_draw_finalize_task_creation(layer, t);
    ;
}

void ltd_draw_character(ltd_layer_t * layer, ltd_draw_label_dsc_t * dsc,
                                             const ltd_point_t * point, uint32_t unicode_letter)
{
    if(dsc->opa <= LTD_OPA_MIN) return;
    if(dsc->font == NULL) {
        LTD_LOG_WARN("dsc->font == NULL");
        return;
    }

    if(_ltd_text_is_marker(unicode_letter)) return;

    ;

    ltd_font_glyph_dsc_t g;
    ltd_font_get_glyph_dsc(dsc->font, &g, unicode_letter, 0);

    ltd_area_t a;
    a.x1 = point->x;
    a.y1 = point->y;
    a.x2 = a.x1 + g.adv_w;
    a.y2 = a.y1 + ltd_font_get_line_height(g.resolved_font ? g.resolved_font : dsc->font);

    /*ltd_draw_label needs UTF8 text so convert the Unicode character to an UTF8 string */
    uint32_t letter_buf[2];
    letter_buf[0] = _ltd_text_unicode_to_encoded(unicode_letter);
    letter_buf[1] = '\0';

    const char * letter_buf_char = (const char *)letter_buf;

#ifdef CONFIG_ENDIAN_BIG
    while(*letter_buf_char == 0) ++letter_buf_char;
#endif

    dsc->text = letter_buf_char;
    dsc->text_local = 1;

    ltd_draw_label(layer, dsc, &a);
    ;
}

void ltd_draw_label_iterate_characters(ltd_draw_unit_t * draw_unit, const ltd_draw_label_dsc_t * dsc,
                                      const ltd_area_t * coords,
                                      ltd_draw_glyph_cb_t cb)
{
    const ltd_font_t * font = dsc->font;
    int32_t w;

    ltd_area_t clipped_area;
    bool clip_ok = _ltd_area_intersect(&clipped_area, coords, draw_unit->clip_area);
    if(!clip_ok) return;

    ltd_text_align_t align = dsc->align;
    ltd_base_dir_t base_dir = dsc->bidi_dir;

    ltd_bidi_calculate_align(&align, &base_dir, dsc->text);

    if((dsc->flag & LTD_TEXT_FLAG_EXPAND) == 0) {
        /*Normally use the label's width as width*/
        w = ltd_area_get_width(coords);
    }
    else {
        /*If EXPAND is enabled then not limit the text's width to the object's width*/
        ltd_point_t p;
        ltd_text_get_size(&p, dsc->text, dsc->font, dsc->letter_space, dsc->line_space, LTD_COORD_MAX,
                         dsc->flag);
        w = p.x;
    }

    int32_t line_height_font = ltd_font_get_line_height(font);
    int32_t line_height = line_height_font + dsc->line_space;

    /*Init variables for the first line*/
    int32_t line_width = 0;
    ltd_point_t pos;
    ltd_point_set(&pos, coords->x1, coords->y1);

    int32_t x_ofs = 0;
    int32_t y_ofs = 0;
    x_ofs = dsc->ofs_x;
    y_ofs = dsc->ofs_y;
    pos.y += y_ofs;

    uint32_t line_start     = 0;
    int32_t last_line_start = -1;

    /*Check the hint to use the cached info*/
    if(dsc->hint && y_ofs == 0 && coords->y1 < 0) {
        /*If the label changed too much recalculate the hint.*/
        if(abs(dsc->hint->coord_y - coords->y1) > LTD_LABEL_HINT_UPDATE_TH - 2 * line_height) {
            dsc->hint->line_start = -1;
        }
        last_line_start = dsc->hint->line_start;
    }

    /*Use the hint if it's valid*/
    if(dsc->hint && last_line_start >= 0) {
        line_start = last_line_start;
        pos.y += dsc->hint->y;
    }

    uint32_t line_end = line_start + _ltd_text_get_next_line(&dsc->text[line_start], font, dsc->letter_space, w, NULL,
                                                            dsc->flag);

    /*Go the first visible line*/
    while(pos.y + line_height_font < draw_unit->clip_area->y1) {
        /*Go to next line*/
        line_start = line_end;
        line_end += _ltd_text_get_next_line(&dsc->text[line_start], font, dsc->letter_space, w, NULL, dsc->flag);
        pos.y += line_height;

        /*Save at the threshold coordinate*/
        if(dsc->hint && pos.y >= -LTD_LABEL_HINT_UPDATE_TH && dsc->hint->line_start < 0) {
            dsc->hint->line_start = line_start;
            dsc->hint->y          = pos.y - coords->y1;
            dsc->hint->coord_y    = coords->y1;
        }

        if(dsc->text[line_start] == '\0') return;
    }

    /*Align to middle*/
    if(align == LTD_TEXT_ALIGN_CENTER) {
        line_width = ltd_text_get_width(&dsc->text[line_start], line_end - line_start, font, dsc->letter_space);

        pos.x += (ltd_area_get_width(coords) - line_width) / 2;

    }
    /*Align to the right*/
    else if(align == LTD_TEXT_ALIGN_RIGHT) {
        line_width = ltd_text_get_width(&dsc->text[line_start], line_end - line_start, font, dsc->letter_space);
        pos.x += ltd_area_get_width(coords) - line_width;
    }

    uint32_t sel_start = dsc->sel_start;
    uint32_t sel_end = dsc->sel_end;
    if(sel_start > sel_end) {
        uint32_t tmp = sel_start;
        sel_start = sel_end;
        sel_end = tmp;
    }

    ltd_area_t bg_coords;
    ltd_draw_glyph_dsc_t draw_letter_dsc;
    ltd_draw_glyph_dsc_init(&draw_letter_dsc);
    draw_letter_dsc.opa = dsc->opa;
    draw_letter_dsc.bg_coords = &bg_coords;
    draw_letter_dsc.color = dsc->color;

    ltd_draw_fill_dsc_t fill_dsc;
    ltd_draw_fill_dsc_init(&fill_dsc);
    fill_dsc.opa = dsc->opa;
    int32_t underline_width = font->underline_thickness ? font->underline_thickness : 1;
    int32_t line_start_x;
    uint32_t i;
    int32_t letter_w;

    /*Write out all lines*/
    while(dsc->text[line_start] != '\0') {
        pos.x += x_ofs;
        line_start_x = pos.x;

        /*Write all letter of a line*/
        i = 0;
#ifdef CONFIG_USE_BIDI
        char * bidi_txt = malloc(line_end - line_start + 1);
        assert(bidi_txt);
        _ltd_bidi_process_paragraph(dsc->text + line_start, bidi_txt, line_end - line_start, base_dir, NULL, 0);
#else
        const char * bidi_txt = dsc->text + line_start;
#endif

        while(i < line_end - line_start) {
            uint32_t logical_char_pos = 0;
            if(sel_start != 0xFFFF && sel_end != 0xFFFF) {
#ifdef CONFIG_USE_BIDI
                logical_char_pos = _ltd_text_encoded_get_char_id(dsc->text, line_start);
                uint32_t t = _ltd_text_encoded_get_char_id(bidi_txt, i);
                logical_char_pos += _ltd_bidi_get_logical_pos(bidi_txt, NULL, line_end - line_start, base_dir, t, NULL);
#else
                logical_char_pos = _ltd_text_encoded_get_char_id(dsc->text, line_start + i);
#endif
            }

            uint32_t letter;
            uint32_t letter_next;
            _ltd_text_encoded_letter_next_2(bidi_txt, &letter, &letter_next, &i);

            letter_w = ltd_font_get_glyph_width(font, letter, letter_next);

            /*Always set the bg_coordinates for placeholder drawing*/
            bg_coords.x1 = pos.x;
            bg_coords.y1 = pos.y;
            bg_coords.x2 = pos.x + letter_w - 1;
            bg_coords.y2 = pos.y + line_height - 1;

            if(i >= line_end - line_start) {
                if(dsc->decor & LTD_TEXT_DECOR_UNDERLINE) {
                    ltd_area_t fill_area;
                    fill_area.x1 = line_start_x;
                    fill_area.x2 = pos.x + letter_w - 1;
                    fill_area.y1 = pos.y + font->line_height - font->base_line - font->underline_position;
                    fill_area.y2 = fill_area.y1 + underline_width - 1;

                    fill_dsc.color = dsc->color;
                    cb(draw_unit, NULL, &fill_dsc, &fill_area);
                }
                if(dsc->decor & LTD_TEXT_DECOR_STRIKETHROUGH) {
                    ltd_area_t fill_area;
                    fill_area.x1 = line_start_x;
                    fill_area.x2 = pos.x + letter_w - 1;
                    fill_area.y1 = pos.y + (font->line_height - font->base_line) * 2 / 3 + font->underline_thickness / 2;
                    fill_area.y2 = fill_area.y1 + underline_width - 1;

                    fill_dsc.color = dsc->color;
                    cb(draw_unit, NULL, &fill_dsc, &fill_area);
                }
            }

            if(sel_start != 0xFFFF && sel_end != 0xFFFF && logical_char_pos >= sel_start && logical_char_pos < sel_end) {
                draw_letter_dsc.color = dsc->sel_color;
                fill_dsc.color = dsc->sel_bg_color;
                cb(draw_unit, NULL, &fill_dsc, &bg_coords);
            }
            else {
                draw_letter_dsc.color = dsc->color;
            }

            draw_letter(draw_unit, &draw_letter_dsc, &pos, font, letter, cb);

            if(letter_w > 0) {
                pos.x += letter_w + dsc->letter_space;
            }
        }

#ifdef CONFIG_USE_BIDI
        free(bidi_txt);
        bidi_txt = NULL;
#endif
        /*Go to next line*/
        line_start = line_end;
        line_end += _ltd_text_get_next_line(&dsc->text[line_start], font, dsc->letter_space, w, NULL, dsc->flag);

        pos.x = coords->x1;
        /*Align to middle*/
        if(align == LTD_TEXT_ALIGN_CENTER) {
            line_width =
                ltd_text_get_width(&dsc->text[line_start], line_end - line_start, font, dsc->letter_space);

            pos.x += (ltd_area_get_width(coords) - line_width) / 2;
        }
        /*Align to the right*/
        else if(align == LTD_TEXT_ALIGN_RIGHT) {
            line_width =
                ltd_text_get_width(&dsc->text[line_start], line_end - line_start, font, dsc->letter_space);
            pos.x += ltd_area_get_width(coords) - line_width;
        }

        /*Go the next line position*/
        pos.y += line_height;

        if(pos.y > draw_unit->clip_area->y2) break;
    }

    if(draw_letter_dsc._draw_buf) ltd_draw_buf_destroy(draw_letter_dsc._draw_buf);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void draw_letter(ltd_draw_unit_t * draw_unit, ltd_draw_glyph_dsc_t * dsc,  const ltd_point_t * pos,
                        const ltd_font_t * font, uint32_t letter, ltd_draw_glyph_cb_t cb)
{
    ltd_font_glyph_dsc_t g;

    if(_ltd_text_is_marker(letter)) /*Markers are valid letters but should not be rendered.*/
        return;

    ;
    bool g_ret = ltd_font_get_glyph_dsc(font, &g, letter, '\0');
    if(g_ret == false) {
        /*Add warning if the dsc is not found*/
        LTD_LOG_WARN("ltd_draw_letter: glyph dsc. not found for U+%" PRIx32, letter);
    }

    /*Don't draw anything if the character is empty. E.g. space*/
    if((g.box_h == 0) || (g.box_w == 0)) {
        ;
        return;
    }

    ltd_area_t letter_coords;
    letter_coords.x1 = pos->x + g.ofs_x;
    letter_coords.x2 = letter_coords.x1 + g.box_w - 1;
    letter_coords.y1 = pos->y + (font->line_height - font->base_line) - g.box_h - g.ofs_y;
    letter_coords.y2 = letter_coords.y1 + g.box_h - 1;

    /*If the letter is completely out of mask don't draw it*/
    if(_ltd_area_is_out(&letter_coords, draw_unit->clip_area, 0) &&
       _ltd_area_is_out(dsc->bg_coords, draw_unit->clip_area, 0)) {
        ;
        return;
    }

    if(g.resolved_font) {
        ltd_draw_buf_t * draw_buf = NULL;
        if(g.bpp < LTD_IMGFONT_BPP) {
            /*Only check draw buf for bitmap glyph*/
            draw_buf = ltd_draw_buf_reshape(dsc->_draw_buf, 0, g.box_w, g.box_h, CONFIG_STRIDE_AUTO);
            if(draw_buf == NULL) {
                if(dsc->_draw_buf) ltd_draw_buf_destroy(dsc->_draw_buf);

                uint32_t h = g.box_h;
                if(h * g.box_w < 64) h *= 2; /*Alloc a slightly larger buffer*/
                draw_buf = ltd_draw_buf_create(g.box_w, h, LTD_COLOR_FORMAT_A8, CONFIG_STRIDE_AUTO);
                assert(draw_buf);
                draw_buf->header.h = g.box_h;
                dsc->_draw_buf = draw_buf;
            }
        }

        dsc->glyph_data = (void *)ltd_font_get_glyph_bitmap(&g, letter, draw_buf);
        if(dsc->glyph_data == NULL) {
            dsc->format = LTD_DRAW_LETTER_BITMAP_FORMAT_INVALID;
        }
        else if(g.bpp == LTD_VECFONT_BPP) {
            dsc->format = LTD_DRAW_LETTER_VECTOR_FORMAT;
        }
        else {
            dsc->format = LTD_DRAW_LETTER_BITMAP_FORMAT_A8;
        }
    }
    else {
        dsc->format = LTD_DRAW_LETTER_BITMAP_FORMAT_INVALID;
    }

    dsc->letter_coords = &letter_coords;
    dsc->g = &g;
    cb(draw_unit, dsc, NULL, NULL);

    if(g.resolved_font && font->release_glyph) {
        font->release_glyph(font, &g);
    }
    ;
}
