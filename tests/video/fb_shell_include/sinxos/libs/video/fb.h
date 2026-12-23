#pragma once
#include <stddef.h>
#include <stdint.h>
#define FBIOGET_VIDEOINFO 0x2801
#define FBIOGET_PLANEINFO 0x2802
#define FBIOGET_VSCREENINFO 0x2803
#define FBIOSET_BLANK 0x280e
#define FB_BLANK_UNBLANK 0
#define FB_BLANK_POWERDOWN 4
struct fb_videoinfo_s { uint8_t fmt; uint16_t xres; uint16_t yres; uint8_t nplanes; };
struct fb_planeinfo_s { void *fbmem; size_t fblen; uint16_t stride; uint8_t display; uint8_t bpp; };
struct fb_bitfield { uint32_t offset; uint32_t length; uint32_t msb_right; };
struct fb_var_screeninfo
{
  uint32_t xres; uint32_t yres; uint32_t xres_virtual; uint32_t yres_virtual;
  uint32_t xoffset; uint32_t yoffset; uint32_t bits_per_pixel; uint32_t grayscale;
  struct fb_bitfield red; struct fb_bitfield green; struct fb_bitfield blue;
  struct fb_bitfield transp; uint32_t nonstd; uint32_t activate;
  uint32_t height; uint32_t width; uint32_t accel_flags; uint32_t pixclock;
  uint32_t left_margin; uint32_t right_margin; uint32_t upper_margin;
  uint32_t lower_margin; uint32_t hsync_len; uint32_t vsync_len;
  uint32_t sync; uint32_t vmode; uint32_t rotate; uint32_t colorspace;
  uint32_t reserved[4];
};
