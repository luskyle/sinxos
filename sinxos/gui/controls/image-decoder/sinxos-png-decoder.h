#pragma once

#include "sinxos/gui/sinxos-gui.h"


#ifdef CONFIG_USE_LIBPNG

void sinxos_libpng_init(void);

void sinxos_libpng_deinit(void);

#endif /*CONFIG_USE_LIBPNG*/


#ifdef CONFIG_USE_LODEPNG

void sinxos_lodepng_init(void);

void sinxos_lodepng_deinit(void);

#endif /*CONFIG_USE_LODEPNG*/