/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hvs.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/firmware_clock.h"
#include "drivers/gpu/bcm2711_hvs.h"
#include "raspi4b_hvs_resources.h"

struct raspi4b_hvs_s
{
  struct raspi4b_hvs_s *identity;
  struct bcm2711_hvs_s controller;
  struct firmware_clock_state_session_s clock_session;
  struct firmware_clock_s firmware_clock;
  uintptr_t base;
  size_t size;
  unsigned int irq;
  uint32_t core_clock;
  int last_error;
  bool ready;
  bool clock_initialized;
  bool clock_acquired;
  bool fault;
};

/* Bind one active validated resource and firmware clock provider to the HVS5
 * core and its direct register window. Bind performs no MMIO, clock or IRQ
 * operation. The caller chooses the HVS channel and reserved DList slot. */
int raspi4b_hvs_bind(struct raspi4b_hvs_s *session,
                     const struct raspi4b_hvs_resources_s *resources,
                     const struct firmware_clock_s *firmware_clock,
                     enum bcm2711_hvs_output_e output,
                     uint32_t channel, uint32_t dlist_dword);

/* Parse the current DTB, require an active HVS node and copy the validated
 * firmware clock provider. Neither this nor bind accesses hardware. */
int raspi4b_hvs_initialize(struct raspi4b_hvs_s *session,
                           enum bcm2711_hvs_output_e output,
                           uint32_t channel, uint32_t dlist_dword);

/* Acquire the exclusive firmware core-clock state session, preserve its
 * original state, enable it when needed, then start scanout through the HVS
 * core. A failure retains reached clock/controller ownership and FAULT. */
int raspi4b_hvs_start(struct raspi4b_hvs_s *session,
                      const struct bcm2711_hvs_framebuffer_s *framebuffer);

/* Stage a same-format/same-geometry framebuffer in a distinct display-list
 * slot while the HVS clock and channel remain active. */
int raspi4b_hvs_prepare_flip(
  struct raspi4b_hvs_s *session,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  uint32_t dlist_dword);
int raspi4b_hvs_commit_flip(struct raspi4b_hvs_s *session);
int raspi4b_hvs_complete_flip(struct raspi4b_hvs_s *session);
int raspi4b_hvs_abort_flip(struct raspi4b_hvs_s *session);

/* Healthy stop disables and restores HVS first, then restores the clock's
 * original state and releases its lease. */
int raspi4b_hvs_stop(struct raspi4b_hvs_s *session);

/* Forward-only recovery cleans HVS before restoring the retained clock. It
 * never replays scanout or the requested clock state. */
int raspi4b_hvs_recover_close(struct raspi4b_hvs_s *session);

/* Close a healthy session, stopping it first when active. */
int raspi4b_hvs_close(struct raspi4b_hvs_s *session);
