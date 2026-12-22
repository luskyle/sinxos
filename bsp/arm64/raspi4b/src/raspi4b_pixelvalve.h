/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pixelvalve.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpu/bcm2711_pixelvalve.h"
#include "raspi4b_pixelvalve_resources.h"

struct raspi4b_pixelvalve_s
{
  struct raspi4b_pixelvalve_s *identity;
  struct bcm2711_pixelvalve_s controller;
  uintptr_t base;
  size_t size;
  unsigned int irq;
  uint8_t port;
  uint8_t hvs_output;
  uint8_t hvs_channels;
  uint16_t fifo_depth;
  uint8_t pixels_per_clock;
  bool ready;
};

/* Bind any validated PV0..PV4 resource to direct MMIO for the PixelValve
 * timing core. No MMIO, clock, IRQ or boot access occurs here. */
int raspi4b_pixelvalve_bind(
  struct raspi4b_pixelvalve_s *session,
  const struct raspi4b_pixelvalve_resources_s *resources,
  unsigned int port, bool double_clock);

/* Parse the current DTB, require the requested active PV0..PV4 and bind it. */
int raspi4b_pixelvalve_initialize(
  struct raspi4b_pixelvalve_s *session, unsigned int port,
  bool double_clock);

int raspi4b_pixelvalve_start(
  struct raspi4b_pixelvalve_s *session,
  const struct bcm2711_pixelvalve_timing_s *timing);
int raspi4b_pixelvalve_stop(struct raspi4b_pixelvalve_s *session);
int raspi4b_pixelvalve_recover_close(struct raspi4b_pixelvalve_s *session);
int raspi4b_pixelvalve_close(struct raspi4b_pixelvalve_s *session);
