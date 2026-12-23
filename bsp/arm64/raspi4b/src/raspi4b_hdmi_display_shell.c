/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_display_shell.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"

#include "raspi4b_hdmi_display.h"
#include "raspi4b_hdmi_display_shell.h"

static struct raspi4b_hdmi_display_s g_display;
static int g_last_error;
static bool g_connected;
static bool g_reconnect_required;
static bool g_open;

static int reply(const struct sinxos_shell_io_s *io, const char *action,
                 int ret)
{
  char text[128];
  const char *label = action != NULL && strlen(action) <= 24u ? action :
                      "invalid";
  int length = snprintf(text, sizeof(text), "HDMI %s error=%d\n", label, ret);

  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
    }
  return ret > 0 ? -EIO : ret;
}

static int open_command(const struct sinxos_shell_io_s *io)
{
  struct raspi4b_hdmi_display_config_s config;
  int ret;

  if (g_open)
    {
      return reply(io, "open", -EBUSY);
    }
  memset(&config, 0, sizeof(config));
  config.pipeline.port = 0u;
  config.pipeline.hvs_channel = 0u;
  config.pipeline.dlist_dword = 32u;
  ret = raspi4b_hdmi_display_initialize(&g_display, &config);
  if (ret == 0)
    {
      g_open = true;
      g_last_error = 0;
    }
  else
    {
      g_last_error = ret;
    }
  return reply(io, "open", ret);
}

static int start_command(const struct sinxos_shell_io_s *io)
{
  int ret;

  if (!g_open)
    {
      return reply(io, "start", -EBUSY);
    }
  ret = raspi4b_hdmi_display_start_edid(&g_display, &g_connected);
  g_last_error = ret;
  if (ret == 0)
    {
      g_reconnect_required = false;
    }
  return reply(io, "start", ret);
}

static int service_command(const struct sinxos_shell_io_s *io)
{
  int ret;

  if (!g_open)
    {
      return reply(io, "service", -EBUSY);
    }
  ret = raspi4b_hdmi_display_service(
    &g_display, &g_connected, &g_reconnect_required);
  if (ret == -ENOENT)
    {
      g_reconnect_required = false;
      return reply(io, "service", 0);
    }
  g_last_error = ret;
  return reply(io, "service", ret);
}

static int status_command(const struct sinxos_shell_io_s *io)
{
  char text[192];
  int length = snprintf(
    text, sizeof(text),
    "HDMI open=%u ready=%u connected=%u video=%u framebuffer=%u edid=%u reconnect=%u last_error=%d error=0\n",
    g_open ? 1u : 0u, g_display.ready ? 1u : 0u,
    g_connected ? 1u : 0u, g_display.video_started ? 1u : 0u,
    g_display.framebuffer_started ? 1u : 0u,
    g_display.edid_valid ? 1u : 0u, g_reconnect_required ? 1u : 0u,
    g_last_error);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
      return 0;
    }
  return -EOVERFLOW;
}

static int vsync_command(const struct sinxos_shell_io_s *io)
{
  uint32_t events;

  if (!g_open || !g_display.video_started)
    {
      return reply(io, "vsync", -EBUSY);
    }
  if (!g_display.pipeline.vsync_armed)
    {
      int ret = raspi4b_hdmi_display_arm_vsync(
        &g_display, g_display.pipeline.pixelvalve.port != 4u);

      if (ret < 0)
        {
          g_last_error = ret;
          return reply(io, "vsync", ret);
        }
    }
  events = raspi4b_hdmi_display_take_vsync(
    &g_display, BCM2711_PIXELVALVE_EVENT_ALL);
  if (events == 0u)
    {
      return reply(io, "vsync", 0);
    }
  {
    char text[96];
    int length = snprintf(text, sizeof(text),
                          "HDMI vsync events=0x%08lx error=0\n",
                          (unsigned long)events);
    if (length > 0 && (size_t)length < sizeof(text))
      {
        io->write(io->arg, text, (size_t)length);
      }
  }
  return 0;
}

static int flip_command(const struct sinxos_shell_io_s *io,
                        int argc, char *argv[])
{
  int ret;
  uint32_t dlist;

  if (!g_open || !g_display.video_started)
    {
      return reply(io, "flip", -EBUSY);
    }
  if (argc == 3 && strcmp(argv[1], "flip") == 0)
    {
      if (strcmp(argv[2], "prepare") == 0)
        {
          dlist = g_display.flip_started &&
                  g_display.flip.front_owner == RASPI4B_HDMI_FLIP_BACK ?
                  32u : 64u;
          if (!g_display.pipeline.vsync_armed)
            {
              ret = raspi4b_hdmi_display_arm_vsync(
                &g_display, g_display.pipeline.pixelvalve.port != 4u);
            }
          else {
            ret = 0;
          }
          if (ret == 0)
            ret = raspi4b_hdmi_display_prepare_flip(&g_display, dlist);
        }
      else if (strcmp(argv[2], "commit") == 0)
        {
          ret = raspi4b_hdmi_display_commit_flip(&g_display);
        }
      else if (strcmp(argv[2], "poll") == 0)
        {
          ret = raspi4b_hdmi_display_poll_flip(&g_display);
        }
      else
        {
          return reply(io, "flip", -EINVAL);
        }
      g_last_error = ret;
      return reply(io, "flip", ret);
    }
  if (argc == 2 && strcmp(argv[1], "abort") == 0)
    {
      ret = raspi4b_hdmi_display_abort_flip(&g_display);
      g_last_error = ret;
      return reply(io, "abort", ret);
    }
  return reply(io, "flip", -EINVAL);
}

static int stop_command(const struct sinxos_shell_io_s *io)
{
  int ret;

  if (!g_open)
    {
      return reply(io, "stop", -EBUSY);
    }
  ret = raspi4b_hdmi_display_stop(&g_display);
  g_connected = false;
  g_reconnect_required = false;
  g_last_error = ret;
  return reply(io, "stop", ret);
}

static int close_command(const struct sinxos_shell_io_s *io)
{
  int ret;

  if (!g_open)
    {
      return reply(io, "close", -ENODEV);
    }
  ret = raspi4b_hdmi_display_close(&g_display);
  if (ret == 0)
    {
      g_open = false;
      g_connected = false;
      g_reconnect_required = false;
      g_last_error = 0;
    }
  else
    {
      g_last_error = ret;
    }
  return reply(io, "close", ret);
}

static int recover_command(const struct sinxos_shell_io_s *io)
{
  int ret;

  if (!g_open)
    {
      return reply(io, "recover", 0);
    }
  ret = raspi4b_hdmi_display_recover_close(&g_display);
  if (ret == 0)
    {
      g_connected = false;
      g_reconnect_required = false;
      g_last_error = 0;
    }
  else
    {
      g_last_error = ret;
    }
  return reply(io, "recover", ret);
}

static int command(const struct sinxos_shell_io_s *io, int argc, char *argv[])
{
  if (io == NULL || io->write == NULL || argv == NULL || argc < 2)
    {
      return -EINVAL;
    }
  if (argc == 2 && strcmp(argv[1], "open") == 0)
    {
      return open_command(io);
    }
  if (argc == 2 && strcmp(argv[1], "start") == 0)
    {
      return start_command(io);
    }
  if (argc == 2 && strcmp(argv[1], "service") == 0)
    {
      return service_command(io);
    }
  if (argc == 2 && strcmp(argv[1], "status") == 0)
    {
      return status_command(io);
    }
  if (argc == 2 && strcmp(argv[1], "vsync") == 0)
    {
      return vsync_command(io);
    }
  if ((argc == 2 && strcmp(argv[1], "abort") == 0) ||
      (argc == 3 && strcmp(argv[1], "flip") == 0))
    {
      return flip_command(io, argc, argv);
    }
  if (argc == 2 && strcmp(argv[1], "stop") == 0)
    {
      return stop_command(io);
    }
  if (argc == 2 && strcmp(argv[1], "close") == 0)
    {
      return close_command(io);
    }
  if (argc == 2 && strcmp(argv[1], "recover") == 0)
    {
      return recover_command(io);
    }
  return reply(io, "usage", -EINVAL);
}

const struct sinxos_shell_command_s g_raspi4b_hdmi_display_command =
{
  "hdmi",
  "Control an explicit Raspberry Pi 4B HDMI display session",
  "hdmi open|start|service|status|vsync|flip prepare|flip commit|flip poll|abort|stop|close|recover",
  "open binds the current Pi 4B HDMI0 DTB, L2/HPD and display pipeline without "
  "touching hardware. start reads EDID, allocates a matching framebuffer and "
  "starts the pipeline only when a display is connected. service consumes one "
  "pending hotplug edge; reconnect requires an explicit start. close releases "
  "framebuffer, video, HPD and L2 leases. vsync arms/samples the PixelValve "
  "VFP_START completion source when video is active. flip prepare arms VSync "
  "and stages a back buffer; flip commit submits it; flip poll waits for "
  "DISPLACT confirmation; abort drops an "
  "uncommitted flip. No display is started "
  "at boot.",
  command
};
