/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_firmware_test.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>
#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "drivers/clock/bcm2711_cprman.h"
#include "raspi4b_bt_device.h"
#include "raspi4b_bt_firmware_resources.h"
#include "raspi4b_bt_firmware_test.h"
#include "raspi4b_bt_hci.h"
#include "raspi4b_clock.h"

static struct raspi4b_bt_device_s g_device;
static struct raspi4b_bt_hci_s g_hci;

static void diagnostic_delay(void *context, uint32_t microseconds)
{
  (void)context;
  up_udelay(microseconds);
}

static int current_parent_hz(uint32_t *parent_hz)
{
  struct bcm2711_cprman_s *cprman;
  struct bcm2711_cprman_clock_info_s info;
  int ret = raspi4b_clock_cprman(&cprman);
  if (ret == 0)
    {
      ret = bcm2711_cprman_get_clock(cprman, BCM2711_CPRMAN_CLOCK_VPU,
                                      &info);
    }
  if (ret == 0 && (!info.enabled || info.rate_hz == 0 ||
                   info.rate_hz > UINT32_MAX))
    {
      ret = -ENODATA;
    }
  if (ret == 0)
    {
      *parent_hz = (uint32_t)info.rate_hz;
    }
  return ret;
}

int raspi4b_bt_firmware_test_run(
  struct raspi4b_bt_firmware_test_result_s *result)
{
  if (result == NULL)
    {
      return -EINVAL;
    }
  memset(result, 0, sizeof(*result));
  int ret = current_parent_hz(&result->parent_hz);
  if (ret < 0)
    {
      result->error = ret;
      result->restored = true;
      return ret;
    }

  ret = raspi4b_bt_device_initialize_board(&g_device, result->parent_hz);
  if (ret < 0)
    {
      result->error = ret;
      result->retained = g_device.identity != NULL;
      result->restored = !result->retained;
      return ret;
    }
  ret = raspi4b_bt_hci_initialize(&g_hci, &g_device);
  if (ret < 0)
    {
      int cleanup = raspi4b_bt_device_recover_close(&g_device);
      result->error = cleanup < 0 ? -EUCLEAN : ret;
      result->retained = g_device.identity != NULL || g_hci.identity != NULL;
      result->restored = !result->retained;
      return result->error;
    }

  struct hci_bcm_bringup_config_s config =
  {
    .patch = g_raspi4b_bt_firmware_resource.hcd,
    .patch_size = g_raspi4b_bt_firmware_resource.hcd_size,
    .patch_model = g_raspi4b_bt_firmware_resource.model,
    .max_commands = g_raspi4b_bt_firmware_resource.commands,
    .command_timeout_us = 1000000u,
    .delay_us = diagnostic_delay
  };
  struct hci_bcm_bringup_result_s bringup;
  ret = hci_bcm_bringup(&g_hci.transport, &config, &bringup);
  if (ret == 0)
    {
      result->model = bringup.model;
      result->patch_commands = bringup.patch_commands;
      result->before = bringup.before;
      result->after = bringup.after;
      result->bd_addr = bringup.bd_addr;
      int cleanup = raspi4b_bt_hci_close(&g_hci);
      int close_error = cleanup;
      if (cleanup < 0)
        {
          cleanup = raspi4b_bt_hci_recover_close(&g_hci);
        }
      result->retained = g_device.identity != NULL || g_hci.identity != NULL;
      result->restored = !result->retained;
      result->error = cleanup < 0 ? -EUCLEAN :
        close_error < 0 ? close_error : 0;
      return result->error;
    }

  int cleanup = raspi4b_bt_hci_recover_close(&g_hci);
  result->error = cleanup < 0 ? -EUCLEAN : ret;
  result->retained = g_device.identity != NULL || g_hci.identity != NULL;
  result->restored = !result->retained;
  return result->error;
}
