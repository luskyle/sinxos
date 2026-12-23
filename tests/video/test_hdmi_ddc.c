/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_hdmi_ddc.h"

static uint32_t g_regs[0x300 / 4u];
static bool g_complete;
static bool g_complete_on_read;
static bool g_timeout;
static bool g_stuck;
static bool g_nack;
static int g_fail_at;
static unsigned int g_writes;
static uint32_t g_pointer;
static uint32_t g_segment;
static bool g_auto_released;
static bool g_segment_written;
static uint8_t g_segment_value;
static uint8_t g_last_address;
static uint32_t g_last_data;
static uint32_t g_current_data;
static bool g_current_data_valid;
static uint8_t g_block[128];
static uint64_t g_now;

static int mock_read(void *context, uint32_t offset, uint32_t *value)
{
  (void)context;
  assert((offset & 3u) == 0u && offset < 0x300u);
  if (offset == 0x2cu && g_timeout)
    {
      *value = 0u;
    }
  else if (offset == 0x2cu && g_stuck)
    {
      *value = 2u;
    }
  else if (offset == 0x2cu && g_complete)
    {
      if (g_complete_on_read)
        {
          g_complete_on_read = false;
          *value = g_nack ? 6u : 2u;
        }
      else
        {
          g_complete_on_read = true;
          *value = g_regs[offset / 4u];
        }
    }
  else
    {
      *value = g_regs[offset / 4u];
    }
  return 0;
}

static int mock_write(void *context, uint32_t offset, uint32_t value)
{
  (void)context;
  g_writes++;
  assert((offset & 3u) == 0u && offset < 0x300u);
  if ((int)g_writes == g_fail_at)
    {
      return -EIO;
    }
  g_regs[offset / 4u] = value;
  if (offset == 0x00u)
    {
      g_last_address = (uint8_t)value;
    }
  if (offset == 0x04u)
    {
      g_last_data = value;
      g_current_data = value;
      g_current_data_valid = true;
    }
  if (offset == 0x26cu && (value & 2u) != 0u)
    {
      g_auto_released = true;
    }
  if (offset == 0x2cu && (value & 1u) != 0u &&
      g_last_address == (0x30u << 1) && g_current_data_valid)
    {
      g_segment_written = true;
      g_segment_value = (uint8_t)(g_current_data & 0xffu);
    }
  if (offset == 0x2cu && (value & 1u) != 0u)
    {
      uint32_t count = g_regs[0x24u / 4u];
      if ((g_regs[0x28u / 4u] & 1u) != 0u)
        {
          for (unsigned int word = 0; word < 8u; word++)
            {
              uint32_t data = 0u;
              for (unsigned int byte = 0; byte < 4u; byte++)
                {
                  unsigned int position =
                    g_pointer + word * 4u + byte;
                  uint8_t item = position < 128u ?
                    g_block[position] : 0u;
                  data |= (uint32_t)item << (byte * 8u);
                }
              g_regs[0x30u / 4u + word] = data;
            }
          g_pointer += count;
          g_segment = count;
        }
      else
        {
          g_pointer = 0u;
          g_segment = 0u;
        }
      g_complete = !g_timeout;
      g_complete_on_read = false;
      g_current_data_valid = false;
    }
  else if (offset == 0x2cu)
    {
      g_complete = false;
    }
  return 0;
}

static void mock_barrier(void *context)
{
  (void)context;
}

static uint64_t mock_now(void *context)
{
  (void)context;
  return g_now;
}

static void mock_relax(void *context)
{
  (void)context;
  g_now += 1000u;
}

static struct bcm2711_hdmi_ddc_ops_s ops(void)
{
  return (struct bcm2711_hdmi_ddc_ops_s)
  { mock_read, mock_write, mock_barrier, mock_now, mock_relax, NULL };
}

static void reset(void)
{
  memset(g_regs, 0, sizeof(g_regs));
  g_regs[0x08u / 4u] = 0x20u;
  g_complete = false;
  g_complete_on_read = false;
  g_timeout = false;
  g_stuck = false;
  g_nack = false;
  g_fail_at = 0;
  g_writes = 0u;
  g_pointer = 0u;
  g_segment = 0u;
  g_auto_released = false;
  g_segment_written = false;
  g_segment_value = 0u;
  g_last_address = 0u;
  g_last_data = 0u;
  g_current_data = 0u;
  g_current_data_valid = false;
  g_now = 1u;
  for (unsigned int i = 0; i < 128u; i++)
    {
      g_block[i] = (uint8_t)i;
    }
}

int main(void)
{
  struct bcm2711_hdmi_ddc_s ddc;
  struct bcm2711_hdmi_ddc_ops_s op = ops();
  uint8_t block[BCM2711_HDMI_DDC_MAX_BLOCK];

  reset();
  memset(&ddc, 0, sizeof(ddc));
  assert(bcm2711_hdmi_ddc_initialize(NULL, &op, 64u) == -EINVAL);
  assert(bcm2711_hdmi_ddc_initialize(&ddc, NULL, 64u) == -EINVAL);
  assert(bcm2711_hdmi_ddc_initialize(&ddc, &op, 0u) == -EINVAL);
  assert(bcm2711_hdmi_ddc_initialize(&ddc, &op, 64u) == 0);
  assert(bcm2711_hdmi_ddc_read_edid_block(&ddc, 1u, block) == 0);
  assert(g_pointer == 128u && g_segment == 32u &&
         block[0] == 0u && block[1] == 1u &&
         block[127] == 127u);
  assert(g_auto_released);
  assert(!ddc.fault && !ddc.active);
  assert(bcm2711_hdmi_ddc_uninitialize(&ddc) == 0);

  reset();
  memset(&ddc, 0, sizeof(ddc));
  assert(bcm2711_hdmi_ddc_initialize(&ddc, &op, 64u) == 0);
  g_stuck = true;
  assert(bcm2711_hdmi_ddc_read_edid_block(&ddc, 0u, block) ==
         -ETIMEDOUT);
  assert(ddc.fault);
  g_stuck = false;
  assert(bcm2711_hdmi_ddc_recover_close(&ddc) == 0);
  assert(!ddc.fault);
  assert(bcm2711_hdmi_ddc_uninitialize(&ddc) == 0);

  reset();
  memset(&ddc, 0, sizeof(ddc));
  assert(bcm2711_hdmi_ddc_initialize(&ddc, &op, 64u) == 0);
  assert(bcm2711_hdmi_ddc_read_edid_block(&ddc, 2u, block) == 0);
  assert(g_segment_written && g_segment_value == 1u &&
         block[0] == 0u && block[127] == 127u);
  assert(bcm2711_hdmi_ddc_uninitialize(&ddc) == 0);

  reset();
  memset(&ddc, 0, sizeof(ddc));
  assert(bcm2711_hdmi_ddc_initialize(&ddc, &op, 64u) == 0);
  g_timeout = true;
  assert(bcm2711_hdmi_ddc_read_edid_block(&ddc, 0u, block) ==
         -ETIMEDOUT);
  assert(ddc.fault);
  assert(bcm2711_hdmi_ddc_recover_close(&ddc) == 0);
  assert(!ddc.fault);
  assert(bcm2711_hdmi_ddc_uninitialize(&ddc) == 0);

  reset();
  memset(&ddc, 0, sizeof(ddc));
  assert(bcm2711_hdmi_ddc_initialize(&ddc, &op, 64u) == 0);
  g_nack = true;
  assert(bcm2711_hdmi_ddc_read_edid_block(&ddc, 0u, block) ==
         -EREMOTEIO);
  assert(bcm2711_hdmi_ddc_recover_close(&ddc) == 0);
  assert(bcm2711_hdmi_ddc_uninitialize(&ddc) == 0);

  reset();
  memset(&ddc, 0, sizeof(ddc));
  assert(bcm2711_hdmi_ddc_initialize(&ddc, &op, 64u) == 0);
  g_fail_at = 2;
  assert(bcm2711_hdmi_ddc_read_edid_block(&ddc, 0u, block) == -EIO);
  assert(ddc.fault);
  assert(bcm2711_hdmi_ddc_recover_close(&ddc) == 0);
  assert(bcm2711_hdmi_ddc_uninitialize(&ddc) == 0);

  puts("BCM2711 HDMI DDC tests passed.");
  return 0;
}
