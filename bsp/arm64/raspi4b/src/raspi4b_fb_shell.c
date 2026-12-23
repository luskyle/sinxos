/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_fb_shell.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"
#include "sinxos/libs/video/fb.h"

#include "raspi4b_fb_shell.h"

#define FB_SHELL_CHUNK 1024u

static struct file g_file;
static struct fb_videoinfo_s g_video;
static struct fb_planeinfo_s g_plane;
static struct fb_var_screeninfo g_var;
static int g_last_error;
static bool g_opened;

static bool valid_colour_format(void)
{
  return g_var.bits_per_pixel == 32u &&
         g_var.red.length == 8u && g_var.green.length == 8u &&
         g_var.blue.length == 8u && g_var.red.msb_right == 0u &&
         g_var.green.msb_right == 0u && g_var.blue.msb_right == 0u &&
         (g_var.transp.length == 0u || g_var.transp.length == 8u) &&
         g_var.transp.msb_right == 0u && g_var.red.offset <= 24u &&
         g_var.green.offset <= 24u && g_var.blue.offset <= 24u &&
         (g_var.transp.length == 0u || g_var.transp.offset <= 24u);
}

static int parse_u32(const char *text, uint32_t *value)
{
  uint32_t result = 0u;

  if (text == NULL || *text == '\0' || value == NULL)
    {
      return -EINVAL;
    }
  for (const char *p = text; *p != '\0'; p++)
    {
      uint32_t digit;
      if (*p < '0' || *p > '9')
        {
          return -EINVAL;
        }
      digit = (uint32_t)(*p - '0');
      if (result > (UINT32_MAX - digit) / 10u)
        {
          return -ERANGE;
        }
      result = result * 10u + digit;
    }
  *value = result;
  return 0;
}

static int parse_hex(const char *text, uint32_t *value)
{
  uint32_t result = 0u;

  if (text == NULL || *text == '\0' || value == NULL)
    {
      return -EINVAL;
    }
  for (const char *p = text; *p != '\0'; p++)
    {
      uint32_t digit;
      if (*p >= '0' && *p <= '9')
        {
          digit = (uint32_t)(*p - '0');
        }
      else if (*p >= 'a' && *p <= 'f')
        {
          digit = (uint32_t)(*p - 'a' + 10);
        }
      else if (*p >= 'A' && *p <= 'F')
        {
          digit = (uint32_t)(*p - 'A' + 10);
        }
      else
        {
          return -EINVAL;
        }
      if (result > (UINT32_MAX - digit) / 16u)
        {
          return -ERANGE;
        }
      result = result * 16u + digit;
    }
  *value = result;
  return 0;
}

static int reply(const struct sinxos_shell_io_s *io, const char *action,
                 int ret)
{
  char text[128];
  const char *label = action != NULL && strlen(action) <= 24u ? action :
                      "invalid";
  int length = snprintf(text, sizeof(text), "FB %s error=%d\n",
                        label, ret);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
    }
  return ret > 0 ? -EIO : ret;
}

static int read_geometry(void)
{
  int ret = file_ioctl(&g_file, FBIOGET_VIDEOINFO,
                       (unsigned long)(uintptr_t)&g_video);
  if (ret == 0)
    {
      ret = file_ioctl(&g_file, FBIOGET_PLANEINFO,
                       (unsigned long)(uintptr_t)&g_plane);
    }
  if (ret == 0)
    {
      ret = file_ioctl(&g_file, FBIOGET_VSCREENINFO,
                       (unsigned long)(uintptr_t)&g_var);
    }
  if (ret < 0)
    {
      g_last_error = ret;
    }
  return ret;
}

static int status_command(const struct sinxos_shell_io_s *io)
{
  char text[224];
  int ret;
  int length;

  if (g_opened)
    {
      ret = read_geometry();
      if (ret < 0)
        {
          return reply(io, "status", ret);
        }
    }
  length = snprintf(text, sizeof(text),
                    "FB open=%u width=%u height=%u bpp=%u stride=%u "
                    "bytes=%lu last_error=%d error=0\n",
                    g_opened ? 1u : 0u, (unsigned int)g_video.xres,
                    (unsigned int)g_video.yres, (unsigned int)g_plane.bpp,
                    (unsigned int)g_plane.stride,
                    (unsigned long)g_plane.fblen, g_last_error);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
      return 0;
    }
  return -EOVERFLOW;
}

static int open_command(const struct sinxos_shell_io_s *io)
{
  int ret;

  if (g_opened)
    {
      return reply(io, "open", -EBUSY);
    }
  memset(&g_file, 0, sizeof(g_file));
  ret = file_open(&g_file, "/dev/fb0", O_RDWR);
  if (ret < 0)
    {
      g_last_error = ret;
      return reply(io, "open", ret);
    }
  if (read_geometry() < 0)
    {
      (void)file_close(&g_file);
      return reply(io, "open", g_last_error);
    }
  g_opened = true;
  g_last_error = 0;
  return reply(io, "open", 0);
}

static int fill_command(const struct sinxos_shell_io_s *io, int argc,
                        char *argv[])
{
  uint32_t color;
  uint8_t bytes[FB_SHELL_CHUNK];
  uint32_t total;
  int ret;

  if (argc != 3 || !g_opened)
    {
      return reply(io, "fill", !g_opened ? -EBUSY : -EINVAL);
    }
  ret = parse_hex(argv[2], &color);
  if (ret < 0)
    {
      return reply(io, "fill", ret);
    }
  if (g_plane.fblen > (size_t)UINT32_MAX)
    {
      return reply(io, "fill", -EOVERFLOW);
    }
  for (unsigned int i = 0u; i < sizeof(bytes); i += 4u)
    {
      bytes[i] = (uint8_t)color;
      bytes[i + 1u] = (uint8_t)(color >> 8);
      bytes[i + 2u] = (uint8_t)(color >> 16);
      bytes[i + 3u] = (uint8_t)(color >> 24);
    }
  total = (uint32_t)g_plane.fblen;
  for (uint32_t done = 0u; done < total; )
    {
      uint32_t chunk = total - done;
      if (chunk > sizeof(bytes))
        {
          chunk = sizeof(bytes);
        }
      ret = file_write(&g_file, bytes, chunk);
      if (ret < 0 || ret != (int)chunk)
        {
          g_last_error = ret < 0 ? ret : -EIO;
          return reply(io, "fill", g_last_error);
        }
      done += chunk;
    }
  g_last_error = 0;
  return reply(io, "fill", 0);
}

static int parse_component(const char **cursor, bool final, uint32_t *value)
{
  const char *text = *cursor;
  uint32_t result = 0u;
  unsigned int digits = 0u;

  while (*text >= '0' && *text <= '9')
    {
      uint32_t digit = (uint32_t)(*text - '0');
      if (digits++ >= 3u)
        {
          return -ERANGE;
        }
      result = result * 10u + digit;
      text++;
    }
  if (digits == 0u || result > 255u ||
      (final ? *text != '\0' : *text != ','))
    {
      return result > 255u ? -ERANGE : -EINVAL;
    }
  *cursor = final ? text : text + 1;
  *value = result;
  return 0;
}

static int colour_command(const struct sinxos_shell_io_s *io, int argc,
                          char *argv[])
{
  uint32_t components[4] = {0u, 0u, 0u, 255u};
  uint32_t colour = 0u;
  const char *cursor;
  bool has_alpha;
  int ret;

  if (argc != 3 || !g_opened)
    {
      return reply(io, "color", !g_opened ? -EBUSY : -EINVAL);
    }
  if (!valid_colour_format())
    {
      return reply(io, "color", -ENOTSUP);
    }
  cursor = argv[2];
  has_alpha = g_var.transp.length == 8u;
  for (unsigned int i = 0u; i < (has_alpha ? 4u : 3u); i++)
    {
      ret = parse_component(&cursor,
                            i == (has_alpha ? 3u : 2u),
                            &components[i]);
      if (ret < 0)
        {
          return reply(io, "color", ret);
        }
    }

  colour = (components[0] << g_var.red.offset) |
           (components[1] << g_var.green.offset) |
           (components[2] << g_var.blue.offset);
  if (g_var.transp.length == 8u)
    {
      colour |= components[3] << g_var.transp.offset;
    }
  {
    char text[32];
    int length = snprintf(text, sizeof(text), "%08lx",
                          (unsigned long)colour);
    if (length > 0 && (size_t)length < sizeof(text))
      {
        char *fill_argv[3] = {"fb", "fill", text};
        return fill_command(io, 3, fill_argv);
      }
  }
  return reply(io, "color", -EOVERFLOW);
}

static int blank_command(const struct sinxos_shell_io_s *io, int argc,
                         char *argv[])
{
  uint32_t mode;
  int ret;

  if (argc != 3 || !g_opened)
    {
      return reply(io, "blank", !g_opened ? -EBUSY : -EINVAL);
    }
  ret = parse_u32(argv[2], &mode);
  if (ret < 0 || mode > FB_BLANK_POWERDOWN)
    {
      return reply(io, "blank", ret < 0 ? ret : -EINVAL);
    }
  ret = file_ioctl(&g_file, FBIOSET_BLANK, mode);
  g_last_error = ret < 0 ? ret : 0;
  return reply(io, "blank", ret);
}

static int close_command(const struct sinxos_shell_io_s *io)
{
  int ret;

  if (!g_opened)
    {
      return reply(io, "close", -ENODEV);
    }
  ret = file_close(&g_file);
  if (ret == 0)
    {
      g_opened = false;
      g_last_error = 0;
    }
  else
    {
      g_last_error = ret;
    }
  return reply(io, "close", ret);
}

static int command(const struct sinxos_shell_io_s *io, int argc, char *argv[])
{
  if (io == NULL || io->write == NULL || argv == NULL || argc < 2)
    {
      return -EINVAL;
    }
  if (argc == 2 && strcmp(argv[1], "status") == 0)
    {
      return status_command(io);
    }
  if (argc == 2 && strcmp(argv[1], "open") == 0)
    {
      return open_command(io);
    }
  if (strcmp(argv[1], "fill") == 0)
    {
      return fill_command(io, argc, argv);
    }
  if (strcmp(argv[1], "color") == 0)
    {
      return colour_command(io, argc, argv);
    }
  if (strcmp(argv[1], "blank") == 0)
    {
      return blank_command(io, argc, argv);
    }
  if (argc == 2 && strcmp(argv[1], "close") == 0)
    {
      return close_command(io);
    }
  return reply(io, "usage", -EINVAL);
}

const struct sinxos_shell_command_s g_raspi4b_fb_command =
{
  "fb",
  "Inspect and fill an explicit Raspberry Pi 4B framebuffer",
  "fb status|open|fill RGB32HEX|color R,G,B[,A]|blank mode|close",
  "open selects /dev/fb0 and reads geometry without changing display state. "
  "fill writes one native RGB32 value across the complete framebuffer in "
  "bounded 1024-byte chunks; each write flushes the exact dirty span. color "
  "converts eight-bit components through the bit fields reported by "
  "FBIOGET_VSCREENINFO and requires explicit alpha when that field exists. "
  "blank "
  "uses the explicit FBIOSET_BLANK path when implemented. No boot access, "
  "mode change, pan, vsync or colour conversion is performed.",
  command
};
