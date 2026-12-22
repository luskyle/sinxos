/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_framebuffer_dev.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/video/bcm2835_framebuffer_dev.h"
#include "raspi4b_framebuffer_session.h"

struct raspi4b_framebuffer_dev_s
{
  struct raspi4b_framebuffer_dev_s *identity;
  struct raspi4b_framebuffer_session_s session;
  struct bcm2835_framebuffer_dev_s device;
  struct bcm2835_framebuffer_dev_ops_s control;
  bool published;
};

/* Initialize the early/adopt board session and publish its surface as the
 * requested character device. physical_start must equal the identity-mapped
 * CPU address of info.bus_address. Unregister releases the node before closing
 * the session and refuses while descriptors remain open.
 */
int raspi4b_framebuffer_dev_register(
  struct raspi4b_framebuffer_dev_s *dev, const char *path);
int raspi4b_framebuffer_dev_unregister(
  struct raspi4b_framebuffer_dev_s *dev);
int raspi4b_framebuffer_dev_initialize(void);
int raspi4b_framebuffer_dev_shutdown(void);
