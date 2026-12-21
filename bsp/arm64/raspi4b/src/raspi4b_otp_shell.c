/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_otp_shell.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"

#include "raspi4b_otp.h"
#include "raspi4b_otp_shell.h"

static struct raspi4b_otp_s g_otp;

static const char *const g_names[RASPI4B_OTP_COUNT] =
{
  "otp", "cust", "priv"
};

static int emit_reply(const struct sinxos_shell_io_s *io, const char *action,
                      int ret)
{
  char text[80];
  const char *label = action != NULL && strlen(action) <= 24u ?
                      action : "invalid";
  int length = snprintf(text, sizeof(text), "OTP %s error=%d\n", label, ret);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
    }
  return ret > 0 ? -EIO : ret;
}

static int region_name(const char *name)
{
  for (unsigned int i = 0; i < RASPI4B_OTP_COUNT; i++)
    {
      if (name != NULL && strcmp(name, g_names[i]) == 0)
        {
          return (int)i;
        }
    }
  return -EINVAL;
}

static int status(const struct sinxos_shell_io_s *io)
{
  if (!g_otp.ready)
    {
      return emit_reply(io, "status", -ENODEV);
    }
  for (unsigned int i = 0; i < RASPI4B_OTP_COUNT; i++)
    {
      char text[96];
      int length = snprintf(text, sizeof(text),
                            "OTP REGION name=%s block=%lu words=%lu\n",
                            g_names[i],
                            (unsigned long)g_otp.resources.region[i].block,
                            (unsigned long)g_otp.resources.region[i].words);
      if (length > 0 && (size_t)length < sizeof(text))
        {
          io->write(io->arg, text, (size_t)length);
        }
    }
  return emit_reply(io, "status", 0);
}

static int probe(const struct sinxos_shell_io_s *io, const char *name)
{
  int selected = region_name(name);
  if (selected < 0)
    {
      return emit_reply(io, "usage", selected);
    }
  if (!g_otp.ready)
    {
      return emit_reply(io, "probe", -ENODEV);
    }
  enum raspi4b_otp_region_e region = (enum raspi4b_otp_region_e)selected;
  size_t length = (size_t)g_otp.resources.region[region].words *
                  sizeof(uint32_t);
  uint8_t *buffer = kmm_zalloc(length);
  if (buffer == NULL)
    {
      return emit_reply(io, "probe", -ENOMEM);
    }
  int ret = raspi4b_otp_read(&g_otp, region, 0, buffer, length);
  size_t nonzero = 0;
  if (ret == 0)
    {
      for (size_t i = 0; i < length; i++)
        {
          if (buffer[i] != 0)
            {
              nonzero++;
            }
        }
    }
  memset(buffer, 0, length);
  kmm_free(buffer);
  if (ret < 0)
    {
      return emit_reply(io, "probe", ret);
    }
  char text[128];
  int count = snprintf(text, sizeof(text),
                       "OTP PROBE region=%s bytes=%lu nonzero=%lu error=0\n",
                       g_names[region], (unsigned long)length,
                       (unsigned long)nonzero);
  if (count > 0 && (size_t)count < sizeof(text))
    {
      io->write(io->arg, text, (size_t)count);
    }
  return 0;
}

static int command(const struct sinxos_shell_io_s *io, int argc, char *argv[])
{
  if (io == NULL || io->write == NULL || argv == NULL || argc < 2)
    {
      return -EINVAL;
    }
  int ret;
  if (argc == 2 && strcmp(argv[1], "open") == 0)
    {
      ret = raspi4b_otp_initialize(&g_otp);
      return emit_reply(io, "open", ret);
    }
  if (argc == 2 && strcmp(argv[1], "close") == 0)
    {
      ret = raspi4b_otp_uninitialize(&g_otp);
      return emit_reply(io, "close", ret);
    }
  if (argc == 2 && strcmp(argv[1], "status") == 0)
    {
      return status(io);
    }
  if (argc == 3 && strcmp(argv[1], "probe") == 0)
    {
      return probe(io, argv[2]);
    }
  return emit_reply(io, "usage", -EINVAL);
}

const struct sinxos_shell_command_s g_raspi4b_otp_command =
{
  "otp",
  "Probe the read-only Raspberry Pi 4B OTP regions",
  "otp open|status|close|probe otp|cust|priv",
  "open resolves the current DTB and owned firmware mailbox without reading "
  "OTP. status prints region metadata only. probe reads the whole selected "
  "region, erases the buffer and reports only byte/nonzero counts; it never "
  "prints OTP contents and has no write command.",
  command
};
