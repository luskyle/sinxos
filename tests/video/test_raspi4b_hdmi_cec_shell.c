/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/shell.h"

#include "raspi4b_hdmi_cec_service.h"
#include "raspi4b_hdmi_cec_shell.h"

static unsigned int g_service_init;
static unsigned int g_service_close;
static unsigned int g_open;
static unsigned int g_close;
static unsigned int g_ioctl_calls;
static unsigned int g_write_calls;
static unsigned int g_recover_calls;
static int g_last_command;
static int g_open_result;
static int g_service_close_result;
static int g_file_close_result;
static int g_recover_result;
static struct raspi4b_hdmi_cec_service_s *g_service_open;
static uint8_t g_address;
static uint8_t g_tx[16];
static size_t g_tx_length;
static uint8_t g_rx[16];
static size_t g_rx_length;
static char g_output[512];
static size_t g_output_length;

int raspi4b_hdmi_cec_service_initialize(
  struct raspi4b_hdmi_cec_service_s *service, unsigned int port)
{
  assert(port == 0u); g_service_init++;
  service->ready = true; service->identity = service; service->bound = true;
  g_service_open = service;
  return 0;
}
int raspi4b_hdmi_cec_service_close(struct raspi4b_hdmi_cec_service_s *service)
{
  (void)service; g_service_close++;
  if (g_service_close_result < 0)
    {
      return g_service_close_result;
    }
  service->ready = false; service->identity = NULL; return 0;
}
int raspi4b_hdmi_cec_service_recover_close(
  struct raspi4b_hdmi_cec_service_s *service)
{
  (void)service; g_recover_calls++; service->ready = false; return 0;
}
int file_open(struct file *file, const char *path, int flags, ...)
{
  (void)file; assert(strcmp(path, "/dev/cec0") == 0 && flags == O_RDWR);
  if (g_open_result < 0)
    {
      return g_open_result;
    }
  g_open++; return 0;
}
int file_close(struct file *file)
{
  (void)file;
  if (g_file_close_result < 0)
    {
      return g_file_close_result;
    }
  g_close++; return 0;
}
int file_ioctl(struct file *file, int command, unsigned long arg)
{
  (void)file; g_ioctl_calls++; g_last_command = command;
  if (command == BCM2711_HDMI_CEC_IOC_START ||
      command == BCM2711_HDMI_CEC_IOC_SET_ADDRESS)
    {
      g_address = *(uint8_t *)arg;
    }
  if (command == BCM2711_HDMI_CEC_IOC_RECOVER)
    {
      g_recover_calls++;
      return g_recover_result;
    }
  return 0;
}
ssize_t file_write(struct file *file, const void *buffer, size_t length)
{
  (void)file; g_write_calls++; assert(length < sizeof(g_tx));
  memcpy(g_tx, buffer, length); g_tx_length = length; return (ssize_t)length;
}
ssize_t file_read(struct file *file, void *buffer, size_t length)
{
  (void)file; assert(length >= g_rx_length);
  memcpy(buffer, g_rx, g_rx_length); return (ssize_t)g_rx_length;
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
  strncpy(copy, line, sizeof(copy) - 1u); copy[sizeof(copy) - 1u] = '\0';
  cursor = copy;
  while (*cursor != '\0' && argc < 8)
    {
      while (*cursor == ' ') cursor++;
      if (*cursor == '\0') break;
      argv[argc++] = cursor;
      while (*cursor != '\0' && *cursor != ' ') cursor++;
      if (*cursor == ' ') *cursor++ = '\0';
    }
  struct sinxos_shell_io_s io;
  memset(&io, 0, sizeof(io));
  io.arg = g_output;
  io.write = output;
  g_output_length = 0u; g_output[0] = '\0';
  return g_raspi4b_hdmi_cec_command.handler(&io, argc, argv);
}

int main(void)
{
  assert(strcmp(g_raspi4b_hdmi_cec_command.name, "cec") == 0);
  g_open_result = -ENODEV;
  g_service_close_result = -EIO;
  assert(run("cec open") == -EIO && g_service_init == 1u &&
         g_service_close == 1u && g_open == 0u);
  assert(g_service_open != NULL && g_service_open->ready &&
         g_service_open->identity != NULL);
  g_service_open->identity = NULL;
  g_service_open->ready = false;
  g_service_open->bound = false;
  g_open_result = 0;
  g_service_close_result = 0;
  assert(run("cec open") == 0 && g_service_init == 2u && g_open == 1u);
  g_recover_result = -EIO;
  assert(run("cec recover") == -EIO && g_close == 1u &&
         g_service_close == 2u);
  g_recover_result = 0;
  assert(run("cec open") == 0 && g_service_init == 3u && g_open == 2u);
  assert(run("cec open") == -EBUSY && g_open == 2u);
  assert(run("cec start 4") == 0 && g_address == 4u);
  assert(run("cec start 4") == 0);
  assert(run("cec address 5") == 0 && g_address == 5u);
  assert(run("cec send 4004") == 0 && g_tx_length == 2u &&
         g_tx[0] == 0x40u && g_tx[1] == 0x04u);
  assert(run("cec send 400") == -EINVAL);
  g_rx[0] = 0x04u; g_rx[1] = 0x36u; g_rx_length = 2u;
  assert(run("cec receive") == 0 && strstr(g_output, "CEC RX len=2 data=0436") != NULL);
  assert(run("cec close") == 0 && g_close == 2u && g_service_close == 3u);
  assert(run("cec open") == 0 && g_open == 3u && g_service_init == 4u);
  assert(run("cec recover") == 0 && g_recover_calls == 2u &&
         g_close == 3u && g_service_close == 4u && g_service_init == 4u);
  assert(run("cec recover") == 0 && g_recover_calls == 2u &&
         g_service_close == 4u);
  puts("Pi 4B HDMI CEC shell command tests passed.");
  return 0;
}
