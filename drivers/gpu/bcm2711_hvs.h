/****************************************************************************
 * drivers/gpu/bcm2711_hvs.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2711_HVS_CHANNEL_COUNT 3u
#define BCM2711_HVS_DLIST_DWORDS 4096u
#define BCM2711_HVS_BOOTLOADER_DLIST_END 32u
#define BCM2711_HVS_PLANE_WORDS 8u
#define BCM2711_HVS_PLANE_DLIST_DWORDS 9u

enum bcm2711_hvs_format_e
{
  BCM2711_HVS_FORMAT_XRGB8888 = 0,
  BCM2711_HVS_FORMAT_ARGB8888 = 1
};

enum bcm2711_hvs_output_e
{
  BCM2711_HVS_OUTPUT_0 = 0,
  BCM2711_HVS_OUTPUT_1 = 1,
  BCM2711_HVS_OUTPUT_3 = 3,
  BCM2711_HVS_OUTPUT_4 = 4,
  BCM2711_HVS_OUTPUT_5 = 5
};

struct bcm2711_hvs_config_s
{
  uint32_t channel;
  uint32_t dlist_dword;
  enum bcm2711_hvs_output_e output;
};

struct bcm2711_hvs_framebuffer_s
{
  uint32_t dma_address;
  uint32_t width;
  uint32_t height;
  uint32_t stride;
  enum bcm2711_hvs_format_e format;
};

struct bcm2711_hvs_ops_s
{
  int (*read32)(void *context, uintptr_t base, uint32_t offset,
                uint32_t *value);
  int (*write32)(void *context, uintptr_t base, uint32_t offset,
                 uint32_t value);
  void (*barrier)(void *context);
  void *context;
};

struct bcm2711_hvs_status_s
{
  uint32_t channel;
  uint32_t dlist_dword;
  uint32_t dma_address;
  uint32_t width;
  uint32_t height;
  uint32_t stride;
  enum bcm2711_hvs_format_e format;
  int last_error;
  bool ready;
  bool active;
  bool fault;
};

struct bcm2711_hvs_s
{
  struct bcm2711_hvs_s *identity;
  struct bcm2711_hvs_ops_s ops;
  struct bcm2711_hvs_config_s config;
  struct bcm2711_hvs_framebuffer_s framebuffer;
  uintptr_t base;
  uint32_t saved_global_control;
  uint32_t saved_global_mux;
  uint32_t saved_global_eoln;
  uint32_t saved_global_dither;
  uint32_t saved_channel_control;
  uint32_t saved_channel_background;
  uint32_t saved_channel_dlist;
  uint32_t saved_cob_base[BCM2711_HVS_CHANNEL_COUNT];
  int last_error;
  bool ready;
  bool active;
  bool fault;
};

/* Bind one HVS5 channel and a caller-reserved display-list slot. Initialize
 * validates the register window and slot without touching MMIO. The caller
 * provides mutual exclusion between HVS users and a unique DList slot. */
int bcm2711_hvs_initialize(
  struct bcm2711_hvs_s *hvs, const struct bcm2711_hvs_ops_s *ops,
  uintptr_t base, const struct bcm2711_hvs_config_s *config);

/* Validate framebuffer geometry, format, alignment and 32-bit address span
 * against a bound HVS configuration without performing MMIO. */
int bcm2711_hvs_validate_framebuffer(
  const struct bcm2711_hvs_config_s *config,
  const struct bcm2711_hvs_framebuffer_s *framebuffer);

/* Scan out one full-screen, linear, single-plane XRGB8888 or ARGB8888
 * framebuffer without scaling. Start succeeds only while all HVS channels
 * are disabled. It snapshots shared and channel registers before its first
 * write and verifies each persistent write by readback. Channel enable is the
 * final write. A failure retains ACTIVE and FAULT for recover_close. */
int bcm2711_hvs_start(struct bcm2711_hvs_s *hvs,
                      const struct bcm2711_hvs_framebuffer_s *framebuffer);

/* Healthy stop disables the channel, verifies that its FIFO is empty, and
 * restores the captured channel/shared register state. No other channel may
 * become active while this owner is running. */
int bcm2711_hvs_stop(struct bcm2711_hvs_s *hvs);

/* Forward-only cleanup after a retained fault. It disables this channel,
 * verifies quiescence, then restores captured state without enabling or
 * replaying scanout. Failures keep ownership and fault for another retry. */
int bcm2711_hvs_recover_close(struct bcm2711_hvs_s *hvs);

/* Clear a healthy, inactive HVS binding. */
int bcm2711_hvs_uninitialize(struct bcm2711_hvs_s *hvs);

int bcm2711_hvs_get_status(const struct bcm2711_hvs_s *hvs,
                           struct bcm2711_hvs_status_s *status);
