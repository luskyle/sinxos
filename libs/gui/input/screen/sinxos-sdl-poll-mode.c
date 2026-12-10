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

#include "sinxos/gui/input/screen/sinxos-sdl-screen.h"

#ifdef CONFIG_USE_SDL

#ifdef CONFIG_POLL_MODE

#include "sinxos/stdbool.h"
#include "sinxos/string.h"
#include "sinxos/gui/core/sinxos-gui-refresh.h"
#include "sinxos/gui/sinxos-gui-global.h"
#include "sinxos/gui/core/sinxos-display-private.h"
#include "sinxos/gui/styles/sinxos-theme.h"

#define SDL_MAIN_HANDLED /*To fix SDL's "undefined reference to WinMain" issue*/
#include <SDL2/SDL.h>

#ifdef CONFIG_USE_SDL_DRAW
    #include <SDL2/SDL_image.h>
#endif

typedef struct {
    SDL_Window * window;
    SDL_Renderer * renderer;
    SDL_Texture * texture;
    uint8_t * fb1;
    uint8_t * fb2;
    uint8_t * fb_act;
    uint8_t zoom;
    uint8_t ignore_size_chg;
} lv_sdl_window_t;

/**********************
 *  STATIC PROTOTYPES
 **********************/
static void flush_cb(sinxos_display_t * disp, const sinxos_area_t * area, uint8_t * color_p);
static void window_create(sinxos_display_t * disp);
static void window_update(sinxos_display_t * disp);
static void texture_resize(sinxos_display_t * disp);
static void sdl_event_handler(sinxos_timer_t * t);
static void release_disp_cb(sinxos_event_t * e);

/***********************
 *   GLOBAL PROTOTYPES
 ***********************/
sinxos_display_t * sinxos_sdl_get_display_from_winid(uint32_t win_id);
void _sinxos_sdl_mouse_handler(SDL_Event * event);
void _sinxos_sdl_mousewheel_handler(SDL_Event * event);
void _sinxos_sdl_keyboard_handler(SDL_Event * event);
static void res_chg_event_cb(sinxos_event_t * e);

static bool inited = false;
static sinxos_timer_t * event_handler_timer;

#define sinxos_gui_deinit_in_progress  SINXOS_GLOBAL_DEFAULT()->deinit_in_progress


sinxos_display_t* sinxos_sdl_screen_create(int32_t hor_res, int32_t ver_res)
{
    if(!inited) {
        SDL_Init(SDL_INIT_VIDEO);
        SDL_StartTextInput();
        event_handler_timer = sinxos_timer_create(sdl_event_handler, 5, NULL);
        lv_tick_set_cb(SDL_GetTicks);

#ifdef CONFIG_USE_SDL_DRAW
        if(!(IMG_Init(IMG_INIT_PNG) & IMG_INIT_PNG)) {
            fprintf(stderr, "could not initialize sdl2_image: %s\n", IMG_GetError());
            return NULL;
        }
#endif

        inited = true;
    }

    lv_sdl_window_t * dsc = calloc(1, sizeof(lv_sdl_window_t));
    assert(dsc);
    if(dsc == NULL) return NULL;

    sinxos_display_t * disp = sinxos_display_create(hor_res, ver_res);
    if(disp == NULL) {
        free(dsc);
        return NULL;
    }
    sinxos_display_add_event_cb(disp, release_disp_cb, GUI_EVENT_DELETE, disp);
    sinxos_display_set_driver_data(disp, dsc);
    window_create(disp);

    sinxos_display_set_flush_cb(disp, flush_cb);
    if(CONFIG_SDL_RENDER_MODE == SINXOS_DISPLAY_RENDER_MODE_PARTIAL) {
        uint8_t * buf1 = malloc(32 * 1024);
        uint8_t * buf2 = NULL;
#if CONFIG_SDL_BUF_COUNT == 2
        buf2 = malloc(32 * 1024);
#endif
        sinxos_display_set_buffers(disp, buf1, buf2,
                               32 * 1024, SINXOS_DISPLAY_RENDER_MODE_PARTIAL);
    }
    /*SINXOS_DISPLAY_RENDER_MODE_DIRECT or FULL */
    else {
        uint32_t stride = sinxos_draw_buf_width_to_stride(sinxos_display_get_horizontal_resolution(disp),
                                                    sinxos_display_get_color_format(disp));
        sinxos_display_set_buffers(disp, dsc->fb1, dsc->fb2, stride * sinxos_display_get_vertical_resolution(disp),
                            CONFIG_SDL_RENDER_MODE);
    }
    sinxos_display_add_event_cb(disp, res_chg_event_cb, GUI_EVENT_RESOLUTION_CHANGED, NULL);

    return disp;
}

void sinxos_sdl_screen_set_theme(sinxos_display_t* disp, int theme)
{
    disp->theme = sinxos_theme_default_init(disp, sinxos_palette_main(SINXOS_PALETTE_BLUE), sinxos_palette_main(SINXOS_PALETTE_RED), theme, CONFIG_FONT_DEFAULT);
}

void sinxos_sdl_screen_set_size(sinxos_display_t* disp, int w, int h)
{
    lv_sdl_window_t * dsc = sinxos_display_get_driver_data(disp);
    SDL_SetWindowSize(dsc->window, w, h);
}

void sinxos_sdl_screen_set_zoom(sinxos_display_t * disp, uint8_t zoom)
{
    lv_sdl_window_t * dsc = sinxos_display_get_driver_data(disp);
    dsc->zoom = zoom;
    sinxos_display_send_event(disp, GUI_EVENT_RESOLUTION_CHANGED, NULL);
    sinxos_refr_now(disp);
}

uint8_t sinxos_sdl_screen_get_zoom(sinxos_display_t * disp)
{
    lv_sdl_window_t * dsc = sinxos_display_get_driver_data(disp);
    return dsc->zoom;
}

sinxos_display_t * sinxos_sdl_get_display_from_winid(uint32_t win_id)
{
    sinxos_display_t * disp = sinxos_display_get_next(NULL);
    if(win_id == UINT32_MAX) return disp;

    while(disp) {
        lv_sdl_window_t * dsc = sinxos_display_get_driver_data(disp);
        if(SDL_GetWindowID(dsc->window) == win_id) {
            return disp;
        }
        disp = sinxos_display_get_next(disp);
    }
    return NULL;
}

void sinxos_sdl_screen_set_title(sinxos_display_t * disp, const char * title)
{
    lv_sdl_window_t * dsc = sinxos_display_get_driver_data(disp);
    SDL_SetWindowTitle(dsc->window, title);
}

void * sinxos_sdl_screen_get_renderer(sinxos_display_t * disp)
{
    lv_sdl_window_t * dsc = sinxos_display_get_driver_data(disp);
    return dsc->renderer;
}

void* sinxos_sdl_screen_get_surface(sinxos_display_t* disp)
{
    lv_sdl_window_t * dsc = sinxos_display_get_driver_data(disp);
    return SDL_GetWindowSurface(dsc->window);
}

#define EVENTDD (SDL_USEREVENT + 1)

void sinxos_sdl_window_push_event(sinxos_display_t* disp)
{
    SDL_Event event;
    event.type = EVENTDD;
    SDL_PushEvent(&event);
    // SDL_Delay(40);
}

void sinxos_sdl_quit()
{
    if(inited) {
        SDL_Quit();
        sinxos_timer_delete(event_handler_timer);
        event_handler_timer = NULL;
        inited = false;
    }
}

static void flush_cb(sinxos_display_t * disp, const sinxos_area_t * area, uint8_t * px_map)
{
    lv_sdl_window_t * dsc = sinxos_display_get_driver_data(disp);
    if(CONFIG_SDL_RENDER_MODE == SINXOS_DISPLAY_RENDER_MODE_PARTIAL) {
        int32_t y;
        uint8_t * fb_tmp = dsc->fb_act;
        uint32_t px_size = sinxos_color_format_get_size(sinxos_display_get_color_format(disp));
        uint32_t px_map_stride = sinxos_area_get_width(area) * px_size;
        int32_t fb_stride = sinxos_display_get_horizontal_resolution(disp) * px_size;
        fb_tmp += area->y1 * fb_stride;
        fb_tmp += area->x1 * px_size;
        for(y = area->y1; y <= area->y2; y++) {
            memcpy(fb_tmp, px_map, px_map_stride);
            px_map += px_map_stride;
            fb_tmp += fb_stride;
        }
    }

    /* TYPICALLY YOU DO NOT NEED THIS
     * If it was the last part to refresh update the texture of the window.*/
    if(sinxos_display_flush_is_last(disp)) {
        if(CONFIG_SDL_RENDER_MODE != SINXOS_DISPLAY_RENDER_MODE_PARTIAL) {
            dsc->fb_act = px_map;
        }
        window_update(disp);
    }

    /*IMPORTANT! It must be called to tell the system the flush is ready*/
    sinxos_display_flush_ready(disp);
}

/**
 * SDL main thread. All SDL related task have to be handled here!
 * It initializes SDL, handles drawing and the mouse.
 */
static void sdl_event_handler(sinxos_timer_t * t)
{
    /*Refresh handling*/
    SDL_Event event;

    while(SDL_PollEvent(&event)) {
        _sinxos_sdl_mouse_handler(&event);
        _sinxos_sdl_mousewheel_handler(&event);
        _sinxos_sdl_keyboard_handler(&event);

        sinxos_display_t * disp = sinxos_sdl_get_display_from_winid(event.window.windowID);
        if(disp!= NULL)
        {
            lv_sdl_window_t * dsc = sinxos_display_get_driver_data(disp);
            SDL_UpdateWindowSurface(dsc->window);
        }

        if(event.type == EVENTDD)
        {
            window_update(disp);
        }

        if(event.type == SDL_WINDOWEVENT) {
            switch(event.window.event) {
                case SDL_WINDOWEVENT_EXPOSED:
                    window_update(disp);
                    break;
                case SDL_WINDOWEVENT_CLOSE:
                    sinxos_display_delete(disp);
                    break;
                default:
                    break;
            }
        }
        if(event.type == SDL_QUIT) {
            SDL_Quit();
            sinxos_gui_deinit();
            inited = false;
#if CONFIG_SDL_DIRECT_EXIT
            exit(0);
#endif
        }
    }
}

static void window_create(sinxos_display_t * disp)
{
    lv_sdl_window_t * dsc = sinxos_display_get_driver_data(disp);
    dsc->zoom = 1;

    int flag = SDL_WINDOW_SHOWN | SDL_WINDOW_ALWAYS_ON_TOP;
#if CONFIG_SDL_FULLSCREEN
    flag |= SDL_WINDOW_FULLSCREEN;
#endif

    int32_t hor_res = sinxos_display_get_horizontal_resolution(disp);
    int32_t ver_res = sinxos_display_get_vertical_resolution(disp);
    dsc->window = SDL_CreateWindow("Simulator",
                                SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                hor_res * dsc->zoom, ver_res * dsc->zoom, flag);

    dsc->renderer = SDL_CreateRenderer(dsc->window, -1, SDL_RENDERER_SOFTWARE);
    texture_resize(disp);

    uint32_t px_size = sinxos_color_format_get_size(sinxos_display_get_color_format(disp));
    memset(dsc->fb1, 0xff, hor_res * ver_res * px_size);
#if CONFIG_SDL_BUF_COUNT == 2
    memset(dsc->fb2, 0xff, hor_res * ver_res * px_size);
#endif
    /*Some platforms (e.g. Emscripten) seem to require setting the size again */
    SDL_SetWindowSize(dsc->window, hor_res * dsc->zoom, ver_res * dsc->zoom);
    texture_resize(disp);
}

void sinxos_sdl_screen_show(sinxos_display_t * disp)
{
    lv_sdl_window_t * dsc = sinxos_display_get_driver_data(disp);
    SDL_ShowWindow(dsc->window);
}

static void window_update(sinxos_display_t * disp)
{
#ifdef CONFIG_USE_SW
    lv_sdl_window_t * dsc = sinxos_display_get_driver_data(disp);

    int32_t hor_res = sinxos_display_get_horizontal_resolution(disp);
    uint32_t stride = sinxos_draw_buf_width_to_stride(hor_res, sinxos_display_get_color_format(disp));
    SDL_UpdateTexture(dsc->texture, NULL, dsc->fb_act, stride);

    SDL_RenderClear(dsc->renderer);

    /*Update the renderer with the texture containing the rendered image*/
    SDL_RenderCopy(dsc->renderer, dsc->texture, NULL, NULL);
    SDL_RenderPresent(dsc->renderer);
#endif
}

static void texture_resize(sinxos_display_t * disp)
{
    int32_t hor_res = sinxos_display_get_horizontal_resolution(disp);
    int32_t ver_res = sinxos_display_get_vertical_resolution(disp);
    uint32_t stride = sinxos_draw_buf_width_to_stride(hor_res, sinxos_display_get_color_format(disp));
    lv_sdl_window_t * dsc = sinxos_display_get_driver_data(disp);

    dsc->fb1 = realloc(dsc->fb1, stride * ver_res);
    memset(dsc->fb1, 0x00, stride * ver_res);

    if(CONFIG_SDL_RENDER_MODE == SINXOS_DISPLAY_RENDER_MODE_PARTIAL) {
        dsc->fb_act = dsc->fb1;
    }
    else {
#if CONFIG_SDL_BUF_COUNT == 2
        dsc->fb2 = realloc(dsc->fb2, stride * ver_res);
        memset(dsc->fb2, 0x00, stride * ver_res);
#endif
        sinxos_display_set_buffers(disp, dsc->fb1, dsc->fb2, stride * ver_res, CONFIG_SDL_RENDER_MODE);
    }
    if(dsc->texture) SDL_DestroyTexture(dsc->texture);

#if CONFIG_COLOR_DEPTH_32
    SDL_PixelFormatEnum px_format = SDL_PIXELFORMAT_RGB888; /*same as SDL_PIXELFORMAT_RGB888, but it's not supported in older versions*/
#elif defined (CONFIG_COLOR_DEPTH_24)
    SDL_PixelFormatEnum px_format = SDL_PIXELFORMAT_BGR24;
#elif defined (CONFIG_COLOR_DEPTH_16)
    SDL_PixelFormatEnum px_format = SDL_PIXELFORMAT_RGB565;
#elif CONFIG_COLOR_DEPTH_8
    SDL_PixelFormatEnum px_format = SDL_PIXELFORMAT_A8;
#else
#error("Unsupported color format")
#endif
    //    px_format = SDL_PIXELFORMAT_BGR24;

    dsc->texture = SDL_CreateTexture(dsc->renderer, px_format,
                                     SDL_TEXTUREACCESS_STATIC, hor_res, ver_res);
    SDL_SetTextureBlendMode(dsc->texture, SDL_BLENDMODE_BLEND);
}

static void res_chg_event_cb(sinxos_event_t * e)
{
    sinxos_display_t * disp = sinxos_event_get_current_target(e);

    int32_t hor_res = sinxos_display_get_horizontal_resolution(disp);
    int32_t ver_res = sinxos_display_get_vertical_resolution(disp);
    lv_sdl_window_t * dsc = sinxos_display_get_driver_data(disp);
    if(dsc->ignore_size_chg == false) {
        SDL_SetWindowSize(dsc->window, hor_res * dsc->zoom, ver_res * dsc->zoom);
    }

    texture_resize(disp);
}

static void release_disp_cb(sinxos_event_t * e)
{
    if(sinxos_gui_deinit_in_progress) {
        sinxos_sdl_quit();
    }

    sinxos_display_t * disp = (sinxos_display_t *) sinxos_event_get_user_data(e);

    lv_sdl_window_t * dsc = sinxos_display_get_driver_data(disp);
    SDL_DestroyTexture(dsc->texture);
    SDL_DestroyRenderer(dsc->renderer);
    SDL_DestroyWindow(dsc->window);
    if(dsc->fb1) free(dsc->fb1);
    if(dsc->fb2) free(dsc->fb2);
    free(dsc);
    sinxos_display_set_driver_data(disp, NULL);
}

#endif /*CONFIG_POLL_MODE*/

#endif /*CONFIG_USE_SDL*/
