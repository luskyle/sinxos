#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "sinxos/gui/ltd-gui.h"


#ifdef CONFIG_USE_SDL

#include "sinxos/gui/core/ltd-display.h"
#include "sinxos/gui/input/ltd-indev.h"


ltd_display_t * ltd_sdl_screen_create(int32_t hor_res, int32_t ver_res);

/*0: Light mode; 1: Dark mode*/
void ltd_sdl_screen_set_theme(ltd_display_t* disp, int theme);

void ltd_sdl_screen_show(ltd_display_t * disp);

void ltd_sdl_screen_set_size(ltd_display_t* disp, int w, int h);

void ltd_sdl_screen_set_zoom(ltd_display_t * disp, uint8_t zoom);

uint8_t ltd_sdl_screen_get_zoom(ltd_display_t * disp);

void ltd_sdl_screen_set_title(ltd_display_t * disp, const char * title);

void * ltd_sdl_screen_get_renderer(ltd_display_t * disp);

void* ltd_sdl_screen_get_surface(ltd_display_t * disp);


ltd_display_t * ltd_sdl_get_display_from_winid(uint32_t win_id);


#endif

#ifdef __cplusplus
} /* extern "C" */
#endif
