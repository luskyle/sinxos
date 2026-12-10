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

#include "sinxos/gui/controls/sinxos-image.h"
#include "sinxos/gui/controls/sinxos-image-private.h"
#include "sinxos/math/math.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/sinxos-obj-property.h"

#ifdef CONFIG_USE_IMAGE

#define MY_CLASS &sinxos_image_class

static void sinxos_image_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_image_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj);
static void sinxos_image_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e);
static void draw_image(sinxos_event_t * e);
static void scale_update(sinxos_obj_t * obj, int32_t scale_x, int32_t scale_y);
static void update_align(sinxos_obj_t * obj);

#ifdef CONFIG_USE_OBJ_PROPERTY
static const sinxos_property_ops_t properties[] = {
    {
        .id = SINXOS_PROPERTY_IMAGE_SRC,
        .setter = sinxos_image_set_src,
        .getter = sinxos_image_get_src,
    },
    {
        .id = SINXOS_PROPERTY_IMAGE_OFFSET_X,
        .setter = sinxos_image_set_offset_x,
        .getter = sinxos_image_get_offset_x,
    },
    {
        .id = SINXOS_PROPERTY_IMAGE_OFFSET_Y,
        .setter = sinxos_image_set_offset_y,
        .getter = sinxos_image_get_offset_y,
    },
    {
        .id = SINXOS_PROPERTY_IMAGE_ROTATION,
        .setter = sinxos_image_set_rotation,
        .getter = sinxos_image_get_rotation,
    },
    {
        .id = SINXOS_PROPERTY_IMAGE_PIVOT,
        .setter = _sinxos_image_set_pivot,
        .getter = sinxos_image_get_pivot,
    },
    {
        .id = SINXOS_PROPERTY_IMAGE_SCALE,
        .setter = sinxos_image_set_scale,
        .getter = sinxos_image_get_scale,
    },
    {
        .id = SINXOS_PROPERTY_IMAGE_SCALE_X,
        .setter = sinxos_image_set_scale_x,
        .getter = sinxos_image_get_scale_x,
    },
    {
        .id = SINXOS_PROPERTY_IMAGE_SCALE_Y,
        .setter = sinxos_image_set_scale_y,
        .getter = sinxos_image_get_scale_y,
    },
    {
        .id = SINXOS_PROPERTY_IMAGE_BLEND_MODE,
        .setter = sinxos_image_set_blend_mode,
        .getter = sinxos_image_get_blend_mode,
    },
    {
        .id = SINXOS_PROPERTY_IMAGE_ANTIALIAS,
        .setter = sinxos_image_set_antialias,
        .getter = sinxos_image_get_antialias,
    },
    {
        .id = SINXOS_PROPERTY_IMAGE_ALIGN,
        .setter = sinxos_image_set_align,
        .getter = sinxos_image_get_align,
    },
};
#endif

/**********************
 *  STATIC VARIABLES
 **********************/
const sinxos_obj_class_t sinxos_image_class = {
    .constructor_cb = sinxos_image_constructor,
    .destructor_cb = sinxos_image_destructor,
    .event_cb = sinxos_image_event,
    .width_def = SINXOS_SIZE_CONTENT,
    .height_def = SINXOS_SIZE_CONTENT,
    .instance_size = sizeof(sinxos_image_t),
    .base_class = &sinxos_obj_class,
    .name = "image",
#ifdef CONFIG_USE_OBJ_PROPERTY
    .prop_index_start = SINXOS_PROPERTY_IMAGE_START,
    .prop_index_end = SINXOS_PROPERTY_IMAGE_END,
    .properties = properties,
    .properties_count = sizeof(properties) / sizeof(properties[0]),
#endif
};

/*=====================
 * Setter functions
 *====================*/

void sinxos_image_set_src(sinxos_obj_t * obj, const void * src)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    if(src == NULL)
    {
        return;
    }

    sinxos_obj_invalidate(obj);

    sinxos_image_src_t src_type = sinxos_image_src_get_type(src);
    sinxos_image_t * img = (sinxos_image_t *)obj;

#if defined(CONFIG_USE_LOG)
    switch(src_type) {
        case SINXOS_IMAGE_SRC_FILE:
            SINXOS_LOG_TRACE("`SINXOS_IMAGE_SRC_FILE` type found");
            break;
        case SINXOS_IMAGE_SRC_VARIABLE:
            SINXOS_LOG_TRACE("`SINXOS_IMAGE_SRC_VARIABLE` type found");
            break;
        case SINXOS_IMAGE_SRC_SYMBOL:
            SINXOS_LOG_TRACE("`SINXOS_IMAGE_SRC_SYMBOL` type found");
            break;
        default:
            SINXOS_LOG_WARN("unknown type");
    }
#endif

    /*If the new source type is unknown free the memories of the old source*/
    if(src_type == SINXOS_IMAGE_SRC_UNKNOWN) {
        SINXOS_LOG_WARN("unknown image type");
        if(img->src_type == SINXOS_IMAGE_SRC_SYMBOL || img->src_type == SINXOS_IMAGE_SRC_FILE) {
            free((void *)img->src);
        }
        img->src      = NULL;
        img->src_type = SINXOS_IMAGE_SRC_UNKNOWN;
        return;
    }

    sinxos_image_header_t header;
    bool res = sinxos_image_decoder_get_info(src, &header);

    if(res != true) {
#ifdef CONFIG_USE_LOG
        char buf[24];
        SINXOS_LOG_WARN("failed to get image info: %s",
                    src_type == SINXOS_IMAGE_SRC_FILE ? (const char *)src : (snprintf(buf, sizeof(buf), "%p", src), buf));
#endif /*SINXOS_USE_LOG*/
        return;
    }

    /*Save the source*/
    if(src_type == SINXOS_IMAGE_SRC_VARIABLE) {
        /*If memory was allocated because of the previous `src_type` then free it*/
        if(img->src_type == SINXOS_IMAGE_SRC_FILE || img->src_type == SINXOS_IMAGE_SRC_SYMBOL) {
            free((void *)img->src);
        }
        img->src = src;
    }
    else if(src_type == SINXOS_IMAGE_SRC_FILE || src_type == SINXOS_IMAGE_SRC_SYMBOL) {
        /*If the new and the old src are the same then it was only a refresh.*/
        if(img->src != src) {
            const void * old_src = NULL;
            /*If memory was allocated because of the previous `src_type` then save its pointer and free after allocation.
             *It's important to allocate first to be sure the new data will be on a new address.
             *Else `img_cache` wouldn't see the change in source.*/
            if(img->src_type == SINXOS_IMAGE_SRC_FILE || img->src_type == SINXOS_IMAGE_SRC_SYMBOL) {
                old_src = img->src;
            }
            char * new_str = strdup(src);
            assert(new_str);
            if(new_str == NULL) return;
            img->src = new_str;

            if(old_src) free((void *)old_src);
        }
    }

    if(src_type == SINXOS_IMAGE_SRC_SYMBOL) {
        /*`sinxos_image_dsc_get_info` couldn't set the width and height of a font so set it here*/
        const sinxos_font_t * font = sinxos_obj_get_style_text_font(obj, SINXOS_PART_MAIN);
        int32_t letter_space = sinxos_obj_get_style_text_letter_space(obj, SINXOS_PART_MAIN);
        int32_t line_space = sinxos_obj_get_style_text_line_space(obj, SINXOS_PART_MAIN);
        sinxos_point_t size;
        sinxos_text_get_size(&size, src, font, letter_space, line_space, SINXOS_COORD_MAX, SINXOS_TEXT_FLAG_NONE);
        header.w = size.x;
        header.h = size.y;
    }

    img->src_type = src_type;
    img->w        = header.w;
    img->h        = header.h;
    img->cf       = header.cf;

    sinxos_obj_refresh_self_size(obj);

    update_align(obj);

    /*Provide enough room for the rotated corners*/
    if(img->rotation || img->scale_x != SINXOS_SCALE_NONE || img->scale_y != SINXOS_SCALE_NONE) {
        sinxos_obj_refresh_ext_draw_size(obj);
    }

    sinxos_obj_invalidate(obj);
}

void sinxos_image_set_rotation(sinxos_obj_t * obj, int32_t angle)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;
    if(img->align > SINXOS_IMAGE_ALIGN_AUTO_TRANSFORM) {
        angle = 0;
    }
    else {
        while(angle >= 3600) angle -= 3600;
        while(angle < 0) angle += 3600;
    }

    if((uint32_t)angle == img->rotation) return;

    sinxos_obj_update_layout(obj);  /*Be sure the object's size is calculated*/
    int32_t w = sinxos_obj_get_width(obj);
    int32_t h = sinxos_obj_get_height(obj);
    sinxos_area_t a;
    sinxos_point_t pivot_px;
    sinxos_image_get_pivot(obj, &pivot_px);
    _sinxos_image_buf_get_transformed_area(&a, w, h, img->rotation, img->scale_x, img->scale_y, &pivot_px);
    a.x1 += obj->coords.x1;
    a.y1 += obj->coords.y1;
    a.x2 += obj->coords.x1;
    a.y2 += obj->coords.y1;
    sinxos_obj_invalidate_area(obj, &a);

    img->rotation = angle;

    /* Disable invalidations because sinxos_obj_refresh_ext_draw_size would invalidate
     * the whole ext draw area */
    sinxos_display_t * disp = sinxos_obj_get_display(obj);
    sinxos_display_enable_invalidation(disp, false);
    sinxos_obj_refresh_ext_draw_size(obj);
    sinxos_display_enable_invalidation(disp, true);

    _sinxos_image_buf_get_transformed_area(&a, w, h, img->rotation, img->scale_x, img->scale_y, &pivot_px);
    a.x1 += obj->coords.x1;
    a.y1 += obj->coords.y1;
    a.x2 += obj->coords.x1;
    a.y2 += obj->coords.y1;
    sinxos_obj_invalidate_area(obj, &a);
}

void sinxos_image_set_pivot(sinxos_obj_t * obj, int32_t x, int32_t y)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;
    if(img->align > SINXOS_IMAGE_ALIGN_AUTO_TRANSFORM) {
        x = 0;
        y = 0;
    }

    if(img->pivot.x == x && img->pivot.y == y) return;

    sinxos_obj_update_layout(obj);  /*Be sure the object's size is calculated*/
    int32_t w = sinxos_obj_get_width(obj);
    int32_t h = sinxos_obj_get_height(obj);
    sinxos_area_t a;
    sinxos_point_t pivot_px;
    sinxos_image_get_pivot(obj, &pivot_px);
    _sinxos_image_buf_get_transformed_area(&a, w, h, img->rotation, img->scale_x, img->scale_y, &pivot_px);
    a.x1 += obj->coords.x1;
    a.y1 += obj->coords.y1;
    a.x2 += obj->coords.x1;
    a.y2 += obj->coords.y1;
    sinxos_obj_invalidate_area(obj, &a);

    sinxos_point_set(&img->pivot, x, y);

    /* Disable invalidations because sinxos_obj_refresh_ext_draw_size would invalidate
     * the whole ext draw area */
    sinxos_display_t * disp = sinxos_obj_get_display(obj);
    sinxos_display_enable_invalidation(disp, false);
    sinxos_obj_refresh_ext_draw_size(obj);
    sinxos_display_enable_invalidation(disp, true);

    sinxos_image_get_pivot(obj, &pivot_px);
    _sinxos_image_buf_get_transformed_area(&a, w, h, img->rotation, img->scale_x, img->scale_y, &pivot_px);
    a.x1 += obj->coords.x1;
    a.y1 += obj->coords.y1;
    a.x2 += obj->coords.x1;
    a.y2 += obj->coords.y1;
    sinxos_obj_invalidate_area(obj, &a);
}

void sinxos_image_set_blend_mode(sinxos_obj_t * obj, sinxos_blend_mode_t blend_mode)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;

    /*If scale is set internally, do no overwrite it*/
    if(img->blend_mode == blend_mode) return;

    img->blend_mode = blend_mode;

    sinxos_obj_invalidate(obj);
}

void sinxos_image_set_antialias(sinxos_obj_t * obj, bool antialias)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;
    if(antialias == img->antialias) return;

    img->antialias = antialias;
    sinxos_obj_invalidate(obj);
}

void sinxos_image_set_align(sinxos_obj_t * obj, sinxos_image_align_t align)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;
    if(align == img->align) return;

    img->align = align;

    update_align(obj);

    sinxos_obj_invalidate(obj);
}

/*=====================
 * Getter functions
 *====================*/

const void * sinxos_image_get_src(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;

    return img->src;
}

int32_t sinxos_image_get_offset_x(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;

    return img->offset.x;
}

int32_t sinxos_image_get_offset_y(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;

    return img->offset.y;
}

int32_t sinxos_image_get_rotation(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;

    return img->rotation;
}

void sinxos_image_get_pivot(sinxos_obj_t * obj, sinxos_point_t * pivot)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;

    pivot->x = sinxos_pct_to_px(img->pivot.x, img->w);
    pivot->y = sinxos_pct_to_px(img->pivot.y, img->h);
}

int32_t sinxos_image_get_scale(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;

    return img->scale_x;
}

int32_t sinxos_image_get_scale_x(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;

    return img->scale_x;
}

int32_t sinxos_image_get_scale_y(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;

    return img->scale_y;
}

sinxos_blend_mode_t sinxos_image_get_blend_mode(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;

    return img->blend_mode;
}

bool sinxos_image_get_antialias(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;

    return img->antialias ? true : false;
}

sinxos_image_align_t sinxos_image_get_align(sinxos_obj_t * obj)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;

    return img->align;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void sinxos_image_constructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    SINXOS_TRACE_OBJ_CREATE("begin");

    sinxos_image_t * img = (sinxos_image_t *)obj;

    img->src       = NULL;
    img->src_type  = SINXOS_IMAGE_SRC_UNKNOWN;
    img->cf        = SINXOS_COLOR_FORMAT_UNKNOWN;
    img->w         = sinxos_obj_get_width(obj);
    img->h         = sinxos_obj_get_height(obj);
    img->rotation     = 0;
    img->scale_x      = SINXOS_SCALE_NONE;
    img->scale_y      = SINXOS_SCALE_NONE;
    img->antialias = CONFIG_COLOR_DEPTH > 8 ? 1 : 0;
    sinxos_point_set(&img->offset, 0, 0);
    sinxos_point_set(&img->pivot, SINXOS_PCT(50), SINXOS_PCT(50)); /*Default pivot to image center*/
    img->align     = SINXOS_IMAGE_ALIGN_CENTER;

    sinxos_obj_remove_flag(obj, SINXOS_OBJ_FLAG_CLICKABLE);
    sinxos_obj_add_flag(obj, SINXOS_OBJ_FLAG_ADV_HITTEST);

    SINXOS_TRACE_OBJ_CREATE("finished");
}

static void sinxos_image_destructor(const sinxos_obj_class_t * class_p, sinxos_obj_t * obj)
{
    sinxos_image_t * img = (sinxos_image_t *)obj;
    if(img->src_type == SINXOS_IMAGE_SRC_FILE || img->src_type == SINXOS_IMAGE_SRC_SYMBOL) {
        free((void *)img->src);
        img->src      = NULL;
        img->src_type = SINXOS_IMAGE_SRC_UNKNOWN;
    }
}

static void sinxos_image_event(const sinxos_obj_class_t * class_p, sinxos_event_t * e)
{
    sinxos_gui_event_code_t code = sinxos_event_get_code(e);

    /*Call the ancestor's event handler*/
    bool res = sinxos_obj_event_base(MY_CLASS, e);
    if(res != true) return;

    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_image_t * img = (sinxos_image_t *)obj;
    sinxos_point_t pivot_px;
    sinxos_image_get_pivot(obj, &pivot_px);

    if(code == GUI_EVENT_STYLE_CHANGED) {
        /*Refresh the file name to refresh the symbol text size*/
        if(img->src_type == SINXOS_IMAGE_SRC_SYMBOL) {
            sinxos_image_set_src(obj, img->src);
        }
        else {
            /*With transformation it might change*/
            sinxos_obj_refresh_ext_draw_size(obj);
        }
    }
    else if(code == GUI_EVENT_REFR_EXT_DRAW_SIZE) {

        int32_t * s = sinxos_event_get_param(e);

        /*If the image has angle provide enough room for the rotated corners*/
        if(img->rotation || img->scale_x != SINXOS_SCALE_NONE || img->scale_y != SINXOS_SCALE_NONE) {
            sinxos_area_t a;
            int32_t w = sinxos_obj_get_width(obj);
            int32_t h = sinxos_obj_get_height(obj);
            _sinxos_image_buf_get_transformed_area(&a, w, h, img->rotation, img->scale_x, img->scale_y, &pivot_px);
            *s = MAX2(*s, -a.x1);
            *s = MAX2(*s, -a.y1);
            *s = MAX2(*s, a.x2 - w);
            *s = MAX2(*s, a.y2 - h);
        }
    }
    else if(code == GUI_EVENT_GET_SELF_SIZE) {
        sinxos_point_t * p = sinxos_event_get_param(e);
        p->x = img->w;
        p->y = img->h;
    }
    else if(code == GUI_EVENT_DRAW_MAIN || code == GUI_EVENT_DRAW_POST || code == GUI_EVENT_COVER_CHECK) {
        draw_image(e);
    }
}

static void draw_image(sinxos_event_t * e)
{
    sinxos_gui_event_code_t code = sinxos_event_get_code(e);
    sinxos_obj_t * obj = sinxos_event_get_current_target(e);
    sinxos_image_t * img = (sinxos_image_t *)obj;
    if(code == GUI_EVENT_COVER_CHECK) {
        sinxos_cover_check_info_t * info = sinxos_event_get_param(e);
        if(info->res == SINXOS_COVER_RES_MASKED) return;
        if(img->src_type == SINXOS_IMAGE_SRC_UNKNOWN || img->src_type == SINXOS_IMAGE_SRC_SYMBOL) {
            info->res = SINXOS_COVER_RES_NOT_COVER;
            return;
        }

        /*Non true color format might have "holes"*/
        if(sinxos_color_format_has_alpha(img->cf)) {
            info->res = SINXOS_COVER_RES_NOT_COVER;
            return;
        }

        /*With not SINXOS_OPA_COVER images can't cover an area */
        if(sinxos_obj_get_style_image_opa(obj, SINXOS_PART_MAIN) != SINXOS_OPA_COVER) {
            info->res = SINXOS_COVER_RES_NOT_COVER;
            return;
        }

        if(img->rotation != 0) {
            info->res = SINXOS_COVER_RES_NOT_COVER;
            return;
        }

        if(img->scale_x == SINXOS_SCALE_NONE && img->scale_y == SINXOS_SCALE_NONE) {
            if(_sinxos_area_is_in(info->area, &obj->coords, 0) == false) {
                info->res = SINXOS_COVER_RES_NOT_COVER;
                return;
            }
        }
        else {
            sinxos_area_t a;
            sinxos_point_t pivot_px;
            sinxos_image_get_pivot(obj, &pivot_px);
            _sinxos_image_buf_get_transformed_area(&a, sinxos_obj_get_width(obj), sinxos_obj_get_height(obj), 0, img->scale_x, img->scale_y, &pivot_px);
            a.x1 += obj->coords.x1;
            a.y1 += obj->coords.y1;
            a.x2 += obj->coords.x1;
            a.y2 += obj->coords.y1;

            if(_sinxos_area_is_in(info->area, &a, 0) == false) {
                info->res = SINXOS_COVER_RES_NOT_COVER;
                return;
            }
        }
    }
    else if(code == GUI_EVENT_DRAW_MAIN) {

        if(img->h == 0 || img->w == 0) return;
        if(img->scale_x == 0 || img->scale_y == 0) return;

        sinxos_layer_t * layer = sinxos_event_get_layer(e);

        if(img->src_type == SINXOS_IMAGE_SRC_FILE || img->src_type == SINXOS_IMAGE_SRC_VARIABLE) {
            sinxos_draw_image_dsc_t draw_dsc;
            sinxos_draw_image_dsc_init(&draw_dsc);
            sinxos_obj_init_draw_image_dsc(obj, SINXOS_PART_MAIN, &draw_dsc);

            sinxos_area_t clip_area_ori = layer->_clip_area;

            sinxos_image_get_pivot(obj, &draw_dsc.pivot);
            draw_dsc.scale_x = img->scale_x;
            draw_dsc.scale_y = img->scale_y;
            draw_dsc.rotation = img->rotation;
            draw_dsc.antialias = img->antialias;
            draw_dsc.blend_mode = img->blend_mode;
            draw_dsc.src = img->src;

            sinxos_area_t img_area = {
                obj->coords.x1, obj->coords.y1,
                obj->coords.x1 + img->w - 1,
                obj->coords.y1 + img->h - 1
            };
            if(img->align < SINXOS_IMAGE_ALIGN_AUTO_TRANSFORM) {
                sinxos_area_align(&obj->coords, &img_area, img->align, img->offset.x, img->offset.y);
            }
            else if(img->align == SINXOS_IMAGE_ALIGN_TILE) {
                _sinxos_area_intersect(&layer->_clip_area, &layer->_clip_area, &obj->coords);
                sinxos_area_move(&img_area, img->offset.x, img->offset.y);

                sinxos_area_move(&img_area,
                             ((layer->_clip_area.x1 - img_area.x1 - (img->w - 1)) / img->w) * img->w,
                             ((layer->_clip_area.y1 - img_area.y1 - (img->h - 1)) / img->h) * img->h);
                draw_dsc.tile = 1;
            }

            sinxos_draw_image(layer, &draw_dsc, &img_area);
            layer->_clip_area = clip_area_ori;

        }
        else if(img->src_type == SINXOS_IMAGE_SRC_SYMBOL) {
            sinxos_draw_label_dsc_t label_dsc;
            sinxos_draw_label_dsc_init(&label_dsc);
            sinxos_obj_init_draw_label_dsc(obj, SINXOS_PART_MAIN, &label_dsc);
            label_dsc.text = img->src;
            sinxos_draw_label(layer, &label_dsc, &obj->coords);
        }
        else if(img->src == NULL) {
            /*Do not need to draw image when src is NULL*/
            SINXOS_LOG_WARN("image source is NULL");
        }
        else {
            /*Trigger the error handler of image draw*/
            SINXOS_LOG_WARN("image source type is unknown");
        }
    }
}

static void scale_update(sinxos_obj_t * obj, int32_t scale_x, int32_t scale_y)
{
    sinxos_image_t * img = (sinxos_image_t *)obj;

    sinxos_obj_update_layout(obj);  /*Be sure the object's size is calculated*/
    int32_t w = sinxos_obj_get_width(obj);
    int32_t h = sinxos_obj_get_height(obj);
    sinxos_area_t a;
    sinxos_point_t pivot_px;
    sinxos_image_get_pivot(obj, &pivot_px);
    _sinxos_image_buf_get_transformed_area(&a, w, h, img->rotation, img->scale_x, img->scale_y, &pivot_px);
    a.x1 += obj->coords.x1 - 1;
    a.y1 += obj->coords.y1 - 1;
    a.x2 += obj->coords.x1 + 1;
    a.y2 += obj->coords.y1 + 1;
    sinxos_obj_invalidate_area(obj, &a);

    img->scale_x = scale_x;
    img->scale_y = scale_y;

    /* Disable invalidations because sinxos_obj_refresh_ext_draw_size would invalidate
     * the whole ext draw area */
    sinxos_display_t * disp = sinxos_obj_get_display(obj);
    sinxos_display_enable_invalidation(disp, false);
    sinxos_obj_refresh_ext_draw_size(obj);
    sinxos_display_enable_invalidation(disp, true);

    _sinxos_image_buf_get_transformed_area(&a, w, h, img->rotation, img->scale_x, img->scale_y, &pivot_px);
    a.x1 += obj->coords.x1 - 1;
    a.y1 += obj->coords.y1 - 1;
    a.x2 += obj->coords.x1 + 1;
    a.y2 += obj->coords.y1 + 1;
    sinxos_obj_invalidate_area(obj, &a);
}

static void update_align(sinxos_obj_t * obj)
{
    sinxos_image_t * img = (sinxos_image_t *)obj;
    if(img->align == SINXOS_IMAGE_ALIGN_STRETCH) {
        sinxos_image_set_rotation(obj, 0);
        sinxos_image_set_pivot(obj, 0, 0);
        int32_t scale_x = sinxos_obj_get_width(obj) * SINXOS_SCALE_NONE / img->w;
        int32_t scale_y = sinxos_obj_get_height(obj) * SINXOS_SCALE_NONE / img->h;
        scale_update(obj, scale_x, scale_y);
    }
    else if(img->align == SINXOS_IMAGE_ALIGN_TILE) {
        sinxos_image_set_rotation(obj, 0);
        sinxos_image_set_pivot(obj, 0, 0);
        scale_update(obj, SINXOS_SCALE_NONE, SINXOS_SCALE_NONE);
    }
}

void sinxos_image_set_scale_x(sinxos_obj_t * obj, double scale)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    int zoom = ceil((scale / 0.01f) * 2.56);

    sinxos_image_t * img = (sinxos_image_t *)obj;

    /*If scale is set internally, do no overwrite it*/
    if(img->align > SINXOS_IMAGE_ALIGN_AUTO_TRANSFORM) return;

    if(zoom == img->scale_x) return;

    if(zoom == 0) zoom = 1;

    scale_update(obj, zoom, img->scale_y);
}

void sinxos_image_set_scale_y(sinxos_obj_t * obj, double scale)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    int zoom = ceil((scale / 0.01f) * 2.56);
    
    sinxos_image_t * img = (sinxos_image_t *)obj;

    /*If scale is set internally, do no overwrite it*/
    if(img->align > SINXOS_IMAGE_ALIGN_AUTO_TRANSFORM) return;

    if(zoom == img->scale_y) return;

    if(zoom == 0) zoom = 1;

    scale_update(obj, img->scale_x, zoom);
}

void sinxos_image_set_offset_x(sinxos_obj_t * obj, int32_t x)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;

    img->offset.x = x;
    sinxos_obj_invalidate(obj);
}

void sinxos_image_set_offset_y(sinxos_obj_t * obj, int32_t y)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    sinxos_image_t * img = (sinxos_image_t *)obj;

    img->offset.y = y;
    sinxos_obj_invalidate(obj);
}

/**********************
 *   PUBLIC FUNCTIONS
 **********************/

sinxos_obj_t* sinxos_image_create(sinxos_obj_t* parent, const char* src)
{
    SINXOS_LOG_INFO("begin");
    sinxos_obj_t * obj = sinxos_obj_class_create_obj(MY_CLASS, parent);
    sinxos_obj_class_init_obj(obj);
    sinxos_image_set_src(obj, src);

    return obj;
}

void sinxos_image_set_size(sinxos_obj_t * obj, int w, int h, const char* mode)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    int mode_int = SINXOS_IMAGE_FILL_NONE;
    if(strequal(mode, "fill"))
    {
        mode_int = SINXOS_IMAGE_FILL_FILL;
    }
    else if(strequal(mode, "stretch"))
    {
        mode_int = SINXOS_IMAGE_FILL_STRETCH;
    }
    else if(strequal(mode, "center"))
    {
        mode_int = SINXOS_IMAGE_FILL_CENTER;
    }
    else if(strequal(mode, "none"))
    {
        mode_int = SINXOS_IMAGE_FILL_NONE;
    }

    const void* src = sinxos_image_get_src(obj);

    sinxos_image_header_t header;
    bool res = sinxos_image_decoder_get_info(src, &header);

    if(mode_int == SINXOS_IMAGE_FILL_NONE)
    {
        goto end;
    }
    else if(mode_int == SINXOS_IMAGE_FILL_STRETCH)
    {
        double scalew = (double)w / (double)header.w;
        int zoomw = ceil((scalew / 0.01f) * 2.56);
        sinxos_image_set_scale_x(obj, zoomw);

        double scaleh = (double)h / (double)header.h;
        int zoomh = ceil((scaleh / 0.01f) * 2.56);
        sinxos_image_set_scale_y(obj, zoomh);
    }
    else if(mode_int == SINXOS_IMAGE_FILL_FILL)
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

        sinxos_image_set_scale_x(obj, zoom);
        sinxos_image_set_scale_y(obj, zoom);
    }
    else if(mode_int == SINXOS_IMAGE_FILL_CENTER)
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

        sinxos_image_set_scale_x(obj, zoom);
        sinxos_image_set_scale_y(obj, zoom);
    }

    end:
    sinxos_obj_set_size(obj, w, h);
}

void sinxos_image_set_scale(sinxos_obj_t * obj, double scale)
{
    SINXOS_ASSERT_OBJ(obj, MY_CLASS);

    int zoom = ceil((scale / 0.01f) * 2.56);

    sinxos_image_t * img = (sinxos_image_t *)obj;

    /*If scale is set internally, do no overwrite it*/
    if(img->align > SINXOS_IMAGE_ALIGN_AUTO_TRANSFORM) return;

    if(zoom == img->scale_x && zoom == img->scale_y) return;

    if(zoom == 0) zoom = 1;

    scale_update(obj, zoom, zoom);
}

#endif /*CONFIG_USE_IMAGE*/