/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_thermal_shell.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"

#include "raspi4b_thermal_service.h"
#include "raspi4b_thermal_shell.h"

static void write_reply(const struct sinxos_shell_io_s *io,
                        const char *text, int length)
{
  if (length > 0)
    {
      io->write(io->arg, text, (size_t)length);
    }
}

static int command(const struct sinxos_shell_io_s *io, int argc, char *argv[])
{
  char text[256];
  int length;
  if (io == NULL || io->write == NULL || argv == NULL || argc != 2 ||
      strcmp(argv[1], "status") != 0)
    {
      return -EINVAL;
    }
  struct raspi4b_thermal_status_s status;
  int ret = raspi4b_thermal_service_status(&status);
  if (ret < 0)
    {
      length = snprintf(text, sizeof(text), "THERMAL status error=%d\n", ret);
      write_reply(io, text, length);
      return ret;
    }
  if (status.guard_active)
    {
      length = snprintf(text, sizeof(text),
                        "THERMAL mode=guard guard=1 level=%u temp_mC=%ld samples=%llu warnings=%llu criticals=%llu faults=%llu action=%u last_error=%d error=0\n",
                        (unsigned int)status.level,
                        (long)status.millidegrees,
                        (unsigned long long)status.samples,
                        (unsigned long long)status.warnings,
                        (unsigned long long)status.criticals,
                        (unsigned long long)status.faults,
                        (unsigned int)status.last_action, status.last_error);
    }
  else
    {
      length = snprintf(text, sizeof(text),
                        "THERMAL mode=direct guard=0 temp_mC=%ld raw=0x%08lx error=0\n",
                        (long)status.millidegrees, (unsigned long)status.raw);
    }
  write_reply(io, text, length);
  return 0;
}

const struct sinxos_shell_command_s g_raspi4b_thermal_command =
{
  "thermal",
  "Report Raspberry Pi 4B thermal status",
  "thermal status",
  "Read the resident guard snapshot without hardware access; otherwise take "
  "one read-only AVS sample. No cooling, throttling or hardware writes.",
  command
};
