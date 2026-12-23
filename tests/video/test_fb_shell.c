#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "sinxos/errno.h"
#include "sinxos/fs/fs.h"
#include "sinxos/fcntl.h"
#include "sinxos/libs/shell.h"
#include "sinxos/libs/video/fb.h"
#include "raspi4b_fb_shell.h"

#if ENOTSUP != 138
#  error "expected SinxOS ENOTSUP"
#endif

static char g_output[512];
static size_t g_output_length;
static unsigned int g_opens, g_closes, g_writes, g_ioctls;
static int g_ioctl_error;
static uint32_t g_first_word, g_last_word;
static size_t g_fblen = 2048u;
static unsigned int g_blank_calls;
static struct fb_var_screeninfo g_module_var;

int file_open(struct file *file, const char *path, int flags, ...)
{
  assert(file && !strcmp(path, "/dev/fb0") && flags == O_RDWR);
  g_opens++; file->opened = true; return 0;
}
int file_close(struct file *file) { assert(file && file->opened); g_closes++; file->opened = false; return 0; }
int file_ioctl(struct file *file, int cmd, ...)
{
  va_list args; void *arg;
  assert(file && file->opened); g_ioctls++;
  va_start(args, cmd); arg = va_arg(args, void *); va_end(args);
  if (cmd == FBIOGET_VIDEOINFO)
    {
      *(struct fb_videoinfo_s *)arg = (struct fb_videoinfo_s){32, 2, 2, 1};
      return g_ioctl_error;
    }
  if (cmd == FBIOGET_PLANEINFO)
    {
      *(struct fb_planeinfo_s *)arg =
        (struct fb_planeinfo_s){NULL, g_fblen, 16, 0, 32};
      return g_ioctl_error;
    }
  if (cmd == FBIOGET_VSCREENINFO)
    {
      *(struct fb_var_screeninfo *)arg = g_module_var;
      return g_ioctl_error;
    }
  if (cmd == FBIOSET_BLANK)
    {
      g_blank_calls++;
      return 0;
    }
  return -EINVAL;
}
ssize_t file_write(struct file *file, const void *buffer, size_t count)
{
  assert(file && file->opened && count > 0 && count <= 1024);
  if (!g_writes) g_first_word = *(const uint32_t *)buffer;
  g_last_word = *(const uint32_t *)buffer;
  g_writes++; return count;
}
static void out(void *ctx, const char *data, size_t len)
{
  assert(ctx == g_output); memcpy(g_output + g_output_length, data, len);
  g_output_length += len; g_output[g_output_length] = 0;
}
static int run(const char *line)
{
  char copy[128], *argv[8], *p; int argc = 0; struct sinxos_shell_io_s io = {0};
  strncpy(copy, line, sizeof(copy) - 1u); copy[sizeof(copy) - 1u] = 0; p = copy;
  while (*p && argc < 8)
    {
      while (*p == ' ') p++;
      if (!*p) break;
      argv[argc++] = p;
      while (*p && *p != ' ') p++;
      if (*p) *p++ = 0;
    }
  io.arg = g_output; io.write = out; g_output_length = 0; g_output[0] = 0;
  return g_raspi4b_fb_command.handler(&io, argc, argv);
}
int main(void)
{
  g_module_var = (struct fb_var_screeninfo){
    .bits_per_pixel = 32,
    .red = {16, 8, 0}, .green = {8, 8, 0}, .blue = {0, 8, 0},
    .transp = {24, 8, 0}
  };
  assert(!strcmp(g_raspi4b_fb_command.name, "fb"));
  assert(run("fb fill 12345678") == -EBUSY);
  assert(run("fb blank 4") == -EBUSY);
  assert(run("fb open") == 0 && g_opens == 1u && g_ioctls == 3u);
  assert(run("fb status") == 0 && strstr(g_output, "width=2 height=2") != NULL);
  assert(run("fb fill 12345678") == 0 && g_writes == 2u &&
         g_first_word == 0x12345678u);
  assert(run("fb color 18,52,86,120") == 0 && g_writes == 4u &&
         g_last_word == 0x78123456u);
  assert(run("fb color 18,52,86") == -EINVAL && g_writes == 4u);
  assert(run("fb color 256,0,0,0") == -ERANGE);
  g_module_var.red.msb_right = 1u;
  assert(run("fb status") == 0);
  assert(run("fb color 1,2,3,4") == -ENOTSUP);
  g_module_var.red.msb_right = 0u;
  g_module_var.transp.length = 4u;
  assert(run("fb status") == 0);
  assert(run("fb color 1,2,3") == -ENOTSUP);
  g_module_var.transp.length = 0u;
  assert(run("fb status") == 0);
  assert(run("fb color 1,2,3") == 0 && g_writes == 6u);
  assert(run("fb color 1,2,3,4") == -EINVAL && g_writes == 6u);
  g_module_var.red.offset = 0u;
  g_module_var.blue.offset = 16u;
  assert(run("fb status") == 0);
  assert(run("fb color 1,2,3") == 0 && g_writes == 8u &&
         g_last_word == 0x00030201u);
  g_module_var.red.offset = 16u;
  g_module_var.blue.offset = 0u;
  g_module_var.transp.length = 8u;
  assert(run("fb status") == 0);
  g_module_var.transp.offset = 25u;
  assert(run("fb status") == 0);
  assert(run("fb color 1,2,3,4") == -ENOTSUP && g_writes == 8u);
  g_module_var.transp.offset = 24u;
  assert(run("fb status") == 0);
  assert(run("fb fill xyz") == -EINVAL);
  assert(run("fb fill 100000000") == -ERANGE);
  assert(g_writes == 8u);
  assert(run("fb blank 4") == 0);
  assert(g_blank_calls == 1u);
  assert(run("fb blank 5") == -EINVAL);
  assert(g_blank_calls == 1u);
  g_ioctl_error = 0;
  g_fblen = (size_t)UINT32_MAX + 1u;
  assert(run("fb status") == 0);
  assert(run("fb fill 12345678") == -EOVERFLOW);
  assert(g_writes == 8u);
  g_fblen = 2048u;
  assert(run("fb close") == 0 && g_closes == 1u);
  assert(run("fb close") == -ENODEV);
  assert(run("fb fill 12345678") == -EBUSY);
  assert(run("fb blank 4") == -EBUSY);
  g_ioctl_error = -EACCES;
  assert(run("fb open") == -EACCES && g_opens == 2u && g_closes == 2u);
  puts("Pi 4B framebuffer shell tests passed.");
  return 0;
}
