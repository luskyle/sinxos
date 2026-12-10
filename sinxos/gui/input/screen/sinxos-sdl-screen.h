#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "sinxos/gui/sinxos-gui.h"


#ifdef CONFIG_USE_SDL

#include "sinxos/gui/core/sinxos-display.h"
#include "sinxos/gui/input/sinxos-indev.h"


sinxos_display_t * sinxos_sdl_screen_create(int32_t hor_res, int32_t ver_res);

/*0: Light mode; 1: Dark mode*/
void sinxos_sdl_screen_set_theme(sinxos_display_t* disp, int theme);

void sinxos_sdl_screen_show(sinxos_display_t * disp);

void sinxos_sdl_screen_set_size(sinxos_display_t* disp, int w, int h);

void sinxos_sdl_screen_set_zoom(sinxos_display_t * disp, uint8_t zoom);

uint8_t sinxos_sdl_screen_get_zoom(sinxos_display_t * disp);

void sinxos_sdl_screen_set_title(sinxos_display_t * disp, const char * title);

void * sinxos_sdl_screen_get_renderer(sinxos_display_t * disp);

void* sinxos_sdl_screen_get_surface(sinxos_display_t * disp);


sinxos_display_t * sinxos_sdl_get_display_from_winid(uint32_t win_id);


#endif

#ifdef __cplusplus
} /* extern "C" */
#endif
