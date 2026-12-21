/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2s_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_bus_dtb.h"

#define RASPI4B_I2S_SIGNAL_CLK  (1u << 0)
#define RASPI4B_I2S_SIGNAL_FS   (1u << 1)
#define RASPI4B_I2S_SIGNAL_DIN  (1u << 2)
#define RASPI4B_I2S_SIGNAL_DOUT (1u << 3)

#define RASPI4B_I2S_SIGNAL_CLKFS \
  (RASPI4B_I2S_SIGNAL_CLK | RASPI4B_I2S_SIGNAL_FS)
#define RASPI4B_I2S_SIGNAL_DATA \
  (RASPI4B_I2S_SIGNAL_DIN | RASPI4B_I2S_SIGNAL_DOUT)
#define RASPI4B_I2S_SIGNAL_ALL \
  (RASPI4B_I2S_SIGNAL_CLKFS | RASPI4B_I2S_SIGNAL_DATA)

enum raspi4b_i2s_route_e
{
  RASPI4B_I2S_ROUTE_GPIO18 = 0,
  RASPI4B_I2S_ROUTE_GPIO28 = 1,
  RASPI4B_I2S_ROUTE_COUNT = 2
};

struct raspi4b_i2s_resources_s
{
  uintptr_t base;
  size_t size;
  uintptr_t gpio_base;
  size_t gpio_size; /* Original provider range, never extended here. */
  unsigned int clock_id; /* CPRMAN clock31 (BCM2835_CLOCK_PCM). */
  enum raspi4b_i2s_route_e route;
  unsigned int signal_mask;
  bool tx_supported;
  bool rx_supported;
  bool dma_present;
  unsigned int dma_tx_channel;
  unsigned int dma_rx_channel;
  int node;
  int clock_node;
  int gpio_node;
  int dma_node;
  /* Indexed by signal: CLK=BCLK, FS=LRCLK, DIN=RX, DOUT=TX. Only bits set
   * in signal_mask have a normalized pin entry.
   */
  struct raspi4b_bus_pin_s pins[4];
};

/* Pure DTB description for the enabled Pi 4B BCM2835-compatible I2S/PCM
 * controller. Validates the exact 0x24 MMIO window, CPRMAN clock31,
 * #sound-dai-cells=0 when present, default pinctrl from one complete signal
 * subset, and declared pin/GPIO/MMIO conflicts. CLK and FS are mandatory;
 * DIN enables RX, DOUT enables TX, and at least one data signal is required.
 * Supported routes are GPIO18..21 ALT0 and GPIO28..31 ALT2; internal or
 * unproven routes are rejected. Optional standard DMA properties must pair
 * exactly and name the Pi 4B channels 2(tx),3(rx), but remain a description:
 * this validator never acquires, programs or claims DMA ownership. It also
 * never grants the exact continuous PCM clock required by the core, touches
 * MMIO/pinctrl/GPIO, changes the DTB or enables a disabled node.
 */
int raspi4b_i2s_resources(const void *fdt, unsigned int fdt_size,
                          struct raspi4b_i2s_resources_s *resources);
