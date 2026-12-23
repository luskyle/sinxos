/****************************************************************************
 * drivers/gpu/bcm2711_hdmi.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

enum bcm2711_hdmi_window_e
{
  BCM2711_HDMI_WINDOW_HDMI = 0,
  BCM2711_HDMI_WINDOW_DVP,
  BCM2711_HDMI_WINDOW_PHY,
  BCM2711_HDMI_WINDOW_RM,
  BCM2711_HDMI_WINDOW_PACKET,
  BCM2711_HDMI_WINDOW_METADATA,
  BCM2711_HDMI_WINDOW_CSC,
  BCM2711_HDMI_WINDOW_CEC,
  BCM2711_HDMI_WINDOW_HD,
  BCM2711_HDMI_WINDOW_INTR2,
  BCM2711_HDMI_WINDOW_COUNT
};

struct bcm2711_hdmi_ops_s
{
  int (*read32)(void *context, unsigned int window, uintptr_t base,
                uint32_t offset, uint32_t *value);
  int (*write32)(void *context, unsigned int window, uintptr_t base,
                 uint32_t offset, uint32_t value);
  void (*barrier)(void *context);
  void *context;
};

struct bcm2711_hdmi_status_s
{
  uint32_t core_revision;
  uint32_t hotplug;
  bool connected;
  bool observed;
  bool reset_applied;
  bool fault;
  int last_error;
};

struct bcm2711_hdmi_clock_plan_s
{
  uint32_t pixel_hz;
  uint32_t hsm_hz;
  uint32_t bvb_hz;
};

struct bcm2711_hdmi_s
{
  struct bcm2711_hdmi_s *identity;
  struct bcm2711_hdmi_ops_s ops;
  uintptr_t base[BCM2711_HDMI_WINDOW_COUNT];
  size_t size[BCM2711_HDMI_WINDOW_COUNT];
  struct bcm2711_hdmi_status_s status;
  unsigned int port;
  int last_error;
  bool ready;
  bool reset_applied;
  bool fault;
};

/* Bind caller-validated HDMI0/1 windows. No MMIO occurs here. */
int bcm2711_hdmi_initialize(
  struct bcm2711_hdmi_s *hdmi, const struct bcm2711_hdmi_ops_s *ops,
  unsigned int port, const uintptr_t *bases, const size_t *sizes);

/* Read HDMI_CORE_REV (HDMI window +0x000) and HDMI_HOTPLUG (+0x1a8).
 * All-ones bus reads and read failures publish no status. The known
 * VC4_HDMI_HOTPLUG_CONNECTED bit is bit 0; other bits remain raw state. */
int bcm2711_hdmi_observe(struct bcm2711_hdmi_s *hdmi,
                         struct bcm2711_hdmi_status_s *status);

/* Perform the BCM2711-safe DVP stop sequence: clear HD HDMI_DVP_CTL and set
 * DVP HDMI_CLOCK_STOP.PIXEL. Writes are verified by readback; failure latches
 * FAULT and recover_close repeats only this idempotent reset sequence. */
int bcm2711_hdmi_reset(struct bcm2711_hdmi_s *hdmi);
int bcm2711_hdmi_recover_close(struct bcm2711_hdmi_s *hdmi);

/* Derive the upstream BCM2711 HSM/BVB clock floors from a requested TMDS
 * character/pixel rate. HDMI0 accepts up to 600 MHz and HDMI1 up to 340 MHz. */
int bcm2711_hdmi_clock_plan(unsigned int port, uint32_t pixel_hz,
                            struct bcm2711_hdmi_clock_plan_s *plan);

int bcm2711_hdmi_uninitialize(struct bcm2711_hdmi_s *hdmi);
