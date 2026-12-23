#pragma once
#include <stddef.h>
#include <stdint.h>
#define FBIOGET_VIDEOINFO 0x2801
#define FBIOGET_PLANEINFO 0x2802
#define FBIOSET_BLANK 0x280e
#define FB_BLANK_UNBLANK 0
#define FB_BLANK_POWERDOWN 4
struct fb_videoinfo_s { uint8_t fmt; uint16_t xres; uint16_t yres; uint8_t nplanes; };
struct fb_planeinfo_s { void *fbmem; size_t fblen; uint16_t stride; uint8_t display; uint8_t bpp; };
