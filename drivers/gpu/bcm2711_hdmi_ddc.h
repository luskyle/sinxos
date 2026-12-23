/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_ddc.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2711_HDMI_DDC_MAX_BLOCK 128u
#define BCM2711_HDMI_DDC_EDID_ADDRESS 0x50u

struct bcm2711_hdmi_ddc_ops_s
{
  int (*read)(void *context, uint32_t offset, uint32_t *value);
  int (*write)(void *context, uint32_t offset, uint32_t value);
  void (*barrier)(void *context);
  uint64_t (*now_us)(void *context);
  void (*relax)(void *context);
  void *context;
};

struct bcm2711_hdmi_ddc_s
{
  struct bcm2711_hdmi_ddc_s *identity;
  struct bcm2711_hdmi_ddc_ops_s ops;
  uint32_t saved_bsc[5];
  uint32_t saved_auto;
  unsigned int poll_limit;
  int last_error;
  bool ready;
  bool active;
  bool snapshot_valid;
  bool fault;
};

/* Initialize the HDMI-specific DDC BSC path. No MMIO occurs here. */
int bcm2711_hdmi_ddc_initialize(
  struct bcm2711_hdmi_ddc_s *ddc,
  const struct bcm2711_hdmi_ddc_ops_s *ops, unsigned int poll_limit);

/* Release auto-I2C ownership, read one EDID block from address 0x50, and
 * restore the captured BSC control state. A failed transaction retains FAULT
 * until recover_close has quiesced and restored the controller. */
int bcm2711_hdmi_ddc_read_edid_block(
  struct bcm2711_hdmi_ddc_s *ddc, unsigned int block,
  uint8_t output[BCM2711_HDMI_DDC_MAX_BLOCK]);

int bcm2711_hdmi_ddc_recover_close(struct bcm2711_hdmi_ddc_s *ddc);
int bcm2711_hdmi_ddc_uninitialize(struct bcm2711_hdmi_ddc_s *ddc);
