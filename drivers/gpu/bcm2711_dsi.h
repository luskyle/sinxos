/****************************************************************************
 * drivers/gpu/bcm2711_dsi.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2711_DSI_ID_VALUE 0x00647369u
#define BCM2711_DSI_MAX_LANES 4u
#define BCM2711_DSI_DCS_MAX_PARAMETERS 1023u

struct bcm2711_dsi_irq_s;

enum bcm2711_dsi_variant_e
{
  BCM2711_DSI0 = 0,
  BCM2711_DSI1 = 1
};

enum bcm2711_dsi_format_e
{
  BCM2711_DSI_FORMAT_RGB565 = 0,
  BCM2711_DSI_FORMAT_RGB666_PACKED = 1,
  BCM2711_DSI_FORMAT_RGB666 = 2,
  BCM2711_DSI_FORMAT_RGB888 = 3
};

struct bcm2711_dsi_config_s
{
  enum bcm2711_dsi_variant_e variant;
  enum bcm2711_dsi_format_e format;
  uint8_t lanes;
  bool clock_noncontinuous;
};

struct bcm2711_dsi_ops_s
{
  int (*read32)(void *context, uintptr_t base, uint32_t offset,
                uint32_t *value);
  int (*write32)(void *context, uintptr_t base, uint32_t offset,
                 uint32_t value);
  void (*barrier)(void *context);
  int (*delay_us)(void *context, unsigned int microseconds);
  void *context;
};

struct bcm2711_dsi_status_s
{
  uint32_t identity;
  uint32_t hs_clock_hz;
  uint32_t divider;
  int last_error;
  bool ready;
  bool identified;
  bool active;
  bool fault;
};

struct bcm2711_dsi_s
{
  struct bcm2711_dsi_s *identity;
  struct bcm2711_dsi_irq_s *interrupt_owner;
  struct bcm2711_dsi_ops_s ops;
  struct bcm2711_dsi_config_s config;
  uintptr_t base;
  uint32_t identity_value;
  uint32_t divider;
  uint32_t hs_clock_hz;
  int last_error;
  bool ready;
  bool identified;
  bool active;
  bool fault;
};

/* Initialize one DSI0 or DSI1 controller without MMIO. Format/lane pairs must
 * describe an exact integer DSI divider and clock_noncontinuous selects the
 * PHY clock-lane behavior. The caller owns the prepared power domain and the
 * three CPRMAN clocks; this core does not enable or retune them. */
int bcm2711_dsi_initialize(
  struct bcm2711_dsi_s *dsi, const struct bcm2711_dsi_ops_s *ops,
  uintptr_t base, const struct bcm2711_dsi_config_s *config);

/* Read only the controller ID register. The board must already have powered
 * and clocked the block. All-ones and any value other than 0x00647369 are
 * rejected without publishing identified=true. */
int bcm2711_dsi_identify(struct bcm2711_dsi_s *dsi);

/* Program the upstream-compatible video-mode D-PHY lane/high-speed timing
 * registers and enable DISP0 using the observed PHY HS clock. All timing
 * fields are range-checked before the first write. Every write is verified by
 * readback; a program/readback error retains FAULT for recover_close. */
int bcm2711_dsi_start(struct bcm2711_dsi_s *dsi, uint32_t hs_clock_hz);

/* Healthy stop disables DISP0 and the controller port after checking the
 * active state. Power/PHY clocks remain caller-owned and must be released only
 * after this succeeds. */
int bcm2711_dsi_stop(struct bcm2711_dsi_s *dsi);

/* Best-effort forward cleanup after a retained FAULT. It never reprograms
 * timing or enables the port and clears fault only after readback proves the
 * display and port disabled. */
int bcm2711_dsi_recover_close(struct bcm2711_dsi_s *dsi);

/* Send one MIPI DCS short/long write while the video link is active. A
 * two-byte parameter list is still a short write; larger data uses the
 * controller command/pixel FIFO split and is limited to 1024 payload bytes.
 * Completion/error state is polled with a bounded 1-second deadline. */
int bcm2711_dsi_dcs_write(struct bcm2711_dsi_s *dsi, uint8_t channel,
                          bool low_power, uint8_t command,
                          const uint8_t *parameters, size_t length);

/* Issue a DCS read command and consume its one- or two-byte short response.
 * Long responses and unsupported response packet types are rejected without
 * publishing partial output. */
int bcm2711_dsi_dcs_read(struct bcm2711_dsi_s *dsi, uint8_t channel,
                         bool low_power, uint8_t command,
                         uint8_t *data, size_t length);

/* Clear a healthy and inactive controller. */
int bcm2711_dsi_uninitialize(struct bcm2711_dsi_s *dsi);

int bcm2711_dsi_get_status(const struct bcm2711_dsi_s *dsi,
                           struct bcm2711_dsi_status_s *status);
