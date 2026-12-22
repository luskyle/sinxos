/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_dsi.h"

#define BASE UINT32_C(0x7e700000)
#define REGS 0x90u

static uint32_t g_regs[REGS / sizeof(uint32_t)];
static unsigned int g_reads;
static unsigned int g_writes;
static unsigned int g_delays;
static unsigned int g_fail_write;
static unsigned int g_corrupt_after_write;
static uint32_t g_corrupt_offset;
static uint32_t g_complete_mask;
static uint32_t g_intstat_offset;
static uint32_t g_rx_offset;
static uint32_t g_rx_header;
static uint32_t g_transfer_error;
static bool g_transfer_armed;

static int mock_read(void *context, uintptr_t base, uint32_t offset,
                     uint32_t *value)
{
  assert(context == (void *)0x1234 && base == BASE &&
         (offset & 3u) == 0 && offset + 4u <= sizeof(g_regs));
  g_reads++;
  if (g_transfer_armed && offset == g_intstat_offset)
    {
      *value = g_transfer_error != 0u ? g_transfer_error : g_complete_mask;
      g_transfer_armed = false;
      return 0;
    }
  if (g_rx_header != 0u && offset == g_rx_offset)
    {
      *value = g_rx_header;
      return 0;
    }
  *value = g_regs[offset / 4u];
  if (g_corrupt_offset != 0u && g_corrupt_offset == offset)
    {
      g_corrupt_offset = 0;
      *value ^= 1u;
    }
  return 0;
}

static int mock_write(void *context, uintptr_t base, uint32_t offset,
                      uint32_t value)
{
  assert(context == (void *)0x1234 && base == BASE &&
         (offset & 3u) == 0 && offset + 4u <= sizeof(g_regs));
  g_writes++;
  if (g_fail_write != 0 && g_writes == g_fail_write)
    {
      return -EIO;
    }
  g_regs[offset / 4u] = value;
  if (offset == 0x04u && (value & 1u) != 0u)
    {
      g_transfer_armed = true;
    }
  if (g_corrupt_after_write != 0 && g_writes == g_corrupt_after_write)
    {
      g_corrupt_offset = offset;
    }
  return 0;
}

static void mock_barrier(void *context)
{
  assert(context == (void *)0x1234);
}

static int mock_delay(void *context, unsigned int microseconds)
{
  assert(context == (void *)0x1234 &&
         (microseconds == 1u || microseconds == 1000u));
  g_delays++;
  return 0;
}

static void reset_model(void)
{
  memset(g_regs, 0, sizeof(g_regs));
  g_reads = 0;
  g_writes = 0;
  g_delays = 0;
  g_fail_write = 0;
  g_corrupt_after_write = 0;
  g_corrupt_offset = 0;
  g_complete_mask = UINT32_C(1) << 23;
  g_intstat_offset = 0x24u;
  g_rx_offset = 0x0cu;
  g_rx_header = 0;
  g_transfer_error = 0;
  g_transfer_armed = false;
}

int main(void)
{
  struct bcm2711_dsi_ops_s ops =
    { mock_read, mock_write, mock_barrier, mock_delay, (void *)0x1234 };
  struct bcm2711_dsi_config_s config =
    { BCM2711_DSI0, BCM2711_DSI_FORMAT_RGB888, 4u, false };
  struct bcm2711_dsi_config_s bad_config;
  struct bcm2711_dsi_s dsi = { 0 };
  struct bcm2711_dsi_status_s status;

  reset_model();
  assert(bcm2711_dsi_initialize(NULL, &ops, BASE, &config) == -EINVAL);
  assert(bcm2711_dsi_initialize(&dsi, NULL, BASE, &config) == -EINVAL);
  assert(bcm2711_dsi_initialize(&dsi, &ops, 0, &config) == -EINVAL);
  assert(bcm2711_dsi_initialize(&dsi, &ops, BASE + 1u, &config) == -EINVAL);
  assert(bcm2711_dsi_initialize(&dsi, &ops, BASE, NULL) == -EINVAL);
  bad_config = config;
  bad_config.lanes = 0;
  assert(bcm2711_dsi_initialize(&dsi, &ops, BASE, &bad_config) == -EINVAL);
  bad_config = config;
  bad_config.lanes = 5;
  assert(bcm2711_dsi_initialize(&dsi, &ops, BASE, &bad_config) == -EINVAL);
  bad_config = config;
  bad_config.format = BCM2711_DSI_FORMAT_RGB565;
  bad_config.lanes = 3;
  assert(bcm2711_dsi_initialize(&dsi, &ops, BASE, &bad_config) == -EINVAL);
  assert(g_writes == 0u && dsi.identity == NULL);

  assert(bcm2711_dsi_initialize(&dsi, &ops, BASE, &config) == 0);
  assert(dsi.identity == &dsi && dsi.ready && dsi.divider == 6u &&
         g_writes == 0u && g_reads == 0u);
  assert(bcm2711_dsi_initialize(&dsi, &ops, BASE, &config) == -EINVAL);
  assert(bcm2711_dsi_get_status(&dsi, &status) == 0 &&
         status.ready && !status.identified && !status.active &&
         status.divider == 6u && status.identity == 0u);
  assert(bcm2711_dsi_start(&dsi, 500000000u) == -ENODEV);

  g_regs[0x74u / 4u] = UINT32_MAX;
  assert(bcm2711_dsi_identify(&dsi) == -EIO && dsi.fault);
  assert(bcm2711_dsi_recover_close(&dsi) == 0 && !dsi.fault);
  g_regs[0x74u / 4u] = 0;
  assert(bcm2711_dsi_identify(&dsi) == -ENODEV && dsi.fault);
  assert(bcm2711_dsi_recover_close(&dsi) == 0 && !dsi.fault);
  g_regs[0x74u / 4u] = BCM2711_DSI_ID_VALUE;
  assert(bcm2711_dsi_identify(&dsi) == 0 && dsi.identified &&
         dsi.identity_value == BCM2711_DSI_ID_VALUE);
  assert(bcm2711_dsi_start(&dsi, 0u) == -EINVAL &&
         !dsi.active && !dsi.fault && g_writes == 0u);

  g_reads = g_writes = g_delays = 0;
  assert(bcm2711_dsi_start(&dsi, 500000000u) == 0);
  assert(dsi.active && !dsi.fault && dsi.hs_clock_hz == 500000000u &&
         g_delays == 1u && g_writes >= 20u);
  assert(g_regs[0x44u / 4u] ==
         (264u << 18) + (8u << 9) + 40u);
  assert(g_regs[0x48u / 4u] == (64u << 9) + 112u);
  assert(g_regs[0x4cu / 4u] == 1000000u);
  assert(g_regs[0x50u / 4u] ==
         (104u << 18) + (112u << 9) + 48u);
  assert(g_regs[0x54u / 4u] == (64u << 9) + 64u);
  assert(g_regs[0x58u / 4u] == 5000000u);
  assert(g_regs[0x5cu / 4u] ==
         (30u << 24) + (6u << 16) + (24u << 8) + 6u);
  assert(g_regs[0x60u / 4u] == 100000u);
  assert(g_regs[0x40u / 4u] ==
         (5u << 12) + (1u << 10) + (1u << 8) +
         (1u << 4) + 1u);
  assert(g_regs[0x64u / 4u] == 0x77u);
  assert(g_regs[0x68u / 4u] == 0x666u);
  assert(g_regs[0x00u / 4u] == 0x2a01u);
  assert(g_regs[0x18u / 4u] ==
         (6u << 13) + (2u << 11) + (1u << 4) + (3u << 2) + 1u);

  uint8_t parameters[20];
  uint8_t one_parameter = 0x0au;
  uint8_t response[2] = { 0, 0 };
  for (unsigned int index = 0; index < sizeof(parameters); index++)
    {
      parameters[index] = (uint8_t)index;
    }
  assert(bcm2711_dsi_dcs_write(&dsi, 0, false, 0x11u, NULL, 0u) == 0);
  assert(g_regs[0x08u / 4u] == 0x1105u &&
         g_regs[0x04u / 4u] == 0x401u);
  assert(bcm2711_dsi_dcs_write(&dsi, 0, true, 0x36u,
                               &one_parameter, 1u) == 0);
  assert(g_regs[0x08u / 4u] == 0x0a3615u &&
         g_regs[0x04u / 4u] == 0x409u);
  assert(bcm2711_dsi_dcs_write(&dsi, 0, false, 0x2cu, parameters, 20u) == 0);
  assert(g_regs[0x08u / 4u] == 0x01001539u &&
         g_regs[0x04u / 4u] == 0x605u &&
         g_regs[0x14u / 4u] == 0x2cu &&
         g_regs[0x20u / 4u] == 0x13121110u);

  g_rx_header = 0x00bbaa5cu;
  g_complete_mask = UINT32_C(1) << 22;
  assert(bcm2711_dsi_dcs_read(&dsi, 1, false, 0x0au,
                              response, 2u) == 0);
  assert(response[0] == 0xaau && response[1] == 0xbbu &&
         g_regs[0x08u / 4u] == 0x00000a54u &&
         g_regs[0x04u / 4u] == 0x411u);
  g_complete_mask = UINT32_C(1) << 23;
  g_rx_header = (UINT32_C(1) << 24) | 0x5cu;
  assert(bcm2711_dsi_dcs_read(&dsi, 1, false, 0x0au,
                              response, 1u) == -ENXIO &&
         dsi.active && !dsi.fault && dsi.last_error == -ENXIO &&
         g_regs[0x04u / 4u] == 0u &&
         g_regs[0x28u / 4u] == 0x7f8u);
  g_rx_header = 0;
  g_transfer_error = UINT32_C(1) << 7;
  assert(bcm2711_dsi_dcs_write(&dsi, 0, false, 0x11u, NULL, 0u) ==
         -ETIMEDOUT && !dsi.fault && dsi.last_error == -ETIMEDOUT);
  g_transfer_error = 0;
  assert(bcm2711_dsi_dcs_write(&dsi, 4, false, 0x11u, NULL, 0u) ==
         -EINVAL);
  assert(bcm2711_dsi_dcs_read(&dsi, 0, false, 0x0au, NULL, 1u) ==
         -EINVAL);

  assert(bcm2711_dsi_start(&dsi, 500000000u) == -EBUSY);
  assert(bcm2711_dsi_get_status(&dsi, &status) == 0 &&
         status.identified && status.active && !status.fault &&
         status.identity == BCM2711_DSI_ID_VALUE &&
         status.hs_clock_hz == 500000000u);
  assert(bcm2711_dsi_uninitialize(&dsi) == -EBUSY);
  assert(bcm2711_dsi_stop(&dsi) == 0 && !dsi.active &&
         dsi.hs_clock_hz == 0u &&
         (g_regs[0x18u / 4u] & 1u) == 0u &&
         (g_regs[0x00u / 4u] & 1u) == 0u &&
         (g_regs[0x40u / 4u] & 0x1111u) == 0u);
  assert(bcm2711_dsi_stop(&dsi) == -ENODEV);
  assert(bcm2711_dsi_uninitialize(&dsi) == 0 && dsi.identity == NULL);

  /* A verified write failure retains active FAULT and recover quiesces. */
  assert(bcm2711_dsi_initialize(&dsi, &ops, BASE, &config) == 0);
  g_regs[0x74u / 4u] = BCM2711_DSI_ID_VALUE;
  assert(bcm2711_dsi_identify(&dsi) == 0);
  g_fail_write = g_writes + 8u;
  assert(bcm2711_dsi_start(&dsi, 500000000u) == -EIO);
  assert(dsi.active && dsi.fault && dsi.last_error == -EIO);
  assert(bcm2711_dsi_uninitialize(&dsi) == -EUCLEAN);
  g_fail_write = 0;
  assert(bcm2711_dsi_recover_close(&dsi) == 0 &&
         !dsi.active && !dsi.fault &&
         (g_regs[0x18u / 4u] & 1u) == 0u);
  assert(bcm2711_dsi_uninitialize(&dsi) == 0);

  /* Readback corruption is distinct from a failed MMIO write. */
  assert(bcm2711_dsi_initialize(&dsi, &ops, BASE, &config) == 0);
  g_regs[0x74u / 4u] = BCM2711_DSI_ID_VALUE;
  assert(bcm2711_dsi_identify(&dsi) == 0);
  g_corrupt_after_write = g_writes + 6u;
  assert(bcm2711_dsi_start(&dsi, 500000000u) == -EUCLEAN);
  assert(dsi.fault && dsi.active && g_corrupt_offset == 0u);
  assert(bcm2711_dsi_recover_close(&dsi) == 0 && !dsi.fault);
  assert(bcm2711_dsi_uninitialize(&dsi) == 0);

  /* DSI1 uses its distinct offsets, AFEC layout and noncontinuous clock. */
  config = (struct bcm2711_dsi_config_s)
    {BCM2711_DSI1, BCM2711_DSI_FORMAT_RGB666, 3u, true};
  assert(bcm2711_dsi_initialize(&dsi, &ops, BASE, &config) == 0 &&
         dsi.divider == 8u);
  g_regs[0x8cu / 4u] = BCM2711_DSI_ID_VALUE;
  assert(bcm2711_dsi_identify(&dsi) == 0);
  assert(bcm2711_dsi_start(&dsi, 500000000u) == 0 &&
         g_regs[0x70u / 4u] ==
           (6u << 29) + (6u << 26) + (6u << 23) + (6u << 20) +
           (6u << 17) + (1u << 8) + 0x77u &&
         g_regs[0x74u / 4u] == 0u &&
         g_regs[0x4cu / 4u] ==
           (5u << 20) + (1u << 16) + (1u << 8) + (1u << 4) + 1u &&
         g_regs[0x28u / 4u] ==
           (8u << 13) + (2u << 11) + (1u << 4) + (2u << 2) + 1u);
  g_complete_mask = UINT32_C(1) << 1;
  g_intstat_offset = 0x30u;
  g_rx_offset = 0x14u;
  assert(bcm2711_dsi_dcs_write(&dsi, 2, false, 0x11u, NULL, 0u) == 0);
  assert(g_regs[0x08u / 4u] == 0x1185u &&
         g_regs[0x04u / 4u] == 0x401u &&
         g_regs[0x34u / 4u] == 0x3fc0u);
  g_complete_mask = UINT32_C(1) << 21;
  g_rx_header = 0x00efdd1cu;
  assert(bcm2711_dsi_dcs_read(&dsi, 0, false, 0xdau,
                              response, 2u) == 0);
  assert(response[0] == 0xddu && response[1] == 0xefu &&
         g_regs[0x08u / 4u] == 0x0000da14u &&
         g_regs[0x04u / 4u] == 0x411u &&
         g_regs[0x34u / 4u] == 0x3fc0u);
  g_rx_header = 0;
  assert(bcm2711_dsi_stop(&dsi) == 0 &&
         (g_regs[0x28u / 4u] & 1u) == 0u);
  assert(bcm2711_dsi_uninitialize(&dsi) == 0);

  puts("BCM2711 DSI controller tests passed.");
  return 0;
}
