#pragma once

#include "sinxos/gui/ltd-gui.h"


#ifdef CONFIG_USE_LIBPNG

void ltd_libpng_init(void);

void ltd_libpng_deinit(void);

#endif /*CONFIG_USE_LIBPNG*/


#ifdef CONFIG_USE_LODEPNG

void ltd_lodepng_init(void);

void ltd_lodepng_deinit(void);

#endif /*CONFIG_USE_LODEPNG*/