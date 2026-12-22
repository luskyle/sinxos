/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_v3d_native.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/errno.h"
#include "sinxos/stddef.h"
#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/libs/fdt.h"

#include "drivers/power/raspi_firmware_power.h"

#include "raspi4b_clock.h"
#include "raspi4b_pm.h"
#include "raspi4b_v3d.h"

static struct raspi4b_v3d_probe_result_s g_v3d_result;
static bool g_v3d_present;
static int g_v3d_error = -ENOENT;

struct raspi4b_v3d_native_context_s
{
  struct raspi_firmware_power_s *power;
  struct firmware_clock_s clock;
};

static int v3d_native_power_state(void *context, unsigned int domain,
                                  bool *on, bool *exists)
{
  struct raspi4b_v3d_native_context_s *native = context;

  return raspi_firmware_power_get_state(native->power, domain, on, exists);
}

static int v3d_native_clock_state(void *context, unsigned int clock_id,
                                  bool *enabled)
{
  struct raspi4b_v3d_native_context_s *native = context;

  return firmware_clock_get_state(&native->clock, clock_id, enabled);
}

static int v3d_native_read32(void *context, uintptr_t base, uint32_t offset,
                             uint32_t *value)
{
  uintptr_t address;

  (void)context;
  if (value == NULL || offset > RASPI4B_V3D_WINDOW_SIZE - sizeof(*value) ||
      (base != RASPI4B_V3D_HUB_ADDRESS &&
       base != RASPI4B_V3D_CORE0_ADDRESS) ||
      base < CONFIG_DEVICEIO_BASEADDR ||
      base - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      RASPI4B_V3D_WINDOW_SIZE >
        CONFIG_DEVICEIO_SIZE - (base - CONFIG_DEVICEIO_BASEADDR))
    {
      return -EINVAL;
    }

  address = base + offset;
  if ((address & 3u) != 0)
    {
      return -EINVAL;
    }

  *value = getreg32(address);
  return 0;
}

int raspi4b_v3d_probe_native(struct raspi4b_v3d_probe_result_s *result)
{
  static const struct raspi4b_v3d_ops_s ops =
    {
      .power_state = v3d_native_power_state,
      .clock_state = v3d_native_clock_state,
      .read32 = v3d_native_read32
    };
  struct raspi4b_v3d_resources_s resources;
  struct raspi4b_v3d_native_context_s context;
  int ret;

  ret = raspi4b_v3d_resources_discover(fdt_get(), fdt_get_size(),
                                       &resources);
  if (ret < 0)
    {
      return ret;
    }

  context.power = raspi4b_pm_firmware_power();
  if (context.power == NULL)
    {
      return -ENODEV;
    }
  ret = raspi4b_clock_firmware_provider(&context.clock);
  if (ret < 0)
    {
      return ret;
    }

  return raspi4b_v3d_probe(&resources, &ops, &context, result);
}

int raspi4b_v3d_initialize(void)
{
  struct raspi4b_v3d_probe_result_s result;
  int ret;

  ret = raspi4b_v3d_probe_native(&result);
  if (ret == -ENODEV)
    {
      g_v3d_present = false;
      g_v3d_error = -ENODEV;
      return 0;
    }
  if (ret < 0)
    {
      g_v3d_present = false;
      g_v3d_error = ret;
      return ret;
    }

  g_v3d_result = result;
  g_v3d_present = true;
  g_v3d_error = 0;
  return 0;
}

int raspi4b_v3d_get_identity(struct raspi4b_v3d_probe_result_s *result)
{
  if (result == NULL)
    {
      return -EINVAL;
    }
  if (!g_v3d_present)
    {
      return g_v3d_error;
    }

  *result = g_v3d_result;
  return 0;
}
