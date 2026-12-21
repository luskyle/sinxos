/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_otp.h"
#include "bsp/arm64/raspi4b/src/raspi4b_otp_shell.h"

static struct
{
  bool ready;
  int initialize_error;
  int read_error;
  unsigned int read_calls;
  unsigned int read_length;
  enum raspi4b_otp_region_e last_region;
  bool fail_allocation;
  size_t allocation_size;
  bool erased;
} g_model;

static char g_output[512];
static size_t g_output_length;

static void write_output(void *argument, const char *data, size_t length)
{
  assert(argument == g_output);
  assert(g_output_length + length < sizeof(g_output));
  memcpy(g_output + g_output_length, data, length);
  g_output_length += length;
  g_output[g_output_length] = '\0';
}

int raspi4b_otp_initialize(struct raspi4b_otp_s *otp)
{
  assert(otp != NULL);
  if (g_model.initialize_error < 0)
    {
      return g_model.initialize_error;
    }
  if (g_model.ready)
    {
      return -EBUSY;
    }
  memset(otp, 0, sizeof(*otp));
  otp->resources.region[RASPI4B_OTP_OTP].block = 0;
  otp->resources.region[RASPI4B_OTP_OTP].words = 166;
  otp->resources.region[RASPI4B_OTP_CUSTOMER].block = 1;
  otp->resources.region[RASPI4B_OTP_CUSTOMER].words = 8;
  otp->resources.region[RASPI4B_OTP_PRIVATE].block = 3;
  otp->resources.region[RASPI4B_OTP_PRIVATE].words = 8;
  otp->ready = true;
  g_model.ready = true;
  return 0;
}

int raspi4b_otp_uninitialize(struct raspi4b_otp_s *otp)
{
  assert(otp != NULL);
  if (!g_model.ready)
    {
      return -ENODEV;
    }
  memset(otp, 0, sizeof(*otp));
  g_model.ready = false;
  return 0;
}

int raspi4b_otp_read(struct raspi4b_otp_s *otp,
                     enum raspi4b_otp_region_e region,
                     unsigned int offset, void *buffer, size_t length)
{
  assert(otp != NULL && otp->ready && buffer != NULL && offset == 0);
  g_model.read_calls++;
  g_model.read_length = (unsigned int)length;
  g_model.last_region = region;
  if (g_model.read_error < 0)
    {
      return g_model.read_error;
    }
  memset(buffer, 1, length);
  return 0;
}

void *kmm_zalloc(size_t size)
{
  if (g_model.fail_allocation)
    {
      return NULL;
    }
  g_model.allocation_size = size;
  g_model.erased = false;
  return calloc(1, size);
}

void kmm_free(void *pointer)
{
  const uint8_t *bytes = pointer;
  for (size_t i = 0; i < g_model.allocation_size; i++)
    {
      assert(bytes[i] == 0);
    }
  g_model.erased = true;
  free(pointer);
}

static int run(char *line)
{
  char *argv[8];
  int argc = 0;
  char *cursor = line;
  while (*cursor != '\0')
    {
      while (*cursor == ' ')
        {
          cursor++;
        }
      if (*cursor == '\0')
        {
          break;
        }
      assert(argc < 8);
      argv[argc++] = cursor;
      while (*cursor != '\0' && *cursor != ' ')
        {
          cursor++;
        }
      if (*cursor == ' ')
        {
          *cursor++ = '\0';
        }
    }
  struct sinxos_shell_io_s io = { .arg = g_output, .write = write_output };
  g_output_length = 0;
  g_output[0] = '\0';
  return g_raspi4b_otp_command.handler(&io, argc, argv);
}

int main(void)
{
  memset(&g_model, 0, sizeof(g_model));
  assert(strcmp(g_raspi4b_otp_command.name, "otp") == 0);
  assert(g_raspi4b_otp_command.handler(NULL, 1, NULL) == -EINVAL);
  char line[64];
  strcpy(line, "otp status");
  assert(run(line) == -ENODEV &&
         strcmp(g_output, "OTP status error=-19\n") == 0);
  strcpy(line, "otp probe otp");
  assert(run(line) == -ENODEV &&
         strcmp(g_output, "OTP probe error=-19\n") == 0);
  strcpy(line, "otp open");
  assert(run(line) == 0 && g_model.ready &&
         strcmp(g_output, "OTP open error=0\n") == 0);
  strcpy(line, "otp open");
  assert(run(line) == -EBUSY);
  strcpy(line, "otp status");
  assert(run(line) == 0);
  assert(strcmp(g_output,
                "OTP REGION name=otp block=0 words=166\n"
                "OTP REGION name=cust block=1 words=8\n"
                "OTP REGION name=priv block=3 words=8\n"
                "OTP status error=0\n") == 0);
  assert(g_model.read_calls == 0);

  strcpy(line, "otp probe otp");
  assert(run(line) == 0 && g_model.read_calls == 1 &&
         g_model.last_region == RASPI4B_OTP_OTP &&
         g_model.read_length == 664 && g_model.erased);
  assert(strcmp(g_output,
                "OTP PROBE region=otp bytes=664 nonzero=664 error=0\n") == 0);
  strcpy(line, "otp probe cust");
  assert(run(line) == 0 && g_model.last_region == RASPI4B_OTP_CUSTOMER &&
         g_model.read_length == 32);
  strcpy(line, "otp probe priv");
  assert(run(line) == 0 && g_model.last_region == RASPI4B_OTP_PRIVATE &&
         g_model.read_length == 32);
  strcpy(line, "otp probe secret");
  assert(run(line) == -EINVAL &&
         strcmp(g_output, "OTP usage error=-22\n") == 0);

  g_model.read_error = -EIO;
  strcpy(line, "otp probe cust");
  assert(run(line) == -EIO && g_model.erased &&
         strcmp(g_output, "OTP probe error=-5\n") == 0);
  g_model.read_error = 0;
  g_model.fail_allocation = true;
  strcpy(line, "otp probe priv");
  assert(run(line) == -ENOMEM &&
         strcmp(g_output, "OTP probe error=-12\n") == 0);
  g_model.fail_allocation = false;

  strcpy(line, "otp close");
  assert(run(line) == 0 && !g_model.ready);
  strcpy(line, "otp close");
  assert(run(line) == -ENODEV);
  strcpy(line, "otp unknown");
  assert(run(line) == -EINVAL);
  assert(g_model.read_calls == 4);
  puts("OTP shell command tests passed.");
  return 0;
}
