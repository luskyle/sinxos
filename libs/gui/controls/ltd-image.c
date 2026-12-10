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

#include "sinxos/gui/controls/ltd-image.h"
#include "sinxos/gui/controls/ltd-image-private.h"
#include "sinxos/math/math.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/ltd-obj-property.h"

#ifdef CONFIG_USE_IMAGE

#define MY_CLASS &ltd_image_class

static void ltd_image_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_image_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_image_event(const ltd_obj_class_t * class_p, ltd_event_t * e);
static void draw_image(ltd_event_t * e);
static void scale_update(ltd_obj_t * obj, int32_t scale_x, int32_t scale_y);
static void update_align(ltd_obj_t * obj);

#ifdef CONFIG_USE_OBJ_PROPERTY
static const ltd_property_ops_t properties[] = {
    {
        .id = LTD_PROPERTY_IMAGE_SRC,
        .setter = ltd_image_set_src,
        .getter = ltd_image_get_src,
    },
    {
        .id = LTD_PROPERTY_IMAGE_OFFSET_X,
        .setter = ltd_image_set_offset_x,
        .getter = ltd_image_get_offset_x,
    },
    {
        .id = LTD_PROPERTY_IMAGE_OFFSET_Y,
        .setter = ltd_image_set_offset_y,
        .getter = ltd_image_get_offset_y,
    },
    {
        .id = LTD_PROPERTY_IMAGE_ROTATION,
        .setter = ltd_image_set_rotation,
        .getter = ltd_image_get_rotation,
    },
    {
        .id = LTD_PROPERTY_IMAGE_PIVOT,
        .setter = _ltd_image_set_pivot,
        .getter = ltd_image_get_pivot,
    },
    {
        .id = LTD_PROPERTY_IMAGE_SCALE,
        .setter = ltd_image_set_scale,
        .getter = ltd_image_get_scale,
    },
    {
        .id = LTD_PROPERTY_IMAGE_SCALE_X,
        .setter = ltd_image_set_scale_x,
        .getter = ltd_image_get_scale_x,
    },
    {
        .id = LTD_PROPERTY_IMAGE_SCALE_Y,
        .setter = ltd_image_set_scale_y,
        .getter = ltd_image_get_scale_y,
    },
    {
        .id = LTD_PROPERTY_IMAGE_BLEND_MODE,
        .setter = ltd_image_set_blend_mode,
        .getter = ltd_image_get_blend_mode,
    },
    {
        .id = LTD_PROPERTY_IMAGE_ANTIALIAS,
        .setter = ltd_image_set_antialias,
        .getter = ltd_image_get_antialias,
    },
    {
        .id = LTD_PROPERTY_IMAGE_ALIGN,
        .setter = ltd_image_set_align,
        .getter = ltd_image_get_align,
    },
};
#endif

/**********************
 *  STATIC VARIABLES
 **********************/
const ltd_obj_class_t ltd_image_class = {
    .constructor_cb = ltd_image_constructor,
    .destructor_cb = ltd_image_destructor,
    .event_cb = ltd_image_event,
    .width_def = LTD_SIZE_CONTENT,
    .height_def = LTD_SIZE_CONTENT,
    .instance_size = sizeof(ltd_image_t),
    .base_class = &ltd_obj_class,
    .name = "image",
#ifdef CONFIG_USE_OBJ_PROPERTY
    .prop_index_start = LTD_PROPERTY_IMAGE_START,
    .prop_index_end = LTD_PROPERTY_IMAGE_END,
    .properties = properties,
    .properties_count = sizeof(properties) / sizeof(properties[0]),
#endif
};

/*=====================
 * Setter functions
 *====================*/

void ltd_image_set_src(ltd_obj_t * obj, const void * src)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    if(src == NULL)
    {
        return;
    }

    ltd_obj_invalidate(obj);

    ltd_image_src_t src_type = ltd_image_src_get_type(src);
    ltd_image_t * img = (ltd_image_t *)obj;

#if defined(CONFIG_USE_LOG)
    switch(src_type) {
        case LTD_IMAGE_SRC_FILE:
            LTD_LOG_TRACE("`LTD_IMAGE_SRC_FILE` type found");
            break;
        case LTD_IMAGE_SRC_VARIABLE:
            LTD_LOG_TRACE("`LTD_IMAGE_SRC_VARIABLE` type found");
            break;
        case LTD_IMAGE_SRC_SYMBOL:
            LTD_LOG_TRACE("`LTD_IMAGE_SRC_SYMBOL` type found");
            break;
        default:
            LTD_LOG_WARN("unknown type");
    }
#endif

    /*If the new source type is unknown free the memories of the old source*/
    if(src_type == LTD_IMAGE_SRC_UNKNOWN) {
        LTD_LOG_WARN("unknown image type");
        if(img->src_type == LTD_IMAGE_SRC_SYMBOL || img->src_type == LTD_IMAGE_SRC_FILE) {
            free((void *)img->src);
        }
        img->src      = NULL;
        img->src_type = LTD_IMAGE_SRC_UNKNOWN;
        return;
    }

    ltd_image_header_t header;
    bool res = ltd_image_decoder_get_info(src, &header);

    if(res != true) {
#ifdef CONFIG_USE_LOG
        char buf[24];
        LTD_LOG_WARN("failed to get image info: %s",
                    src_type == LTD_IMAGE_SRC_FILE ? (const char *)src : (snprintf(buf, sizeof(buf), "%p", src), buf));
#endif /*LTD_USE_LOG*/
        return;
    }

    /*Save the source*/
    if(src_type == LTD_IMAGE_SRC_VARIABLE) {
        /*If memory was allocated because of the previous `src_type` then free it*/
        if(img->src_type == LTD_IMAGE_SRC_FILE || img->src_type == LTD_IMAGE_SRC_SYMBOL) {
            free((void *)img->src);
        }
        img->src = src;
    }
    else if(src_type == LTD_IMAGE_SRC_FILE || src_type == LTD_IMAGE_SRC_SYMBOL) {
        /*If the new and the old src are the same then it was only a refresh.*/
        if(img->src != src) {
            const void * old_src = NULL;
            /*If memory was allocated because of the previous `src_type` then save its pointer and free after allocation.
             *It's important to allocate first to be sure the new data will be on a new address.
             *Else `img_cache` wouldn't see the change in source.*/
            if(img->src_type == LTD_IMAGE_SRC_FILE || img->src_type == LTD_IMAGE_SRC_SYMBOL) {
                old_src = img->src;
            }
            char * new_str = strdup(src);
            assert(new_str);
            if(new_str == NULL) return;
            img->src = new_str;

            if(old_src) free((void *)old_src);
        }
    }

    if(src_type == LTD_IMAGE_SRC_SYMBOL) {
        /*`ltd_image_dsc_get_info` couldn't set the width and height of a font so set it here*/
        const ltd_font_t * font = ltd_obj_get_style_text_font(obj, LTD_PART_MAIN);
        int32_t letter_space = ltd_obj_get_style_text_letter_space(obj, LTD_PART_MAIN);
        int32_t line_space = ltd_obj_get_style_text_line_space(obj, LTD_PART_MAIN);
        ltd_point_t size;
        ltd_text_get_size(&size, src, font, letter_space, line_space, LTD_COORD_MAX, LTD_TEXT_FLAG_NONE);
        header.w = size.x;
        header.h = size.y;
    }

    img->src_type = src_type;
    img->w        = header.w;
    img->h        = header.h;
    img->cf       = header.cf;

    ltd_obj_refresh_self_size(obj);

    update_align(obj);

    /*Provide enough room for the rotated corners*/
    if(img->rotation || img->scale_x != LTD_SCALE_NONE || img->scale_y != LTD_SCALE_NONE) {
        ltd_obj_refresh_ext_draw_size(obj);
    }

    ltd_obj_invalidate(obj);
}

void ltd_image_set_rotation(ltd_obj_t * obj, int32_t angle)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;
    if(img->align > LTD_IMAGE_ALIGN_AUTO_TRANSFORM) {
        angle = 0;
    }
    else {
        while(angle >= 3600) angle -= 3600;
        while(angle < 0) angle += 3600;
    }

    if((uint32_t)angle == img->rotation) return;

    ltd_obj_update_layout(obj);  /*Be sure the object's size is calculated*/
    int32_t w = ltd_obj_get_width(obj);
    int32_t h = ltd_obj_get_height(obj);
    ltd_area_t a;
    ltd_point_t pivot_px;
    ltd_image_get_pivot(obj, &pivot_px);
    _ltd_image_buf_get_transformed_area(&a, w, h, img->rotation, img->scale_x, img->scale_y, &pivot_px);
    a.x1 += obj->coords.x1;
    a.y1 += obj->coords.y1;
    a.x2 += obj->coords.x1;
    a.y2 += obj->coords.y1;
    ltd_obj_invalidate_area(obj, &a);

    img->rotation = angle;

    /* Disable invalidations because ltd_obj_refresh_ext_draw_size would invalidate
     * the whole ext draw area */
    ltd_display_t * disp = ltd_obj_get_display(obj);
    ltd_display_enable_invalidation(disp, false);
    ltd_obj_refresh_ext_draw_size(obj);
    ltd_display_enable_invalidation(disp, true);

    _ltd_image_buf_get_transformed_area(&a, w, h, img->rotation, img->scale_x, img->scale_y, &pivot_px);
    a.x1 += obj->coords.x1;
    a.y1 += obj->coords.y1;
    a.x2 += obj->coords.x1;
    a.y2 += obj->coords.y1;
    ltd_obj_invalidate_area(obj, &a);
}

void ltd_image_set_pivot(ltd_obj_t * obj, int32_t x, int32_t y)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;
    if(img->align > LTD_IMAGE_ALIGN_AUTO_TRANSFORM) {
        x = 0;
        y = 0;
    }

    if(img->pivot.x == x && img->pivot.y == y) return;

    ltd_obj_update_layout(obj);  /*Be sure the object's size is calculated*/
    int32_t w = ltd_obj_get_width(obj);
    int32_t h = ltd_obj_get_height(obj);
    ltd_area_t a;
    ltd_point_t pivot_px;
    ltd_image_get_pivot(obj, &pivot_px);
    _ltd_image_buf_get_transformed_area(&a, w, h, img->rotation, img->scale_x, img->scale_y, &pivot_px);
    a.x1 += obj->coords.x1;
    a.y1 += obj->coords.y1;
    a.x2 += obj->coords.x1;
    a.y2 += obj->coords.y1;
    ltd_obj_invalidate_area(obj, &a);

    ltd_point_set(&img->pivot, x, y);

    /* Disable invalidations because ltd_obj_refresh_ext_draw_size would invalidate
     * the whole ext draw area */
    ltd_display_t * disp = ltd_obj_get_display(obj);
    ltd_display_enable_invalidation(disp, false);
    ltd_obj_refresh_ext_draw_size(obj);
    ltd_display_enable_invalidation(disp, true);

    ltd_image_get_pivot(obj, &pivot_px);
    _ltd_image_buf_get_transformed_area(&a, w, h, img->rotation, img->scale_x, img->scale_y, &pivot_px);
    a.x1 += obj->coords.x1;
    a.y1 += obj->coords.y1;
    a.x2 += obj->coords.x1;
    a.y2 += obj->coords.y1;
    ltd_obj_invalidate_area(obj, &a);
}

void ltd_image_set_blend_mode(ltd_obj_t * obj, ltd_blend_mode_t blend_mode)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;

    /*If scale is set internally, do no overwrite it*/
    if(img->blend_mode == blend_mode) return;

    img->blend_mode = blend_mode;

    ltd_obj_invalidate(obj);
}

void ltd_image_set_antialias(ltd_obj_t * obj, bool antialias)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;
    if(antialias == img->antialias) return;

    img->antialias = antialias;
    ltd_obj_invalidate(obj);
}

void ltd_image_set_align(ltd_obj_t * obj, ltd_image_align_t align)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;
    if(align == img->align) return;

    img->align = align;

    update_align(obj);

    ltd_obj_invalidate(obj);
}

/*=====================
 * Getter functions
 *====================*/

const void * ltd_image_get_src(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;

    return img->src;
}

int32_t ltd_image_get_offset_x(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;

    return img->offset.x;
}

int32_t ltd_image_get_offset_y(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;

    return img->offset.y;
}

int32_t ltd_image_get_rotation(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;

    return img->rotation;
}

void ltd_image_get_pivot(ltd_obj_t * obj, ltd_point_t * pivot)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;

    pivot->x = ltd_pct_to_px(img->pivot.x, img->w);
    pivot->y = ltd_pct_to_px(img->pivot.y, img->h);
}

int32_t ltd_image_get_scale(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;

    return img->scale_x;
}

int32_t ltd_image_get_scale_x(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;

    return img->scale_x;
}

int32_t ltd_image_get_scale_y(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;

    return img->scale_y;
}

ltd_blend_mode_t ltd_image_get_blend_mode(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;

    return img->blend_mode;
}

bool ltd_image_get_antialias(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;

    return img->antialias ? true : false;
}

ltd_image_align_t ltd_image_get_align(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;

    return img->align;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_image_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_image_t * img = (ltd_image_t *)obj;

    img->src       = NULL;
    img->src_type  = LTD_IMAGE_SRC_UNKNOWN;
    img->cf        = LTD_COLOR_FORMAT_UNKNOWN;
    img->w         = ltd_obj_get_width(obj);
    img->h         = ltd_obj_get_height(obj);
    img->rotation     = 0;
    img->scale_x      = LTD_SCALE_NONE;
    img->scale_y      = LTD_SCALE_NONE;
    img->antialias = CONFIG_COLOR_DEPTH > 8 ? 1 : 0;
    ltd_point_set(&img->offset, 0, 0);
    ltd_point_set(&img->pivot, LTD_PCT(50), LTD_PCT(50)); /*Default pivot to image center*/
    img->align     = LTD_IMAGE_ALIGN_CENTER;

    ltd_obj_remove_flag(obj, LTD_OBJ_FLAG_CLICKABLE);
    ltd_obj_add_flag(obj, LTD_OBJ_FLAG_ADV_HITTEST);

    LTD_TRACE_OBJ_CREATE("finished");
}

static void ltd_image_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_image_t * img = (ltd_image_t *)obj;
    if(img->src_type == LTD_IMAGE_SRC_FILE || img->src_type == LTD_IMAGE_SRC_SYMBOL) {
        free((void *)img->src);
        img->src      = NULL;
        img->src_type = LTD_IMAGE_SRC_UNKNOWN;
    }
}

static void ltd_image_event(const ltd_obj_class_t * class_p, ltd_event_t * e)
{
    ltd_gui_event_code_t code = ltd_event_get_code(e);

    /*Call the ancestor's event handler*/
    bool res = ltd_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_image_t * img = (ltd_image_t *)obj;
    ltd_point_t pivot_px;
    ltd_image_get_pivot(obj, &pivot_px);

    if(code == GUI_EVENT_STYLE_CHANGED) {
        /*Refresh the file name to refresh the symbol text size*/
        if(img->src_type == LTD_IMAGE_SRC_SYMBOL) {
            ltd_image_set_src(obj, img->src);
        }
        else {
            /*With transformation it might change*/
            ltd_obj_refresh_ext_draw_size(obj);
        }
    }
    else if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {

        int32_t * s = ltd_event_get_param(e);

        /*If the image has angle provide enough room for the rotated corners*/
        if(img->rotation || img->scale_x != LTD_SCALE_NONE || img->scale_y != LTD_SCALE_NONE) {
            ltd_area_t a;
            int32_t w = ltd_obj_get_width(obj);
            int32_t h = ltd_obj_get_height(obj);
            _ltd_image_buf_get_transformed_area(&a, w, h, img->rotation, img->scale_x, img->scale_y, &pivot_px);
            *s = MAX2(*s, -a.x1);
            *s = MAX2(*s, -a.y1);
            *s = MAX2(*s, a.x2 - w);
            *s = MAX2(*s, a.y2 - h);
        }
    }
    else if(code == GUI_EVENT_GET_SELF_SIZE) {
        ltd_point_t * p = ltd_event_get_param(e);
        p->x = img->w;
        p->y = img->h;
    }
    else if(code == GUI_EVENT_DRAW_MAIN || code == GUI_EVENT_DRAW_POST || code == GUI_EVENT_COVER_CHECK) {
        draw_image(e);
    }
}

static void draw_image(ltd_event_t * e)
{
    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * obj = ltd_event_get_current_target(e);
    ltd_image_t * img = (ltd_image_t *)obj;
    if(code == GUI_EVENT_COVER_CHECK) {
        ltd_cover_check_info_t * info = ltd_event_get_param(e);
        if(info->res == LTD_COVER_RES_MASKED) return;
        if(img->src_type == LTD_IMAGE_SRC_UNKNOWN || img->src_type == LTD_IMAGE_SRC_SYMBOL) {
            info->res = LTD_COVER_RES_NOT_COVER;
            return;
        }

        /*Non true color format might have "holes"*/
        if(ltd_color_format_has_alpha(img->cf)) {
            info->res = LTD_COVER_RES_NOT_COVER;
            return;
        }

        /*With not LTD_OPA_COVER images can't cover an area */
        if(ltd_obj_get_style_image_opa(obj, LTD_PART_MAIN) != LTD_OPA_COVER) {
            info->res = LTD_COVER_RES_NOT_COVER;
            return;
        }

        if(img->rotation != 0) {
            info->res = LTD_COVER_RES_NOT_COVER;
            return;
        }

        if(img->scale_x == LTD_SCALE_NONE && img->scale_y == LTD_SCALE_NONE) {
            if(_ltd_area_is_in(info->area, &obj->coords, 0) == false) {
                info->res = LTD_COVER_RES_NOT_COVER;
                return;
            }
        }
        else {
            ltd_area_t a;
            ltd_point_t pivot_px;
            ltd_image_get_pivot(obj, &pivot_px);
            _ltd_image_buf_get_transformed_area(&a, ltd_obj_get_width(obj), ltd_obj_get_height(obj), 0, img->scale_x, img->scale_y, &pivot_px);
            a.x1 += obj->coords.x1;
            a.y1 += obj->coords.y1;
            a.x2 += obj->coords.x1;
            a.y2 += obj->coords.y1;

            if(_ltd_area_is_in(info->area, &a, 0) == false) {
                info->res = LTD_COVER_RES_NOT_COVER;
                return;
            }
        }
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {

        if(img->h == 0 || img->w == 0) return;
        if(img->scale_x == 0 || img->scale_y == 0) return;

        ltd_layer_t * layer = ltd_event_get_layer(e);

        if(img->src_type == LTD_IMAGE_SRC_FILE || img->src_type == LTD_IMAGE_SRC_VARIABLE) {
            ltd_draw_image_dsc_t draw_dsc;
            ltd_draw_image_dsc_init(&draw_dsc);
            ltd_obj_init_draw_image_dsc(obj, LTD_PART_MAIN, &draw_dsc);

            ltd_area_t clip_area_ori = layer->_clip_area;

            ltd_image_get_pivot(obj, &draw_dsc.pivot);
            draw_dsc.scale_x = img->scale_x;
            draw_dsc.scale_y = img->scale_y;
            draw_dsc.rotation = img->rotation;
            draw_dsc.antialias = img->antialias;
            draw_dsc.blend_mode = img->blend_mode;
            draw_dsc.src = img->src;

            ltd_area_t img_area = {
                obj->coords.x1, obj->coords.y1,
                obj->coords.x1 + img->w - 1,
                obj->coords.y1 + img->h - 1
            };
            if(img->align < LTD_IMAGE_ALIGN_AUTO_TRANSFORM) {
                ltd_area_align(&obj->coords, &img_area, img->align, img->offset.x, img->offset.y);
            }
            else if(img->align == LTD_IMAGE_ALIGN_TILE) {
                _ltd_area_intersect(&layer->_clip_area, &layer->_clip_area, &obj->coords);
                ltd_area_move(&img_area, img->offset.x, img->offset.y);

                ltd_area_move(&img_area,
                             ((layer->_clip_area.x1 - img_area.x1 - (img->w - 1)) / img->w) * img->w,
                             ((layer->_clip_area.y1 - img_area.y1 - (img->h - 1)) / img->h) * img->h);
                draw_dsc.tile = 1;
            }

            ltd_draw_image(layer, &draw_dsc, &img_area);
            layer->_clip_area = clip_area_ori;

        }
        else if(img->src_type == LTD_IMAGE_SRC_SYMBOL) {
            ltd_draw_label_dsc_t label_dsc;
            ltd_draw_label_dsc_init(&label_dsc);
            ltd_obj_init_draw_label_dsc(obj, LTD_PART_MAIN, &label_dsc);
            label_dsc.text = img->src;
            ltd_draw_label(layer, &label_dsc, &obj->coords);
        }
        else if(img->src == NULL) {
            /*Do not need to draw image when src is NULL*/
            LTD_LOG_WARN("image source is NULL");
        }
        else {
            /*Trigger the error handler of image draw*/
            LTD_LOG_WARN("image source type is unknown");
        }
    }
}

static void scale_update(ltd_obj_t * obj, int32_t scale_x, int32_t scale_y)
{
    ltd_image_t * img = (ltd_image_t *)obj;

    ltd_obj_update_layout(obj);  /*Be sure the object's size is calculated*/
    int32_t w = ltd_obj_get_width(obj);
    int32_t h = ltd_obj_get_height(obj);
    ltd_area_t a;
    ltd_point_t pivot_px;
    ltd_image_get_pivot(obj, &pivot_px);
    _ltd_image_buf_get_transformed_area(&a, w, h, img->rotation, img->scale_x, img->scale_y, &pivot_px);
    a.x1 += obj->coords.x1 - 1;
    a.y1 += obj->coords.y1 - 1;
    a.x2 += obj->coords.x1 + 1;
    a.y2 += obj->coords.y1 + 1;
    ltd_obj_invalidate_area(obj, &a);

    img->scale_x = scale_x;
    img->scale_y = scale_y;

    /* Disable invalidations because ltd_obj_refresh_ext_draw_size would invalidate
     * the whole ext draw area */
    ltd_display_t * disp = ltd_obj_get_display(obj);
    ltd_display_enable_invalidation(disp, false);
    ltd_obj_refresh_ext_draw_size(obj);
    ltd_display_enable_invalidation(disp, true);

    _ltd_image_buf_get_transformed_area(&a, w, h, img->rotation, img->scale_x, img->scale_y, &pivot_px);
    a.x1 += obj->coords.x1 - 1;
    a.y1 += obj->coords.y1 - 1;
    a.x2 += obj->coords.x1 + 1;
    a.y2 += obj->coords.y1 + 1;
    ltd_obj_invalidate_area(obj, &a);
}

static void update_align(ltd_obj_t * obj)
{
    ltd_image_t * img = (ltd_image_t *)obj;
    if(img->align == LTD_IMAGE_ALIGN_STRETCH) {
        ltd_image_set_rotation(obj, 0);
        ltd_image_set_pivot(obj, 0, 0);
        int32_t scale_x = ltd_obj_get_width(obj) * LTD_SCALE_NONE / img->w;
        int32_t scale_y = ltd_obj_get_height(obj) * LTD_SCALE_NONE / img->h;
        scale_update(obj, scale_x, scale_y);
    }
    else if(img->align == LTD_IMAGE_ALIGN_TILE) {
        ltd_image_set_rotation(obj, 0);
        ltd_image_set_pivot(obj, 0, 0);
        scale_update(obj, LTD_SCALE_NONE, LTD_SCALE_NONE);
    }
}

void ltd_image_set_scale_x(ltd_obj_t * obj, double scale)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    int zoom = ceil((scale / 0.01f) * 2.56);

    ltd_image_t * img = (ltd_image_t *)obj;

    /*If scale is set internally, do no overwrite it*/
    if(img->align > LTD_IMAGE_ALIGN_AUTO_TRANSFORM) return;

    if(zoom == img->scale_x) return;

    if(zoom == 0) zoom = 1;

    scale_update(obj, zoom, img->scale_y);
}

void ltd_image_set_scale_y(ltd_obj_t * obj, double scale)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    int zoom = ceil((scale / 0.01f) * 2.56);
    
    ltd_image_t * img = (ltd_image_t *)obj;

    /*If scale is set internally, do no overwrite it*/
    if(img->align > LTD_IMAGE_ALIGN_AUTO_TRANSFORM) return;

    if(zoom == img->scale_y) return;

    if(zoom == 0) zoom = 1;

    scale_update(obj, img->scale_x, zoom);
}

void ltd_image_set_offset_x(ltd_obj_t * obj, int32_t x)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;

    img->offset.x = x;
    ltd_obj_invalidate(obj);
}

void ltd_image_set_offset_y(ltd_obj_t * obj, int32_t y)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_image_t * img = (ltd_image_t *)obj;

    img->offset.y = y;
    ltd_obj_invalidate(obj);
}

/**********************
 *   PUBLIC FUNCTIONS
 **********************/

ltd_obj_t* ltd_image_create(ltd_obj_t* parent, const char* src)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(obj);
    ltd_image_set_src(obj, src);

    return obj;
}

void ltd_image_set_size(ltd_obj_t * obj, int w, int h, const char* mode)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    int mode_int = LTD_IMAGE_FILL_NONE;
    if(strequal(mode, "fill"))
    {
        mode_int = LTD_IMAGE_FILL_FILL;
    }
    else if(strequal(mode, "stretch"))
    {
        mode_int = LTD_IMAGE_FILL_STRETCH;
    }
    else if(strequal(mode, "center"))
    {
        mode_int = LTD_IMAGE_FILL_CENTER;
    }
    else if(strequal(mode, "none"))
    {
        mode_int = LTD_IMAGE_FILL_NONE;
    }

    const void* src = ltd_image_get_src(obj);

    ltd_image_header_t header;
    bool res = ltd_image_decoder_get_info(src, &header);

    if(mode_int == LTD_IMAGE_FILL_NONE)
    {
        goto end;
    }
    else if(mode_int == LTD_IMAGE_FILL_STRETCH)
    {
        double scalew = (double)w / (double)header.w;
        int zoomw = ceil((scalew / 0.01f) * 2.56);
        ltd_image_set_scale_x(obj, zoomw);

        double scaleh = (double)h / (double)header.h;
        int zoomh = ceil((scaleh / 0.01f) * 2.56);
        ltd_image_set_scale_y(obj, zoomh);
    }
    else if(mode_int == LTD_IMAGE_FILL_FILL)
    {
        int zoom = 1;
        if(header.w >= header.h)
        {
            double scaleh = (double)h / (double)header.h;
            zoom = ceil((scaleh / 0.01f) * 2.56);
        }
        else
        {
            double scalew = (double)w / (double)header.w;
            zoom = ceil((scalew / 0.01f) * 2.56);
        }

        ltd_image_set_scale_x(obj, zoom);
        ltd_image_set_scale_y(obj, zoom);
    }
    else if(mode_int == LTD_IMAGE_FILL_CENTER)
    {
        int zoom = 1;
        if(header.w >= header.h)
        {
            double scalew = (double)w / (double)header.w;
            zoom = ceil((scalew / 0.01f) * 2.56);
        }
        else
        {
            double scaleh = (double)h / (double)header.h;
            zoom = ceil((scaleh / 0.01f) * 2.56);
        }

        ltd_image_set_scale_x(obj, zoom);
        ltd_image_set_scale_y(obj, zoom);
    }

    end:
    ltd_obj_set_size(obj, w, h);
}

void ltd_image_set_scale(ltd_obj_t * obj, double scale)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    int zoom = ceil((scale / 0.01f) * 2.56);

    ltd_image_t * img = (ltd_image_t *)obj;

    /*If scale is set internally, do no overwrite it*/
    if(img->align > LTD_IMAGE_ALIGN_AUTO_TRANSFORM) return;

    if(zoom == img->scale_x && zoom == img->scale_y) return;

    if(zoom == 0) zoom = 1;

    scale_update(obj, zoom, zoom);
}

#endif /*CONFIG_USE_IMAGE*/