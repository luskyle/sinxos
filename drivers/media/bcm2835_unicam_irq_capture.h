/****************************************************************************
 * drivers/media/bcm2835_unicam_irq_capture.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "bcm2835_unicam_device.h"
#include "bcm2835_unicam_irq.h"

/* Bounded task-context wait for one interrupt-signalled frame. The caller
 * starts capture first, starts IRQ ownership second, and stops IRQ before the
 * capture core. Only an observed FE/IBOB event causes a non-polling status/
 * IBWP validation; EAGAIN consumes that event and continues until budget. */
int bcm2835_unicam_irq_wait_frame(
  struct bcm2835_unicam_irq_s *irq,
  struct bcm2835_unicam_device_s *device,
  unsigned int poll_limit, struct bcm2835_unicam_frame_s *frame);
