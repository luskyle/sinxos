/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_l2.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2711_HDMI_L2_PORTS 2u

/* Linux v6.6 brcmstb edge-L2 offsets used by the Pi 4B HDMI parent. */
#define BCM2711_HDMI_L2_STATUS       0x00u
#define BCM2711_HDMI_L2_CLEAR        0x08u
#define BCM2711_HDMI_L2_MASK_STATUS  0x0cu
#define BCM2711_HDMI_L2_MASK_SET     0x10u
#define BCM2711_HDMI_L2_MASK_CLEAR   0x14u

struct bcm2711_hdmi_l2_ops_s
{
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  void *context;
};

struct bcm2711_hdmi_l2_s;

struct bcm2711_hdmi_l2_session_s
{
  struct bcm2711_hdmi_l2_s *controller;
  unsigned int port;
  bool active;
  bool masked;
};

struct bcm2711_hdmi_l2_s
{
  struct bcm2711_hdmi_l2_s *identity;
  struct bcm2711_hdmi_l2_ops_s ops;
  struct bcm2711_hdmi_l2_session_s *session[BCM2711_HDMI_L2_PORTS];
  uint32_t original_mask;
  uint32_t current_mask;
  unsigned int fault_port;
  bool fault;
};

/* Snapshot STATUS and MASK_STATUS without writing. A port is acquired only
 * while all six of its lines are already masked, so an existing L2 user cannot
 * be displaced. HDMI0 owns bits 0..5; HDMI1 owns bits 8,7,6,9,10,11 (the union
 * is 0xfc0). The two port masks are disjoint. */
int bcm2711_hdmi_l2_initialize(struct bcm2711_hdmi_l2_s *l2,
                               const struct bcm2711_hdmi_l2_ops_s *ops);
int bcm2711_hdmi_l2_acquire(struct bcm2711_hdmi_l2_s *l2,
                            struct bcm2711_hdmi_l2_session_s *session,
                            unsigned int port);
/* Change only this session's mask bits using the L2 write-one MASK_SET or
 * MASK_CLEAR register. Every change has a barrier and readback check. */
int bcm2711_hdmi_l2_mask(struct bcm2711_hdmi_l2_session_s *session);
int bcm2711_hdmi_l2_unmask(struct bcm2711_hdmi_l2_session_s *session);
/* The source must be quiescent. Clear and verify only pending bits belonging to
 * this session; another controller's pending or mask bits are never changed. */
int bcm2711_hdmi_l2_clear(struct bcm2711_hdmi_l2_session_s *session);
/* ISR helper: observe and clear only this port's pending bits. It deliberately
 * does not demand a zero readback because a new edge may arrive after CLEAR. */
int bcm2711_hdmi_l2_take(struct bcm2711_hdmi_l2_session_s *session,
                         uint32_t *pending);
/* Healthy stop masks and clears the owned six lines, verifies the mask, and
 * releases the session. Failure retains the session for recover_close. */
int bcm2711_hdmi_l2_stop(struct bcm2711_hdmi_l2_session_s *session);
/* Owner-only retry: re-mask and clear the owned lines while refusing any change
 * to non-owned mask bits. */
int bcm2711_hdmi_l2_recover_close(
  struct bcm2711_hdmi_l2_session_s *session);
int bcm2711_hdmi_l2_uninitialize(struct bcm2711_hdmi_l2_s *l2);
