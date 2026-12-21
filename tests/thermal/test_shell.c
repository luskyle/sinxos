/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/libs/shell.h"
#include "drivers/thermal/bcm2711_thermal_monitor.h"
#include "bsp/arm64/raspi4b/src/raspi4b_thermal_service.h"
#include "bsp/arm64/raspi4b/src/raspi4b_thermal_shell.h"

static struct raspi4b_thermal_status_s g_status;
static int g_status_error;
static char g_output[512];
static size_t g_length;

int raspi4b_thermal_service_status(struct raspi4b_thermal_status_s *status)
{
  if (g_status_error < 0)
    {
      return g_status_error;
    }
  *status = g_status;
  return 0;
}

static void write_output(void *arg, const char *data, size_t length)
{
  assert(arg == (void *)0x1234u && g_length + length < sizeof(g_output));
  memcpy(g_output + g_length, data, length);
  g_length += length;
  g_output[g_length] = '\0';
}

static void reset(void)
{
  memset(&g_status, 0, sizeof(g_status));
  g_status_error = 0;
  memset(g_output, 0, sizeof(g_output));
  g_length = 0;
}

int main(void)
{
  struct sinxos_shell_io_s io =
    { .arg = (void *)0x1234u, .write = write_output };
  char *status[] = { "thermal", "status" };
  char *usage[] = { "thermal", "other" };
  reset();
  g_status.guard_active = true;
  g_status.level = BCM2711_THERMAL_MONITOR_CRITICAL;
  g_status.millidegrees = 90000;
  g_status.samples = 17;
  g_status.warnings = 2;
  g_status.criticals = 1;
  g_status.faults = 0;
  g_status.last_action = BCM2711_THERMAL_MONITOR_ENTERED_CRITICAL;
  g_status.last_error = -EIO;
  assert(g_raspi4b_thermal_command.handler(&io, 2, status) == 0);
  assert(strstr(g_output, "mode=guard guard=1 level=3 temp_mC=90000") != NULL);
  assert(strstr(g_output, "samples=17 warnings=2 criticals=1 faults=0") != NULL);
  assert(strstr(g_output, "last_error=-5 error=0") != NULL);

  reset();
  g_status.millidegrees = 65000;
  g_status.raw = 0x12345u;
  assert(g_raspi4b_thermal_command.handler(&io, 2, status) == 0);
  assert(strcmp(g_output,
         "THERMAL mode=direct guard=0 temp_mC=65000 raw=0x00012345 error=0\n") == 0);

  reset();
  g_status_error = -ENODEV;
  assert(g_raspi4b_thermal_command.handler(&io, 2, status) == -ENODEV);
  assert(strcmp(g_output, "THERMAL status error=-19\n") == 0);
  assert(g_raspi4b_thermal_command.handler(&io, 2, usage) == -EINVAL);
  assert(g_raspi4b_thermal_command.handler(NULL, 2, status) == -EINVAL);
  puts("Pi 4B thermal shell tests passed.");
  return 0;
}
