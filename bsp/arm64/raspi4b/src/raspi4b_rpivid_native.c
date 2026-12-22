/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_native.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "drivers/clock/firmware_clock.h"

#include "raspi4b_clock.h"
#include "raspi4b_rpivid.h"

#define RPIVID_RPI_VERSION 0x3cu

static int rpivid_native_clock_state(void *context, unsigned int clock_id,
                                     bool *enabled)
{
  struct firmware_clock_s *clock = context;
  int ret;

  if (clock == NULL || clock_id != RASPI4B_RPIVID_CLOCK_ID)
    {
      return -EINVAL;
    }
  ret = firmware_clock_get_state(clock, clock_id, enabled);
  return ret > 0 ? -EIO : ret;
}

static int rpivid_native_read32(void *context, uintptr_t base,
                                uint32_t offset, uint32_t *value)
{
  uintptr_t address;

  (void)context;
  if (value == NULL ||
      !((base == RASPI4B_RPIVID_INTC_ADDRESS && offset == 0) ||
        (base == RASPI4B_RPIVID_HEVC_ADDRESS && offset == RPIVID_RPI_VERSION)) ||
      base < CONFIG_DEVICEIO_BASEADDR ||
      base - CONFIG_DEVICEIO_BASEADDR >=
        CONFIG_DEVICEIO_SIZE - sizeof(uint32_t))
    {
      return -EINVAL;
    }
  address = base + offset;
  if ((address & 3u) != 0 || address - CONFIG_DEVICEIO_BASEADDR >
      CONFIG_DEVICEIO_SIZE - sizeof(uint32_t))
    {
      return -EINVAL;
    }
  *value = getreg32(address);
  return 0;
}

int raspi4b_rpivid_probe_native(
  struct raspi4b_rpivid_probe_result_s *result)
{
  static const struct raspi4b_rpivid_ops_s ops =
    {
      .clock_state = rpivid_native_clock_state,
      .read32 = rpivid_native_read32
    };
  struct raspi4b_rpivid_resources_s resources;
  struct firmware_clock_s clock;
  int ret;

  ret = raspi4b_rpivid_resources_discover(fdt_get(), fdt_get_size(),
                                          &resources);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_clock_firmware_provider(&clock);
  if (ret < 0)
    {
      return ret;
    }
  return raspi4b_rpivid_probe(&resources, &ops, &clock, result);
}

int raspi4b_rpivid_selftest(
  struct raspi4b_rpivid_probe_result_s *result)
{
  if (result == NULL)
    {
      return -EINVAL;
    }
  memset(result, 0, sizeof(*result));
  return raspi4b_rpivid_probe_native(result);
}
