/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/libs/shell.h"
#include "bsp/arm64/raspi4b/src/raspi4b_edid.h"
#include "bsp/arm64/raspi4b/src/raspi4b_edid_shell.h"

static struct raspberrypi_edid_s g_result;
static int g_read_error;
static unsigned int g_read_calls;
static char g_output[768];
static size_t g_length;

int raspi4b_edid_read(struct raspberrypi_edid_s *edid)
{
  assert(edid != NULL);
  g_read_calls++;
  if (g_read_error < 0)
    {
      return g_read_error;
    }
  *edid = g_result;
  return 0;
}

static void write_output(void *arg, const char *data, size_t length)
{
  assert(arg == (void *)0x1234u && g_length + length < sizeof(g_output));
  memcpy(g_output + g_length, data, length);
  g_length += length;
  g_output[g_length] = '\0';
}

static void clear_output(void)
{
  memset(g_output, 0, sizeof(g_output));
  g_length = 0;
}

int main(void)
{
  const struct sinxos_shell_io_s io =
    { .arg = (void *)0x1234u, .write = write_output };
  struct sinxos_shell_io_s bad_io = { .arg = NULL, .write = NULL };
  char *status[] = { "edid", "status" };
  char *read[] = { "edid", "read" };
  char *invalid[] = { "edid", "write" };

  memset(&g_result, 0, sizeof(g_result));
  g_result.info = (struct raspberrypi_edid_info_s)
    { .manufacturer_id = 0x4c2du, .product_code = 0x1234u,
      .serial_number = 0x11223344u, .version_major = 1u,
      .version_minor = 4u, .digital_input = true, .width_cm = 52u,
      .height_cm = 30u };
  g_result.blocks = 3u;

  assert(g_raspi4b_edid_command.handler(NULL, 2, status) == -EINVAL);
  assert(g_raspi4b_edid_command.handler(&bad_io, 2, status) == -EINVAL);
  assert(g_raspi4b_edid_command.handler(&io, 2, NULL) == -EINVAL);
  assert(g_raspi4b_edid_command.handler(&io, 1, status) == -EINVAL);

  assert(g_raspi4b_edid_command.handler(&io, 2, status) == 0);
  assert(strcmp(g_output,
         "EDID status valid=0 last_error=0 error=0\n") == 0);
  assert(g_read_calls == 0);

  clear_output();
  assert(g_raspi4b_edid_command.handler(&io, 2, invalid) == -EINVAL);
  assert(g_read_calls == 0);

  clear_output();
  assert(g_raspi4b_edid_command.handler(&io, 2, read) == 0);
  assert(g_read_calls == 1);
  assert(strstr(g_output,
         "EDID read valid=1 manufacturer=4c2d product=1234 serial=11223344") !=
         NULL);
  assert(strstr(g_output,
         "version=1.4 input=digital size_cm=52x30 blocks=3 last_error=0 error=0") !=
         NULL);

  clear_output();
  assert(g_raspi4b_edid_command.handler(&io, 2, status) == 0);
  assert(strstr(g_output, "EDID status valid=1") != NULL);
  assert(g_read_calls == 1);

  clear_output();
  g_read_error = -ENODEV;
  assert(g_raspi4b_edid_command.handler(&io, 2, read) == -ENODEV);
  assert(strcmp(g_output, "EDID read error=-19\n") == 0);
  assert(g_read_calls == 2);
  clear_output();
  assert(g_raspi4b_edid_command.handler(&io, 2, status) == 0);
  assert(strstr(g_output, "EDID status valid=1") != NULL);
  assert(strstr(g_output, "last_error=-19 error=0") != NULL);

  puts("Pi 4B EDID shell tests passed.");
  return 0;
}
