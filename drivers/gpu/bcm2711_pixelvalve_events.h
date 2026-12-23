/****************************************************************************
 * drivers/gpu/bcm2711_pixelvalve_events.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "bcm2711_pixelvalve.h"

#define BCM2711_PIXELVALVE_EVENT_HSYNC_START  (UINT32_C(1) << 0)
#define BCM2711_PIXELVALVE_EVENT_HBP_START    (UINT32_C(1) << 1)
#define BCM2711_PIXELVALVE_EVENT_HACT_START   (UINT32_C(1) << 2)
#define BCM2711_PIXELVALVE_EVENT_HFP_START    (UINT32_C(1) << 3)
#define BCM2711_PIXELVALVE_EVENT_VSYNC_START  (UINT32_C(1) << 4)
#define BCM2711_PIXELVALVE_EVENT_VBP_START    (UINT32_C(1) << 5)
#define BCM2711_PIXELVALVE_EVENT_VACT_START   (UINT32_C(1) << 6)
#define BCM2711_PIXELVALVE_EVENT_VFP_START    (UINT32_C(1) << 7)
#define BCM2711_PIXELVALVE_EVENT_VFP_END      (UINT32_C(1) << 8)
#define BCM2711_PIXELVALVE_EVENT_VID_IDLE     (UINT32_C(1) << 9)
#define BCM2711_PIXELVALVE_EVENT_ALL          UINT32_C(0x3ff)

struct bcm2711_pixelvalve_events_s
{
  struct bcm2711_pixelvalve_events_s *identity;
  struct bcm2711_pixelvalve_s *pixelvalve;
  uint32_t owned_events;
  uint32_t saved_inten;
  uint32_t pending;
  uint32_t observed;
  uint64_t services;
  int last_error;
  bool ready;
  bool armed;
  bool fault;
};

/* Bind a non-empty subset of the ten upstream PixelValve event bits. No MMIO
 * occurs here. The caller provides exclusive interrupt delivery for the
 * owning PixelValve; shared IRQ142 demultiplexing belongs above this layer. */
int bcm2711_pixelvalve_events_initialize(
  struct bcm2711_pixelvalve_events_s *events,
  struct bcm2711_pixelvalve_s *pixelvalve, uint32_t owned_events);

/* Arm an active PixelValve: require no unowned INTEN bits, save INTEN, mask
 * owned sources, clear only owned stale W1C events, verify clear, then enable
 * and verify the exact owned mask. Failures retain ARMED/FAULT for recovery. */
int bcm2711_pixelvalve_events_arm(
  struct bcm2711_pixelvalve_events_s *events);

/* Service observed owned events from interrupt context. The function clears
 * exactly the observed W1C bits, verifies they are clear and records them in
 * pending/observed. No event returns zero; MMIO/protocol errors latch FAULT. */
int bcm2711_pixelvalve_events_service(
  struct bcm2711_pixelvalve_events_s *events, uint32_t *serviced);

/* Healthy disarm requires no owned pending event and no INTEN drift, restores
 * the saved mask and leaves the core bound for a later arm. */
int bcm2711_pixelvalve_events_disarm(
  struct bcm2711_pixelvalve_events_s *events);

/* Forward-only cleanup masks owned events, clears owned W1C state, verifies
 * quiescence and does not restore an uncertain previous enable state. */
int bcm2711_pixelvalve_events_recover_close(
  struct bcm2711_pixelvalve_events_s *events);
int bcm2711_pixelvalve_events_uninitialize(
  struct bcm2711_pixelvalve_events_s *events);

uint32_t bcm2711_pixelvalve_events_take(
  struct bcm2711_pixelvalve_events_s *events, uint32_t mask);
uint32_t bcm2711_pixelvalve_events_peek(
  const struct bcm2711_pixelvalve_events_s *events, uint32_t mask);
uint64_t bcm2711_pixelvalve_events_service_count(
  const struct bcm2711_pixelvalve_events_s *events);
