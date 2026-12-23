/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/libs/shell.h"
#include "raspi4b_hdmi_display.h"
#include "raspi4b_hdmi_display_shell.h"

static unsigned int g_init;
static unsigned int g_start;
static unsigned int g_service;
static unsigned int g_stop;
static unsigned int g_close;
static unsigned int g_recover;
static unsigned int g_vsync_arm;
static unsigned int g_vsync_take;
static int g_stop_result;
static int g_close_result;
static int g_service_result;
static bool g_connected;
static bool g_reconnect;
static char g_output[512];
static size_t g_output_length;
static uint32_t g_vsync_events;
static unsigned int g_flip_prepare;
static unsigned int g_flip_commit;
static unsigned int g_flip_poll;
static unsigned int g_flip_abort;

static void reset(void)
{
  g_init = g_start = g_service = g_stop = g_close = g_recover = 0u;
  g_vsync_arm = g_vsync_take = 0u;
  g_stop_result = 0;
  g_close_result = 0;
  g_service_result = 0;
  g_connected = false;
  g_reconnect = false;
  g_vsync_events = 0u;
  g_flip_prepare = g_flip_commit = g_flip_poll = g_flip_abort = 0u;
}

int raspi4b_hdmi_display_initialize(
  struct raspi4b_hdmi_display_s *display,
  const struct raspi4b_hdmi_display_config_s *config)
{
  (void)config;
  g_init++;
  memset(display, 0, sizeof(*display));
  display->identity = display;
  display->ready = true;
  return 0;
}

int raspi4b_hdmi_display_start_edid(
  struct raspi4b_hdmi_display_s *display, bool *connected)
{
  g_start++;
  *connected = true;
  display->video_started = true;
  return 0;
}

int raspi4b_hdmi_display_service(
  struct raspi4b_hdmi_display_s *display,
  bool *connected, bool *reconnect_required)
{
  (void)display;
  g_service++;
  if (g_service_result < 0)
    {
      return g_service_result;
    }
  *connected = g_connected;
  *reconnect_required = g_reconnect;
  return g_service_result;
}

int raspi4b_hdmi_display_stop(struct raspi4b_hdmi_display_s *display)
{
  (void)display;
  g_stop++;
  return g_stop_result;
}

int raspi4b_hdmi_display_close(struct raspi4b_hdmi_display_s *display)
{
  g_close++;
  if (g_close_result == 0)
    {
      memset(display, 0, sizeof(*display));
    }
  return g_close_result;
}

int raspi4b_hdmi_display_recover_close(
  struct raspi4b_hdmi_display_s *display)
{
  (void)display;
  g_recover++;
  return 0;
}

int raspi4b_hdmi_display_arm_vsync(
  struct raspi4b_hdmi_display_s *display, bool confirm_shared_quiet)
{
  (void)confirm_shared_quiet;
  g_vsync_arm++;
  display->pipeline.vsync_armed = true;
  return 0;
}

uint32_t raspi4b_hdmi_display_take_vsync(
  struct raspi4b_hdmi_display_s *display, uint32_t mask)
{
  uint32_t value = g_vsync_events & mask;
  g_vsync_events &= ~mask;
  g_vsync_take++;
  (void)display;
  return value;
}

int raspi4b_hdmi_display_prepare_flip(
  struct raspi4b_hdmi_display_s *display, uint32_t dlist_dword)
{
  (void)dlist_dword;
  g_flip_prepare++;
  display->flip_started = true;
  return 0;
}

int raspi4b_hdmi_display_commit_flip(
  struct raspi4b_hdmi_display_s *display)
{
  g_flip_commit++;
  display->flip_committed = true;
  return 0;
}

int raspi4b_hdmi_display_poll_flip(
  struct raspi4b_hdmi_display_s *display)
{
  g_flip_poll++;
  display->flip_committed = false;
  return 0;
}

int raspi4b_hdmi_display_abort_flip(
  struct raspi4b_hdmi_display_s *display)
{
  g_flip_abort++;
  display->flip_started = false;
  display->flip_committed = false;
  return 0;
}

static void output(void *argument, const char *data, size_t length)
{
  assert(argument == g_output);
  assert(g_output_length + length < sizeof(g_output));
  memcpy(g_output + g_output_length, data, length);
  g_output_length += length;
  g_output[g_output_length] = '\0';
}

static int run(const char *line)
{
  char copy[64];
  char *argv[8];
  int argc = 0;
  char *cursor;
  struct sinxos_shell_io_s io;

  strncpy(copy, line, sizeof(copy) - 1u);
  copy[sizeof(copy) - 1u] = '\0';
  cursor = copy;
  while (*cursor != '\0' && argc < 8)
    {
      while (*cursor == ' ') cursor++;
      if (*cursor == '\0') break;
      argv[argc++] = cursor;
      while (*cursor != '\0' && *cursor != ' ') cursor++;
      if (*cursor == ' ') *cursor++ = '\0';
    }
  memset(&io, 0, sizeof(io));
  io.arg = g_output;
  io.write = output;
  g_output_length = 0u;
  g_output[0] = '\0';
  return g_raspi4b_hdmi_display_command.handler(&io, argc, argv);
}

int main(void)
{
  assert(strcmp(g_raspi4b_hdmi_display_command.name, "hdmi") == 0);
  reset();
  assert(run("hdmi start") == -EBUSY && g_start == 0u);
  assert(run("hdmi open") == 0 && g_init == 1u);
  assert(strstr(g_output, "HDMI open error=0") != NULL);
  assert(run("hdmi vsync") == -EBUSY && g_vsync_arm == 0u);
  assert(run("hdmi start") == 0 && g_start == 1u);
  g_vsync_events = BCM2711_PIXELVALVE_EVENT_VFP_START;
  assert(run("hdmi vsync") == 0 && g_vsync_arm == 1u &&
         g_vsync_take == 1u &&
         strstr(g_output, "events=0x00000080") != NULL);
  assert(run("hdmi flip prepare") == 0 && g_flip_prepare == 1u &&
         g_flip_commit == 0u);
  assert(run("hdmi flip commit") == 0 && g_flip_commit == 1u &&
         g_flip_poll == 0u);
  assert(run("hdmi flip poll") == 0 && g_flip_poll == 1u);
  g_vsync_events = BCM2711_PIXELVALVE_EVENT_VFP_START;
  assert(run("hdmi flip prepare") == 0 && g_flip_prepare == 2u);
  assert(run("hdmi abort") == 0 && g_flip_abort == 1u);
  g_connected = true;
  g_reconnect = true;
  assert(run("hdmi service") == 0 && g_service == 1u);
  assert(run("hdmi start") == 0 && g_start == 2u);
  g_service_result = -ENOENT;
  assert(run("hdmi service") == 0 && g_service == 2u);
  g_service_result = 0;
  assert(run("hdmi status") == 0 &&
         strstr(g_output, "HDMI open=1") != NULL && g_output_length > 0u);
  assert(run("hdmi stop") == 0 && g_stop == 1u);
  assert(run("hdmi recover") == 0 && g_recover == 1u);
  g_close_result = -EIO;
  assert(run("hdmi close") == -EIO && g_close == 1u);
  g_close_result = 0;
  assert(run("hdmi close") == 0 && g_close == 2u);
  assert(run("hdmi close") == -ENODEV);
  assert(run("hdmi stop") == -EBUSY);
  puts("Pi 4B HDMI display shell tests passed.");
  return 0;
}
