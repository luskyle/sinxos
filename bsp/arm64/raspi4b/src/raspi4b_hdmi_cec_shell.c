/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_shell.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"

#include "raspi4b_hdmi_cec_service.h"
#include "raspi4b_hdmi_cec_shell.h"

static struct raspi4b_hdmi_cec_service_s g_service;
static struct file g_cec_file;
static bool g_opened;

static int cec_close(void);

static int emit_reply(const struct sinxos_shell_io_s *io, const char *action,
                      int ret)
{
  char text[96];
  const char *label = action != NULL && strlen(action) <= 24 ?
                      action : "invalid";
  int length = snprintf(text, sizeof(text), "CEC %s error=%d\n", label, ret);
  if (length > 0 && (unsigned long)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
    }
  return ret > 0 ? -EIO : ret;
}

static int ensure_service(void)
{
  if (g_service.ready)
    {
      return 0;
    }
  return raspi4b_hdmi_cec_service_initialize(&g_service, 0u);
}

static int cec_open(void)
{
  int ret = ensure_service();
  if (ret < 0 || g_opened)
    {
      return ret < 0 ? ret : -EBUSY;
    }
  memset(&g_cec_file, 0, sizeof(g_cec_file));
  ret = file_open(&g_cec_file, "/dev/cec0", O_RDWR);
  if (ret == 0)
    {
      g_opened = true;
    }
  else
    {
      int cleanup = cec_close();

      if (cleanup < 0)
        {
          ret = cleanup;
        }
    }
  return ret;
}

static int cec_close(void)
{
  int ret = 0;
  if (g_opened)
    {
      ret = file_close(&g_cec_file);
      if (ret < 0)
        {
          return ret;
        }
      g_opened = false;
    }
  if (g_service.ready)
    {
      ret = raspi4b_hdmi_cec_service_close(&g_service);
    }
  return ret;
}

static int parse_hex(const char *text, uint8_t *output, size_t *length)
{
  size_t value = 0u;
  size_t count = 0u;

  if (text == NULL || output == NULL || length == NULL)
    {
      return -EINVAL;
    }
  while (*text != '\0' && count <= 32u)
    {
      unsigned int digit;
      char c = *text++;
      if (c >= '0' && c <= '9')
        {
          digit = (unsigned int)(c - '0');
        }
      else if (c >= 'a' && c <= 'f')
        {
          digit = (unsigned int)(c - 'a' + 10);
        }
      else if (c >= 'A' && c <= 'F')
        {
          digit = (unsigned int)(c - 'A' + 10);
        }
      else
        {
          return -EINVAL;
        }
      if ((count & 1u) == 0u)
        {
          value = digit;
        }
      else
        {
          if (count / 2u >= BCM2711_HDMI_CEC_DEV_MAX_FRAME)
            {
              return -E2BIG;
            }
          output[count / 2u] = (uint8_t)((value << 4u) | digit);
        }
      count++;
    }
  if (count == 0u || (count & 1u) != 0u)
    {
      return -EINVAL;
    }
  *length = count / 2u;
  return 0;
}

static void print_frame(const struct sinxos_shell_io_s *io,
                        const uint8_t *message, size_t length)
{
  char text[64];
  size_t used = 0u;
  int count = snprintf(text, sizeof(text), "CEC RX len=%u data=",
                       (unsigned int)length);
  if (count > 0 && (unsigned long)count < sizeof(text))
    {
      used = (size_t)count;
      for (size_t i = 0u; i < length && used + 3u < sizeof(text); i++)
        {
          used += (size_t)snprintf(text + used, sizeof(text) - used, "%02x",
                                   message[i]);
        }
      snprintf(text + used, sizeof(text) - used, "\n");
      io->write(io->arg, text, strlen(text));
    }
}

static int command(const struct sinxos_shell_io_s *io, int argc, char *argv[])
{
  if (io == NULL || io->write == NULL || argv == NULL || argc < 2)
    {
      return -EINVAL;
    }
  if (argc == 2 && strcmp(argv[1], "open") == 0)
    {
      return emit_reply(io, "open", cec_open());
    }
  if (argc == 2 && strcmp(argv[1], "close") == 0)
    {
      return emit_reply(io, "close", cec_close());
    }
  if (argc == 3 && strcmp(argv[1], "start") == 0)
    {
      uint8_t address;
      size_t digits = strlen(argv[2]);
      if (digits == 0u || digits > 2u ||
          (argv[2][0] < '0' || argv[2][0] > '9') ||
          (digits == 2u && (argv[2][1] < '0' || argv[2][1] > '9')))
        {
          return emit_reply(io, "start", -EINVAL);
        }
      address = (uint8_t)((argv[2][0] - '0') * (digits == 2u ? 10u : 1u) +
                          (digits == 2u ? argv[2][1] - '0' : 0));
      if (!g_opened)
        {
          return emit_reply(io, "start", -EBUSY);
        }
      return emit_reply(io, "start", file_ioctl(&g_cec_file,
        BCM2711_HDMI_CEC_IOC_START, (unsigned long)&address));
    }
  if (argc == 3 && strcmp(argv[1], "address") == 0)
    {
      uint8_t address;
      size_t digits = strlen(argv[2]);
      if (digits == 0u || digits > 2u ||
          (argv[2][0] < '0' || argv[2][0] > '9') ||
          (digits == 2u && (argv[2][1] < '0' || argv[2][1] > '9')))
        {
          return emit_reply(io, "address", -EINVAL);
        }
      address = (uint8_t)((argv[2][0] - '0') * (digits == 2u ? 10u : 1u) +
                          (digits == 2u ? argv[2][1] - '0' : 0));
      if (!g_opened)
        {
          return emit_reply(io, "address", -EBUSY);
        }
      return emit_reply(io, "address", file_ioctl(&g_cec_file,
        BCM2711_HDMI_CEC_IOC_SET_ADDRESS, (unsigned long)&address));
    }
  if (argc == 3 && strcmp(argv[1], "send") == 0)
    {
      uint8_t message[BCM2711_HDMI_CEC_DEV_MAX_FRAME];
      size_t length = 0u;
      int ret;
      if (!g_opened)
        {
          return emit_reply(io, "send", -EBUSY);
        }
      ret = parse_hex(argv[2], message, &length);
      if (ret < 0)
        {
          return emit_reply(io, "send", ret);
        }
      ret = file_write(&g_cec_file, (const char *)message, length);
      return emit_reply(io, "send", ret < 0 ? ret : 0);
    }
  if (argc == 2 && strcmp(argv[1], "receive") == 0)
    {
      uint8_t message[BCM2711_HDMI_CEC_DEV_MAX_FRAME];
      int ret;
      if (!g_opened)
        {
          return emit_reply(io, "receive", -EBUSY);
        }
      ret = file_read(&g_cec_file, (char *)message, sizeof(message));
      if (ret > 0)
        {
          print_frame(io, message, (size_t)ret);
          return 0;
        }
      return emit_reply(io, "receive", ret == 0 ? -ENOENT : ret);
    }
  if (argc == 2 && strcmp(argv[1], "recover") == 0)
    {
      int ret;

      if (g_opened)
        {
          ret = file_ioctl(&g_cec_file, BCM2711_HDMI_CEC_IOC_RECOVER, 1u);
          int cleanup = cec_close();

          if (ret == 0)
            {
              ret = cleanup;
            }
          else if (cleanup < 0)
            {
              ret = cleanup;
            }
        }
      else if (g_service.ready)
        {
          ret = raspi4b_hdmi_cec_service_recover_close(&g_service);
        }
      else
        {
          ret = 0;
        }
      return emit_reply(io, "recover", ret);
    }
  return emit_reply(io, "usage", -EINVAL);
}

const struct sinxos_shell_command_s g_raspi4b_hdmi_cec_command =
{
  "cec",
  "Control an explicit Raspberry Pi 4B CEC device session",
  "cec open|close|start ADDR|address ADDR|send HEX|receive|recover",
  "open binds the current Pi 4B HDMI0 DTB and /dev/cec0 without touching "
  "hardware. start ADDR enables clock13, CEC, L2/GIC and the protocol queue. "
  "send takes 2..32 hex digits (1..16 bytes); receive returns one frame. "
  "close stops hardware and releases all leases. No CEC is started at boot.",
  command
};
