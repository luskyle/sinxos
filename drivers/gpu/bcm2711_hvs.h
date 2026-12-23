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
  uint32_t active_dlist_dword;
  uint32_t dma_address;
  uint32_t width;
  uint32_t height;
  uint32_t stride;
  enum bcm2711_hvs_format_e format;
  uint64_t flip_sequence;
  int last_error;
  bool ready;
  bool active;
  bool fault;
  bool flip_pending;
  bool flip_committed;
};

struct bcm2711_hvs_s
{
  struct bcm2711_hvs_s *identity;
  struct bcm2711_hvs_ops_s ops;
  struct bcm2711_hvs_config_s config;
  struct bcm2711_hvs_framebuffer_s framebuffer;
  struct bcm2711_hvs_framebuffer_s flip_framebuffer;
  uintptr_t base;
  uint32_t saved_global_control;
  uint32_t saved_global_mux;
  uint32_t saved_global_eoln;
  uint32_t saved_global_dither;
  uint32_t saved_channel_control;
  uint32_t saved_channel_background;
  uint32_t saved_channel_dlist;
  uint32_t saved_cob_base[BCM2711_HVS_CHANNEL_COUNT];
  uint64_t flip_sequence;
  uint32_t active_dlist_dword;
  int last_error;
  bool ready;
  bool active;
  bool fault;
  bool flip_pending;
  bool flip_committed;
  uint32_t flip_from_dlist_dword;
  uint32_t flip_to_dlist_dword;
  uint32_t flip_committed_value;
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

/* Write a complete plane display list into a caller-reserved, non-active
 * DList slot. The HVS clock and channel must be active. This validates and
 * stages the list without changing DISPLIST, DISPLACT or the current
 * framebuffer. */
int bcm2711_hvs_prepare_flip(
  struct bcm2711_hvs_s *hvs,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  uint32_t dlist_dword);

/* Commit the staged DList by writing DISPLIST. The write is the only transfer
 * of ownership to hardware. The caller must monitor the PixelValve VFP_START
 * event and call bcm2711_hvs_complete_flip after a post-commit event, then
 * read DISPLACT to prove the hardware adopted it. No framebuffer may be
 * reused or released while a flip is pending. */
int bcm2711_hvs_commit_flip(struct bcm2711_hvs_s *hvs);

/* Read DISPLACT and complete a pending flip only when it equals the staged
 * slot. A mismatch returns -EAGAIN and retains pending state. Read/protocol
 * failure locks FAULT and requires recover_close. */
int bcm2711_hvs_complete_flip(struct bcm2711_hvs_s *hvs);

/* Discard a staged-but-uncommitted DList. After commit this refuses until
 * completion or recover_close, so a caller cannot reclaim old scanout
 * storage prematurely. */
int bcm2711_hvs_abort_flip(struct bcm2711_hvs_s *hvs);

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
