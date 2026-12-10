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

#include "sinxos/gui/core/draw/ltd-draw.h"

#ifdef CONFIG_USE_SDL_DRAW

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>

#include "sinxos/gui/core/draw/sdl/ltd-draw-sdl.h"
#include "sinxos/gui/core/ltd-gui-refresh.h"
#include "sinxos/gui/core/ltd-display-private.h"
#include "sinxos/string.h"
// #include "hal/screen/pc/ltd-screen-pc.h"

#define DRAW_UNIT_ID_SDL     100

typedef struct {
    ltd_draw_dsc_base_t * draw_dsc;
    int32_t w;
    int32_t h;
    SDL_Texture * texture;
} cache_data_t;


static void execute_drawing(ltd_draw_sdl_unit_t * u);

static int32_t dispatch(ltd_draw_unit_t * draw_unit, ltd_layer_t * layer);

static int32_t evaluate(ltd_draw_unit_t * draw_unit, ltd_draw_task_t * task);

static bool draw_to_texture(ltd_draw_sdl_unit_t * u, cache_data_t * data);

static uint8_t sdl_render_buf[2048 * 1024 * 4];

static SDL_Texture * layer_get_texture(ltd_layer_t * layer);

static bool sdl_texture_cache_create_cb(cache_data_t * cached_data, void * user_data)
{
    return draw_to_texture((ltd_draw_sdl_unit_t *)user_data, cached_data);
}

static void sdl_texture_cache_free_cb(cache_data_t * cached_data, void * user_data)
{
    free(cached_data->draw_dsc);
    SDL_DestroyTexture(cached_data->texture);
    cached_data->draw_dsc = NULL;
    cached_data->texture = NULL;
}

static ltd_cache_compare_res_t sdl_texture_cache_compare_cb(const cache_data_t * lhs, const cache_data_t * rhs)
{
    if(lhs == rhs) return 0;

    if(lhs->w != rhs->w) {
        return lhs->w > rhs->w ? 1 : -1;
    }
    if(lhs->h != rhs->h) {
        return lhs->h > rhs->h ? 1 : -1;
    }

    uint32_t lhs_dsc_size = lhs->draw_dsc->dsc_size;
    uint32_t rhs_dsc_size = rhs->draw_dsc->dsc_size;

    if(lhs_dsc_size != rhs_dsc_size) {
        return lhs_dsc_size > rhs_dsc_size ? 1 : -1;
    }

    int cmp_res = memcmp(lhs->draw_dsc, rhs->draw_dsc, lhs->draw_dsc->dsc_size);

    if(cmp_res != 0) {
        return cmp_res > 0 ? 1 : -1;
    }

    return 0;
}

void ltd_draw_sdl_init(void)
{
    ltd_draw_sdl_unit_t * draw_sdl_unit = ltd_draw_create_unit(sizeof(ltd_draw_sdl_unit_t));
    draw_sdl_unit->base_unit.dispatch_cb = dispatch;
    draw_sdl_unit->base_unit.evaluate_cb = evaluate;
    draw_sdl_unit->texture_cache = ltd_cache_create(&ltd_cache_class_lru_rb_count,
    sizeof(cache_data_t), 128, (ltd_cache_ops_t) {
        .compare_cb = (ltd_cache_compare_cb_t)sdl_texture_cache_compare_cb,
        .create_cb = (ltd_cache_create_cb_t)sdl_texture_cache_create_cb,
        .free_cb = (ltd_cache_free_cb_t)sdl_texture_cache_free_cb,
    });
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static int32_t dispatch(ltd_draw_unit_t * draw_unit, ltd_layer_t * layer)
{
    ltd_draw_sdl_unit_t * draw_sdl_unit = (ltd_draw_sdl_unit_t *) draw_unit;

    /*Return immediately if it's busy with a draw task*/
    if(draw_sdl_unit->task_act) return 0;

    ltd_draw_task_t * t = NULL;
    t = ltd_draw_get_next_available_task(layer, NULL, DRAW_UNIT_ID_SDL);
    if(t == NULL) return -1;

    ltd_display_t * disp = ltd_refresh_get_display();
    SDL_Texture * texture = layer_get_texture(layer);
    if(layer != disp->layer_head && texture == NULL) {
        void * buf = ltd_draw_layer_alloc_buf(layer);
        if(buf == NULL) return -1;

        SDL_Renderer * renderer = ltd_sdl_window_get_renderer(disp);
        int32_t w = ltd_area_get_width(&layer->buf_area);
        int32_t h = ltd_area_get_height(&layer->buf_area);
        layer->user_data = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
    }

    t->state = LTD_DRAW_TASK_STATE_IN_PROGRESS;
    draw_sdl_unit->base_unit.target_layer = layer;
    draw_sdl_unit->base_unit.clip_area = &t->clip_area;
    draw_sdl_unit->task_act = t;

    execute_drawing(draw_sdl_unit);

    draw_sdl_unit->task_act->state = LTD_DRAW_TASK_STATE_READY;
    draw_sdl_unit->task_act = NULL;

    /*The draw unit is free now. Request a new dispatching as it can get a new task*/
    ltd_draw_dispatch_request();
    return 1;
}

static int32_t evaluate(ltd_draw_unit_t * draw_unit, ltd_draw_task_t * task)
{
    if(((ltd_draw_dsc_base_t *)task->draw_dsc)->user_data == NULL) {
        task->preference_score = 0;
        task->preferred_draw_unit_id = DRAW_UNIT_ID_SDL;
    }
    return 0;
}

static bool draw_to_texture(ltd_draw_sdl_unit_t * u, cache_data_t * data)
{
    ltd_draw_task_t * task = u->task_act;

    ltd_layer_t dest_layer;
    memset(&dest_layer, 0, sizeof(dest_layer));
    dest_layer.draw_buf = CONFIG_DRAW_BUF_ALIGN(sdl_render_buf, LTD_COLOR_FORMAT_ARGB8888);
    dest_layer.color_format = LTD_COLOR_FORMAT_ARGB8888;

    ltd_area_t a;
    _ltd_area_intersect(&a, u->base_unit.clip_area, &task->area);
    dest_layer.buf_area = task->area;
    dest_layer._clip_area = task->area;
    memset(sdl_render_buf, 0, ltd_area_get_size(&dest_layer.buf_area) * 4 + 100);

    ltd_display_t * disp = ltd_refresh_get_display();

    SDL_Texture * texture = NULL;
    switch(task->type) {
        case LTD_DRAW_TASK_TYPE_FILL: {
                ltd_draw_fill_dsc_t * fill_dsc = task->draw_dsc;
                ltd_draw_rect_dsc_t rect_dsc;
                ltd_draw_rect_dsc_init(&rect_dsc);
                rect_dsc.base.user_data = ltd_sdl_window_get_renderer(disp);
                rect_dsc.bg_color = fill_dsc->color;
                rect_dsc.bg_grad = fill_dsc->grad;
                rect_dsc.radius = fill_dsc->radius;
                rect_dsc.bg_opa = fill_dsc->opa;

                ltd_draw_rect(&dest_layer, &rect_dsc, &task->area);
            }
            break;
        case LTD_DRAW_TASK_TYPE_BORDER: {
                ltd_draw_border_dsc_t * border_dsc = task->draw_dsc;;
                ltd_draw_rect_dsc_t rect_dsc;
                ltd_draw_rect_dsc_init(&rect_dsc);
                rect_dsc.base.user_data = ltd_sdl_window_get_renderer(disp);
                rect_dsc.bg_opa = LTD_OPA_TRANSP;
                rect_dsc.radius = border_dsc->radius;
                rect_dsc.border_color = border_dsc->color;
                rect_dsc.border_opa = border_dsc->opa;
                rect_dsc.border_side = border_dsc->side;
                rect_dsc.border_width = border_dsc->width;
                ltd_draw_rect(&dest_layer, &rect_dsc, &task->area);
                break;
            }
        case LTD_DRAW_TASK_TYPE_LABEL: {
                ltd_draw_label_dsc_t label_dsc;
                ltd_draw_label_dsc_init(&label_dsc);
                memcpy(&label_dsc, task->draw_dsc, sizeof(label_dsc));
                label_dsc.base.user_data = ltd_sdl_window_get_renderer(disp);
                ltd_draw_label(&dest_layer, &label_dsc, &task->area);
            }
            break;
        case LTD_DRAW_TASK_TYPE_IMAGE: {
                ltd_draw_image_dsc_t * image_dsc = task->draw_dsc;
                //              SDL_Surface* loadImage(std::string path) {
                const char * path = image_dsc->src;
                SDL_Surface * surface = IMG_Load(&path[2]);
                if(surface == NULL) {
                    fprintf(stderr, "could not load image: %s\n", IMG_GetError());
                    return false;
                }

                SDL_Renderer * renderer = ltd_sdl_window_get_renderer(disp);
                texture = SDL_CreateTextureFromSurface(renderer, surface);
                break;
            }
        default:
            return false;
    }

    while(dest_layer.draw_task_head) {
        ltd_draw_dispatch_layer(disp, &dest_layer);
        if(dest_layer.draw_task_head) {
            ltd_draw_dispatch_wait_for_request();
        }
    }

    SDL_Rect rect;
    rect.x = dest_layer.buf_area.x1;
    rect.y = dest_layer.buf_area.y1;
    rect.w = ltd_area_get_width(&dest_layer.buf_area);
    rect.h = ltd_area_get_height(&dest_layer.buf_area);

    if(texture == NULL) {
        texture = SDL_CreateTexture(ltd_sdl_window_get_renderer(disp), SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, rect.w, rect.h);
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        SDL_UpdateTexture(texture, NULL, sdl_render_buf, rect.w * 4);
    }
    else {
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    }

    ltd_draw_dsc_base_t * base_dsc = task->draw_dsc;

    data->draw_dsc = malloc(base_dsc->dsc_size);
    memcpy((void *)data->draw_dsc, base_dsc, base_dsc->dsc_size);
    data->w = ltd_area_get_width(&task->area);
    data->h = ltd_area_get_height(&task->area);
    data->texture = texture;

    return true;
}

static void blend_texture_layer(ltd_draw_sdl_unit_t * u)
{
    ltd_display_t * disp = ltd_refresh_get_display();
    SDL_Renderer * renderer = ltd_sdl_window_get_renderer(disp);

    SDL_Rect clip_rect;
    clip_rect.x = u->base_unit.clip_area->x1;
    clip_rect.y = u->base_unit.clip_area->y1;
    clip_rect.w = ltd_area_get_width(u->base_unit.clip_area);
    clip_rect.h = ltd_area_get_height(u->base_unit.clip_area);

    ltd_draw_task_t * t = u->task_act;
    SDL_Rect rect;
    rect.x = t->area.x1;
    rect.y = t->area.y1;
    rect.w = ltd_area_get_width(&t->area);
    rect.h = ltd_area_get_height(&t->area);

    ltd_draw_image_dsc_t * draw_dsc = t->draw_dsc;
    ltd_layer_t * src_layer = (ltd_layer_t *)draw_dsc->src;
    SDL_Texture * src_texture = layer_get_texture(src_layer);

    SDL_SetTextureAlphaMod(src_texture, draw_dsc->opa);
    SDL_SetTextureBlendMode(src_texture, SDL_BLENDMODE_BLEND);
    SDL_SetRenderTarget(renderer, layer_get_texture(u->base_unit.target_layer));
    SDL_RenderSetClipRect(renderer, &clip_rect);
    SDL_RenderCopy(renderer, src_texture, NULL, &rect);
    SDL_DestroyTexture(src_texture);
    SDL_RenderSetClipRect(renderer, NULL);
}

static void draw_from_cached_texture(ltd_draw_sdl_unit_t * u)
{
    ltd_draw_task_t * t = u->task_act;

    cache_data_t data_to_find;
    data_to_find.draw_dsc = (ltd_draw_dsc_base_t *)t->draw_dsc;

    data_to_find.w = ltd_area_get_width(&t->area);
    data_to_find.h = ltd_area_get_height(&t->area);
    data_to_find.texture = NULL;

    /*user_data stores the renderer to differentiate it from SW rendered tasks.
     *However the cached texture is independent from the renderer so use NULL user_data*/
    void * user_data_saved = data_to_find.draw_dsc->user_data;
    data_to_find.draw_dsc->user_data = NULL;

    ltd_cache_entry_t * entry_cached = ltd_cache_acquire_or_create(u->texture_cache, &data_to_find, u);
    if(!entry_cached) {
        return;
    }

    data_to_find.draw_dsc->user_data = user_data_saved;

    cache_data_t * data_cached = ltd_cache_entry_get_data(entry_cached);
    SDL_Texture * texture = data_cached->texture;
    ltd_display_t * disp = ltd_refresh_get_display();
    SDL_Renderer * renderer = ltd_sdl_window_get_renderer(disp);

    ltd_layer_t * dest_layer = u->base_unit.target_layer;
    SDL_Rect clip_rect;
    clip_rect.x = u->base_unit.clip_area->x1 - dest_layer->buf_area.x1;
    clip_rect.y = u->base_unit.clip_area->y1 - dest_layer->buf_area.y1;
    clip_rect.w = ltd_area_get_width(u->base_unit.clip_area);
    clip_rect.h = ltd_area_get_height(u->base_unit.clip_area);

    SDL_Rect rect;

    SDL_SetRenderTarget(renderer, layer_get_texture(dest_layer));

    if(t->type == LTD_DRAW_TASK_TYPE_IMAGE) {
        ltd_draw_image_dsc_t * draw_dsc = t->draw_dsc;
        ltd_area_t image_area;
        image_area.x1 = 0;
        image_area.y1 = 0;
        image_area.x2 = draw_dsc->header.w - 1;
        image_area.y2 = draw_dsc->header.h - 1;

        ltd_area_move(&image_area, t->area.x1 - dest_layer->buf_area.x1, t->area.y1 - dest_layer->buf_area.y1);
        rect.x = image_area.x1;
        rect.y = image_area.y1;
        rect.w = ltd_area_get_width(&image_area);
        rect.h = ltd_area_get_height(&image_area);

        SDL_RenderSetClipRect(renderer, &clip_rect);
        SDL_RenderCopy(renderer, texture, NULL, &rect);
    }
    else {
        rect.x = t->area.x1 - dest_layer->buf_area.x1;
        rect.y = t->area.y1 - dest_layer->buf_area.y1;
        rect.w = ltd_area_get_width(&t->area);
        rect.h = ltd_area_get_height(&t->area);

        SDL_RenderSetClipRect(renderer, &clip_rect);
        SDL_RenderCopy(renderer, texture, NULL, &rect);
    }

    SDL_RenderSetClipRect(renderer, NULL);

    ltd_cache_release(u->texture_cache, entry_cached, u);
}

static void execute_drawing(ltd_draw_sdl_unit_t * u)
{
    ltd_draw_task_t * t = u->task_act;

    if(t->type == LTD_DRAW_TASK_TYPE_BOX_SHADOW) return;
    if(t->type == LTD_DRAW_TASK_TYPE_LINE) return;
    if(t->type == LTD_DRAW_TASK_TYPE_TRIANGLE) return;

    if(t->type == LTD_DRAW_TASK_TYPE_LAYER) {
        blend_texture_layer(u);
    }
    else {
        draw_from_cached_texture(u);
    }
}

static SDL_Texture * layer_get_texture(ltd_layer_t * layer)
{
    return layer->user_data;
}

#endif /*CONFIG_USE_SDL_DRAW*/
