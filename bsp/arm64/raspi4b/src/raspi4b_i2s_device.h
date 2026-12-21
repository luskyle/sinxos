/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2s_device.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/bcm2711_cprman.h"
#include "raspi4b_i2s_clock.h"

struct raspi4b_i2s_device_config_s
{
  const void *fdt;
  unsigned int fdt_size;
  uint32_t parent_hz; /* Caller-owned stable parent contract. */
  unsigned int source; /* 1=xosc or 6=PLLD_PER. */
  struct bcm2711_cprman_s *cprman; /* Must already be validated/owned. */
  /* NULL selects the board's unique GPIO/pinctrl and explicitly enables the
   * bounded write adapter. A non-NULL provider is for a caller that has
   * already prepared and serialized that provider (used by host models).
   */
  struct bcm2711_pinctrl_s *pinctrl;
  /* All-NULL selects direct identity I2S MMIO and ARM generic timer. Partial
   * callback sets are rejected. Tests may inject a complete bounded set.
   */
  struct raspi4b_i2s_io_s io;
  /* All-NULL selects cprman->base CTL/DIV callbacks and up_udelay. Partial
   * callback sets are rejected.
   */
  struct bcm2711_pcm_clock_ops_s pcm_ops;
};

struct raspi4b_i2s_device_s
{
  struct raspi4b_i2s_bus_s bus;
  struct raspi4b_i2s_clock_s clock;
  struct raspi4b_i2s_resources_s resources;
  struct bcm2711_pin_config_s original[4];
  bool ready;
};

int raspi4b_i2s_device_initialize(
  struct raspi4b_i2s_device_s *device,
  const struct raspi4b_i2s_device_config_s *config);
/* Board-discovered form: uses the current runtime FDT, the resident CPRMAN
 * object from raspi4b_clock_cprman(), the observed source rate, the unique
 * board pinctrl, identity I2S mapping and ARM generic timer. Requires prior
 * firmware/clock initialization and an explicit 1/6 PCM source.
 */
int raspi4b_i2s_device_initialize_board(struct raspi4b_i2s_device_s *device,
                                        unsigned int source);
int raspi4b_i2s_device_apply(struct raspi4b_i2s_device_s *device,
                             const struct bcm2835_i2s_config_s *config);
int raspi4b_i2s_device_write(struct raspi4b_i2s_device_s *device,
                             const uint32_t *words, size_t count,
                             unsigned int timeout_us);
int raspi4b_i2s_device_read(struct raspi4b_i2s_device_s *device,
                            uint32_t *words, size_t count,
                            unsigned int timeout_us);
int raspi4b_i2s_device_restore(struct raspi4b_i2s_device_s *device);
int raspi4b_i2s_device_close(struct raspi4b_i2s_device_s *device);
int raspi4b_i2s_device_recover_close(struct raspi4b_i2s_device_s *device);
