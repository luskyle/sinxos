/****************************************************************************
 * drivers/gpu/bcm2711_pixelvalve.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

enum bcm2711_pixelvalve_variant_e
{
  BCM2711_PIXELVALVE_DSI0 = 0,
  BCM2711_PIXELVALVE_DSI1 = 1,
  BCM2711_PIXELVALVE_HDMI0 = 2,
  BCM2711_PIXELVALVE_VEC = 3,
  BCM2711_PIXELVALVE_HDMI1 = 4
};

struct bcm2711_pixelvalve_config_s
{
  enum bcm2711_pixelvalve_variant_e variant;
  bool double_clock;
};

struct bcm2711_pixelvalve_timing_s
{
  uint32_t hdisplay;
  uint32_t hsync_start;
  uint32_t hsync_end;
  uint32_t htotal;
  uint32_t vdisplay;
  uint32_t vsync_start;
  uint32_t vsync_end;
  uint32_t vtotal;
  bool interlaced;
};

struct bcm2711_pixelvalve_ops_s
{
  int (*read32)(void *context, uintptr_t base, uint32_t offset,
                uint32_t *value);
  int (*write32)(void *context, uintptr_t base, uint32_t offset,
                 uint32_t value);
  void (*barrier)(void *context);
  int (*delay_us)(void *context, unsigned int microseconds);
  void *context;
};

struct bcm2711_pixelvalve_status_s
{
  enum bcm2711_pixelvalve_variant_e variant;
  uint32_t hdisplay;
  uint32_t vdisplay;
  int last_error;
  bool double_clock;
  bool ready;
  bool active;
  bool fault;
};

struct bcm2711_pixelvalve_s
{
  struct bcm2711_pixelvalve_s *identity;
  struct bcm2711_pixelvalve_ops_s ops;
  struct bcm2711_pixelvalve_config_s config;
  struct bcm2711_pixelvalve_timing_s timing;
  uintptr_t base;
  uint32_t saved_control;
  uint32_t saved_vcontrol;
  uint32_t saved_vsyncd_even;
  uint32_t saved_horza;
  uint32_t saved_horzb;
  uint32_t saved_verta;
  uint32_t saved_vertb;
  uint32_t saved_verta_even;
  uint32_t saved_vertb_even;
  uint32_t saved_hact_act;
  uint32_t saved_mux_cfg;
  int last_error;
  bool ready;
  bool active;
  bool fault;
};

/* Bind one PixelValve for non-interlaced DSI0/PV0 or DSI1/PV1 scanout. The
 * caller provides exclusive ownership of this register window and the HVS
 * channel. Initialize performs no MMIO. */
int bcm2711_pixelvalve_initialize(
  struct bcm2711_pixelvalve_s *pixelvalve,
  const struct bcm2711_pixelvalve_ops_s *ops, uintptr_t base,
  const struct bcm2711_pixelvalve_config_s *config);

/* Validate timing field ranges and ordering without hardware access. */
int bcm2711_pixelvalve_validate_timing(
  const struct bcm2711_pixelvalve_config_s *config,
  const struct bcm2711_pixelvalve_timing_s *timing);

/* Start requires VIDEN and EN clear, snapshots every written register, clears
 * the FIFO, programs DSI timing/format/mux, and enables PV CONTROL followed by
 * V_CONTROL.VIDEN last. Every persistent write is verified by readback. */
int bcm2711_pixelvalve_start(
  struct bcm2711_pixelvalve_s *pixelvalve,
  const struct bcm2711_pixelvalve_timing_s *timing);

/* Healthy stop clears VIDEN, waits the BCM2711-required 20 ms, resets the FIFO
 * and enables, then restores the captured register state. */
int bcm2711_pixelvalve_stop(struct bcm2711_pixelvalve_s *pixelvalve);

/* Forward-only cleanup retries VIDEN clear/delay/reset/restore without ever
 * enabling the PixelValve or replaying mode programming. */
int bcm2711_pixelvalve_recover_close(
  struct bcm2711_pixelvalve_s *pixelvalve);

int bcm2711_pixelvalve_uninitialize(
  struct bcm2711_pixelvalve_s *pixelvalve);

int bcm2711_pixelvalve_get_status(
  const struct bcm2711_pixelvalve_s *pixelvalve,
  struct bcm2711_pixelvalve_status_s *status);
