/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_edid_shell.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"

#include "raspi4b_edid.h"
#include "raspi4b_edid_shell.h"

static struct raspberrypi_edid_s g_edid;
static int g_last_error;
static bool g_valid;

static void write_reply(const struct sinxos_shell_io_s *io,
                        const char *text, int length)
{
  if (length > 0 && (size_t)length < 256u)
    {
      io->write(io->arg, text, (size_t)length);
    }
}

static int emit_summary(const struct sinxos_shell_io_s *io, const char *mode,
                        bool valid)
{
  char text[256];
  int length;
  if (!valid)
    {
      length = snprintf(text, sizeof(text),
                        "EDID %s valid=0 last_error=%d error=0\n",
                        mode, g_last_error);
      write_reply(io, text, length);
      return 0;
    }
  const struct raspberrypi_edid_info_s *info = &g_edid.info;
  length = snprintf(text, sizeof(text),
                    "EDID %s valid=1 manufacturer=%04x product=%04x serial=%08lx version=%u.%u input=%s size_cm=%ux%u blocks=%u last_error=%d error=0\n",
                    mode, (unsigned int)info->manufacturer_id,
                    (unsigned int)info->product_code,
                    (unsigned long)info->serial_number,
                    (unsigned int)info->version_major,
                    (unsigned int)info->version_minor,
                    info->digital_input ? "digital" : "analog",
                    (unsigned int)info->width_cm,
                    (unsigned int)info->height_cm, g_edid.blocks,
                    g_last_error);
  write_reply(io, text, length);
  return 0;
}

static int command(const struct sinxos_shell_io_s *io, int argc, char *argv[])
{
  if (io == NULL || io->write == NULL || argv == NULL || argc != 2)
    {
      return -EINVAL;
    }
  if (strcmp(argv[1], "status") == 0)
    {
      return emit_summary(io, "status", g_valid);
    }
  if (strcmp(argv[1], "read") != 0)
    {
      return -EINVAL;
    }
  int ret = raspi4b_edid_read(&g_edid);
  if (ret < 0)
    {
      g_last_error = ret;
      char text[80];
      int length = snprintf(text, sizeof(text), "EDID read error=%d\n", ret);
      write_reply(io, text, length);
      return ret;
    }
  g_valid = true;
  g_last_error = 0;
  return emit_summary(io, "read", true);
}

const struct sinxos_shell_command_s g_raspi4b_edid_command =
{
  "edid",
  "Read and report the attached display EDID through firmware",
  "edid status|read",
  "status reads only the last successful in-memory EDID snapshot. read performs "
  "one bounded mailbox read through the Pi 4B validator and prints only parsed "
  "identity/timing metadata. No HDMI mode, HPD, framebuffer or pixel state is "
  "changed and no EDID is read during boot.",
  command
};
