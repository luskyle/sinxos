/****************************************************************************
 * tests/rng200/test_board.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>
#include "bsp/arm64/raspi4b/src/raspi4b_rng200.h"

static void *blob;
static unsigned int calls;
static unsigned int session_calls;
static int register_error;

const char *fdt_get(void)
{
  return blob;
}

uint32_t fdt_get_size(void)
{
  return fdt_totalsize(blob);
}

int bcm_rng200_register(const char *path, struct bcm_rng200_dev_s *dev)
{
  assert(strcmp(path, "/dev/hwrng0") == 0 && dev->base == 0xfe104000u);
  calls++;
  return register_error;
}

int bcm_rng200_session_initialize(struct bcm_rng200_session_s *session,
                                  uintptr_t base)
{
  assert(session != NULL && base == 0xfe104000u);
  session_calls++;
  return 0;
}

static int node(const char *path)
{
  int offset = fdt_path_offset(blob, path);
  assert(offset >= 0);
  return offset;
}

static void set_reg(uint32_t address, uint32_t size)
{
  fdt32_t reg[] = { cpu_to_fdt32(address), cpu_to_fdt32(size) };
  assert(fdt_setprop(blob, node("/soc/rng@7e104000"), "reg", reg,
                     sizeof(reg)) == 0);
}

int main(int argc, char **argv)
{
  FILE *input;
  long size;
  void *original;
  int compatible_length;

  assert(argc == 2);
  input = fopen(argv[1], "rb");
  assert(input != NULL && fseek(input, 0, SEEK_END) == 0);
  size = ftell(input);
  assert(size > 0);
  rewind(input);
  original = malloc((size_t)size);
  blob = malloc((size_t)size + 4096);
  assert(original != NULL && blob != NULL);
  assert(fread(original, 1, (size_t)size, input) == (size_t)size);
  assert(fclose(input) == 0);
  assert(fdt_open_into(original, blob, (int)size + 4096) == 0);
  free(original);

  set_reg(0x7e104000, 0x28);
  assert(raspi4b_rng200_register() == 0 && calls == 1);
  struct bcm_rng200_session_s session;
  assert(raspi4b_rng200_session_initialize(NULL, blob, fdt_totalsize(blob)) ==
         -EINVAL);
  assert(raspi4b_rng200_session_initialize(&session, blob,
                                           fdt_totalsize(blob)) == 0 &&
         session_calls == 1);

  calls = 0;
  set_reg(0x7e104004, 0x28);
  assert(raspi4b_rng200_register() == -ENODEV && calls == 0);
  assert(raspi4b_rng200_session_initialize(&session, blob,
                                           fdt_totalsize(blob)) == -ENODEV &&
         session_calls == 1);
  set_reg(0x7e104000, 0x24);
  assert(raspi4b_rng200_register() == -ENODEV && calls == 0);
  set_reg(0x7e104000, 0x28);
  assert(fdt_setprop_string(blob, node("/soc"), "status", "disabled") == 0);
  assert(raspi4b_rng200_register() == -ENODEV && calls == 0);
  assert(fdt_delprop(blob, node("/soc"), "status") == 0);

  register_error = -EEXIST;
  assert(raspi4b_rng200_register() == -EEXIST && calls == 1);

  const unsigned char *compatible =
    fdt_getprop(blob, 0, "compatible", &compatible_length);
  unsigned char changed[128];
  assert(compatible != NULL && compatible_length > 1 &&
         compatible_length <= (int)sizeof(changed));
  memset(changed, 'x', (size_t)compatible_length);
  changed[compatible_length - 1] = '\0';
  assert(fdt_setprop_inplace(blob, 0, "compatible", changed,
                             compatible_length) == 0);
  assert(raspi4b_rng200_register() == -ENODEV && calls == 1);
  free(blob);
  puts("RNG200 device-tree validation tests passed.");
  return 0;
}
