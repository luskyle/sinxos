/****************************************************************************
 * tests/sdio/test_board.c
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

#include "bsp/arm64/raspi4b/src/raspi4b_sdio.h"

void up_udelay(unsigned int microseconds)
{
  (void)microseconds;
}

static unsigned char *fixture;
static unsigned char buffer[16384] __attribute__((aligned(8)));

static int node(const char *path)
{
  int result = fdt_path_offset(buffer, path);
  assert(result >= 0);
  return result;
}

static void reset_blob(void)
{
  assert(fdt_open_into(fixture, buffer, sizeof(buffer)) == 0);
}

static void set_u32(const char *path, const char *name, uint32_t value)
{
  fdt32_t cell = cpu_to_fdt32(value);
  assert(fdt_setprop(buffer, node(path), name, &cell, sizeof(cell)) == 0);
}

static void set_reg(const char *path, uint32_t address, uint32_t size)
{
  uint32_t cells[] = { cpu_to_fdt32(address), cpu_to_fdt32(size) };
  assert(fdt_setprop(buffer, node(path), "reg", cells,
                     sizeof(cells)) == 0);
}

int main(int argc, char **argv)
{
  struct raspi4b_sdio_resources_s resources;
  FILE *input;
  long size;

  assert(argc == 2);
  input = fopen(argv[1], "rb");
  assert(input != NULL && fseek(input, 0, SEEK_END) == 0);
  size = ftell(input);
  assert(size > 0 && size <= 8192);
  rewind(input);
  fixture = malloc((size_t)size);
  assert(fixture != NULL);
  assert(fread(fixture, 1, (size_t)size, input) == (size_t)size);
  assert(fclose(input) == 0);
  assert(fdt_check_header(fixture) == 0);

  reset_blob();
  assert(raspi4b_sdio_discover(buffer, sizeof(buffer), &resources) == 0);
  assert(resources.address == 0xfe300000u);
  assert(resources.size == 0x100u);
  assert(resources.irq == 158u && resources.irq_flags == 4u);
  assert(resources.clock_id == 28u);
  assert(resources.dma_channel == 11u);

  assert(raspi4b_sdio_discover(NULL, sizeof(buffer), &resources) == -EINVAL);
  assert(raspi4b_sdio_discover(buffer, sizeof(buffer), NULL) == -EINVAL);

  reset_blob();
  assert(fdt_setprop_string(buffer, node("/soc/mmcnr@7e300000"),
                            "status", "disabled") == 0);
  assert(raspi4b_sdio_discover(buffer, sizeof(buffer), &resources) ==
         -ENODEV);

  reset_blob();
  set_reg("/soc/mmcnr@7e300000", 0x7e300001u, 0x100u);
  assert(raspi4b_sdio_discover(buffer, sizeof(buffer), &resources) ==
         -EINVAL);

  reset_blob();
  set_reg("/soc/mmcnr@7e300000", 0x7e300000u, 0x200u);
  assert(raspi4b_sdio_discover(buffer, sizeof(buffer), &resources) ==
         -EINVAL);

  reset_blob();
  {
    uint32_t cells[] = { cpu_to_fdt32(0), cpu_to_fdt32(0x7f),
                         cpu_to_fdt32(4) };
    assert(fdt_setprop(buffer, node("/soc/mmcnr@7e300000"), "interrupts",
                       cells, sizeof(cells)) == 0);
  }
  assert(raspi4b_sdio_discover(buffer, sizeof(buffer), &resources) ==
         -EINVAL);

  reset_blob();
  assert(fdt_delprop(buffer, node("/soc/mmcnr@7e300000"),
                     "non-removable") == 0);
  assert(raspi4b_sdio_discover(buffer, sizeof(buffer), &resources) ==
         -EINVAL);

  reset_blob();
  set_u32("/soc/mmcnr@7e300000", "bus-width", 1);
  assert(raspi4b_sdio_discover(buffer, sizeof(buffer), &resources) ==
         -EINVAL);

  reset_blob();
  {
    uint32_t clocks[] = { cpu_to_fdt32(0xdeadbeefu), cpu_to_fdt32(28) };
    assert(fdt_setprop(buffer, node("/soc/mmcnr@7e300000"), "clocks",
                       clocks, sizeof(clocks)) == 0);
  }
  assert(raspi4b_sdio_discover(buffer, sizeof(buffer), &resources) < 0);

  reset_blob();
  set_u32("/soc/pinctrl@7e200000/sdio_pins", "brcm,function", 4);
  assert(raspi4b_sdio_discover(buffer, sizeof(buffer), &resources) ==
         -EINVAL);

  reset_blob();
  {
    uint32_t dmas[] = { cpu_to_fdt32(0xdeadbeefu), cpu_to_fdt32(11) };
    assert(fdt_setprop(buffer, node("/soc/mmcnr@7e300000"), "dmas",
                       dmas, sizeof(dmas)) == 0);
  }
  assert(raspi4b_sdio_discover(buffer, sizeof(buffer), &resources) < 0);

  free(fixture);
  puts("SDIO board discovery tests passed.");
  return 0;
}
