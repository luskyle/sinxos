/****************************************************************************
 * tests/clock/test_board.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>

#include "bsp/arm64/raspi4b/src/raspi4b_clock.h"
#include "drivers/clock/bcm2711_cprman.h"
#include "drivers/mailbox/bcm2835_mailbox.h"
#include "sinxos/arch/irq.h"

static unsigned char *fixture;
static unsigned char buffer[16384] __attribute__((aligned(8)));
static unsigned int mailbox_mode;
static unsigned int mailbox_call;

bool up_interrupt_context(void) { return false; }

void up_udelay(unsigned int us)
{
  (void)us;
  assert(0 && "DTB tests must not access a physical gate");
}

int bcm2835_mailbox_property(uintptr_t base, uint32_t bus_address,
                             uint32_t tag, uint32_t *value,
                             unsigned int value_words,
                             unsigned int *response_words)
{
  assert(base == 0xfe00b880u && bus_address == 0xc0100000u &&
         value != NULL && value_words == 2 && response_words != NULL);
  if (mailbox_mode == 1u)
    {
      assert(tag == 0x00030047u && value[0] == FIRMWARE_CLOCK_ARM);
      value[1] = 748000000u;
      *response_words = 2;
      return 0;
    }
  if (mailbox_mode == 2u)
    {
      static const uint32_t tags[] =
        {0x00030004u, 0x00030007u, 0x00030002u, 0x00030007u,
         0x00030004u, 0x00038002u, 0x00030002u};
      static const uint32_t values[] =
        {800000000u, 200000000u, 600000000u, 200000000u,
         800000000u, 700000000u, 700000000u};
      unsigned int n = mailbox_call++;
      assert(n < 7u && tag == tags[n] &&
             value[0] == FIRMWARE_CLOCK_ARM);
      value[1] = values[n];
      *response_words = 2;
      return 0;
    }
  return -ENOSYS;
}

int raspi4b_mailbox_initialize(uintptr_t *base, uint32_t *bus_address)
{
  (void)base;
  (void)bus_address;
  return -ENOSYS;
}

const void *fdt_get(void)
{
  return NULL;
}

unsigned int fdt_get_size(void)
{
  return 0;
}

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
  struct raspi4b_clock_test_result_s result;
  struct firmware_clock_s firmware_provider = { 0 };
  uint32_t actual_hz = 0xdeadbeefu;
  FILE *input;
  long size;

  assert(argc == 2);
  input = fopen(argv[1], "rb");
  assert(input != NULL && fseek(input, 0, SEEK_END) == 0);
  size = ftell(input);
  assert(size > 0 && size <= 4096);
  rewind(input);
  fixture = malloc((size_t)size);
  assert(fixture != NULL);
  assert(fread(fixture, 1, (size_t)size, input) == (size_t)size);
  assert(fclose(input) == 0);
  assert(fdt_check_header(fixture) == 0);

  assert(raspi4b_clock_firmware_measured(FIRMWARE_CLOCK_ARM,
                                         &actual_hz) == -ENODEV);
  assert(raspi4b_clock_firmware_set_rate(FIRMWARE_CLOCK_ARM,
                                         700000000u,
                                         &actual_hz) == -ENODEV);
  assert(raspi4b_clock_firmware_provider(NULL) == -EINVAL);
  assert(raspi4b_clock_firmware_provider(&firmware_provider) == -ENODEV);

  reset_blob();
  assert(raspi4b_clock_discover(buffer, sizeof(buffer),
                                0xfe00b880u, 0xc0100000u) == 0);
  assert(raspi4b_clock_firmware_provider(&firmware_provider) == 0 &&
         firmware_provider.mailbox_base == 0xfe00b880u &&
         firmware_provider.mailbox_bus_address == 0xc0100000u);
  mailbox_mode = 1u;
  assert(raspi4b_clock_firmware_measured(FIRMWARE_CLOCK_ARM,
                                         &actual_hz) == 0 &&
         actual_hz == 748000000u);
  mailbox_mode = 2u;
  mailbox_call = 0;
  actual_hz = 0xdeadbeefu;
  assert(raspi4b_clock_firmware_set_rate(FIRMWARE_CLOCK_ARM,
                                         700000000u, &actual_hz) == 0 &&
         mailbox_call == 7u && actual_hz == 700000000u);
  mailbox_mode = 0;
  {
    struct bcm2711_cprman_s *provider;
    assert(raspi4b_clock_cprman(&provider) == 0);
    provider->fault = true;
    provider->fault_clock = BCM2711_CPRMAN_CLOCK_EMMC;
    provider->saved_ctl = 6;
    provider->saved_div = 0x1000;
    assert(raspi4b_clock_firmware_measured(FIRMWARE_CLOCK_ARM,
                                           &actual_hz) == -EUCLEAN);
    assert(raspi4b_clock_firmware_set_rate(FIRMWARE_CLOCK_ARM,
                                           700000000u,
                                           &actual_hz) == -EUCLEAN);
    assert(raspi4b_clock_firmware_provider(&firmware_provider) == -EUCLEAN);
    assert(raspi4b_clock_discover(NULL, 0, 0, 0) == -EBUSY);
    assert(raspi4b_clock_initialize() == -EBUSY);
    assert(provider->fault && provider->saved_ctl == 6 &&
           provider->saved_div == 0x1000);
    provider->fault = false; /* Synthetic marker only, no hardware touched. */
  }
  assert(raspi4b_clock_discover(NULL, sizeof(buffer),
                                0xfe00b880u, 0xc0100000u) == -EINVAL);
  assert(raspi4b_clock_discover(buffer, sizeof(buffer), 0,
                                0xc0100000u) == -EINVAL);
  assert(raspi4b_clock_selftest(NULL) == -EINVAL);

  reset_blob();
  assert(fdt_setprop_string(buffer, node("/soc/cprman@7e101000"), "status",
                            "disabled") == 0);
  assert(raspi4b_clock_discover(buffer, sizeof(buffer),
                                0xfe00b880u, 0xc0100000u) == -ENODEV);

  reset_blob();
  set_reg("/soc/cprman@7e101000", 0x7e101001u, 0x2000u);
  assert(raspi4b_clock_discover(buffer, sizeof(buffer),
                                0xfe00b880u, 0xc0100000u) == -EINVAL);

  reset_blob();
  set_reg("/soc/cprman@7e101000", 0x7e101000u, 0x1000u);
  assert(raspi4b_clock_discover(buffer, sizeof(buffer),
                                0xfe00b880u, 0xc0100000u) == -EINVAL);

  reset_blob();
  set_u32("/soc/cprman@7e101000", "#clock-cells", 0);
  assert(raspi4b_clock_discover(buffer, sizeof(buffer),
                                0xfe00b880u, 0xc0100000u) == -EINVAL);

  reset_blob();
  set_u32("/soc/cprman@7e101000", "firmware", 0xdeadbeefu);
  assert(raspi4b_clock_discover(buffer, sizeof(buffer),
                                0xfe00b880u, 0xc0100000u) == -EINVAL);

  reset_blob();
  set_u32("/soc/firmware", "mboxes", 0xdeadbeefu);
  assert(raspi4b_clock_discover(buffer, sizeof(buffer),
                                0xfe00b880u, 0xc0100000u) == -EINVAL);

  reset_blob();
  assert(fdt_setprop_string(buffer, node("/soc/firmware/reset"), "status",
                            "disabled") == 0);
  assert(raspi4b_clock_discover(buffer, sizeof(buffer),
                                0xfe00b880u, 0xc0100000u) == -ENODEV);

  reset_blob();
  assert(fdt_delprop(buffer, node("/soc/cprman@7e101000"), "clocks") == 0);
  assert(raspi4b_clock_discover(buffer, sizeof(buffer),
                                0xfe00b880u, 0xc0100000u) == -EINVAL);

  reset_blob();
  assert(fdt_delprop(buffer, node("/clk-osc"), "clock-frequency") == 0);
  assert(raspi4b_clock_discover(buffer, sizeof(buffer),
                                0xfe00b880u, 0xc0100000u) == -ENOENT);

  reset_blob();
  assert(fdt_delprop(buffer, node("/clk-osc"), "#clock-cells") == 0);
  assert(raspi4b_clock_discover(buffer, sizeof(buffer),
                                0xfe00b880u, 0xc0100000u) == -ENOENT);

  reset_blob();
  {
    uint32_t clocks[] = { cpu_to_fdt32(0xdeadbeefu) };
    assert(fdt_setprop(buffer, node("/soc/cprman@7e101000"), "clocks",
                       clocks, sizeof(clocks)) == 0);
  }
  assert(raspi4b_clock_discover(buffer, sizeof(buffer),
                                0xfe00b880u, 0xc0100000u) < 0);

  reset_blob();
  set_u32("/clk-osc", "clock-frequency", 0);
  assert(raspi4b_clock_discover(buffer, sizeof(buffer),
                                0xfe00b880u, 0xc0100000u) == -EINVAL);

  reset_blob();
  set_u32("/soc/firmware/clocks", "#clock-cells", 0);
  assert(raspi4b_clock_discover(buffer, sizeof(buffer),
                                0xfe00b880u, 0xc0100000u) == -EINVAL);

  (void)result;
  free(fixture);
  puts("Clock board discovery tests passed.");
  return 0;
}
