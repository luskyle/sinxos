/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_l2.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2711_HDMI_L2_PORTS 2u
#define BCM2711_HDMI_L2_GIC_IRQ 128u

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

typedef int (*bcm2711_hdmi_l2_dispatch_t)(void *context, uint32_t pending);

struct bcm2711_hdmi_l2_gic_ops_s
{
  int (*attach)(void *context, unsigned int irq, int (*handler)(int, void *,
                                                               void *),
                void *argument);
  int (*detach)(void *context, unsigned int irq,
                int (*handler)(int, void *, void *), void *argument);
  int (*enable)(void *context, unsigned int irq);
  int (*disable)(void *context, unsigned int irq);
};

struct bcm2711_hdmi_l2_session_s
{
  struct bcm2711_hdmi_l2_s *controller;
  bcm2711_hdmi_l2_dispatch_t dispatch;
  void *dispatch_context;
  unsigned int port;
  uint32_t unmasked;
  bool active;
  bool masked;
};

struct bcm2711_hdmi_l2_s
{
  struct bcm2711_hdmi_l2_s *identity;
  struct bcm2711_hdmi_l2_ops_s ops;
  struct bcm2711_hdmi_l2_session_s *session[BCM2711_HDMI_L2_PORTS];
  struct bcm2711_hdmi_l2_gic_ops_s gic;
  void *gic_context;
  uint32_t original_mask;
  uint32_t current_mask;
  unsigned int fault_port;
  bool fault;
  bool parent_attached;
  bool parent_enabled;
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
/* Expose only selected lines owned by this port (for example the two HPD
 * sources) without enabling CEC or wakeup lines. */
int bcm2711_hdmi_l2_mask_bits(struct bcm2711_hdmi_l2_session_s *session,
                              uint32_t bits);
int bcm2711_hdmi_l2_unmask_bits(struct bcm2711_hdmi_l2_session_s *session,
                                uint32_t bits);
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
int bcm2711_hdmi_l2_set_dispatch(struct bcm2711_hdmi_l2_session_s *session,
                                 bcm2711_hdmi_l2_dispatch_t dispatch,
                                 void *context);
/* Attach the single exclusive GIC parent only while all 32 L2 lines are
 * masked. Enabling requires at least one unmasked owned port and no foreign
 * unmasked line. The ISR clears and dispatches only bits from owned unmasked
 * HDMI ports. GIC failures preserve the attachment state for recovery. */
int bcm2711_hdmi_l2_parent_attach(
  struct bcm2711_hdmi_l2_s *l2,
  const struct bcm2711_hdmi_l2_gic_ops_s *gic, void *context);
int bcm2711_hdmi_l2_parent_enable(struct bcm2711_hdmi_l2_s *l2);
int bcm2711_hdmi_l2_parent_disable(struct bcm2711_hdmi_l2_s *l2);
int bcm2711_hdmi_l2_parent_detach(struct bcm2711_hdmi_l2_s *l2);
int bcm2711_hdmi_l2_parent_recover_close(struct bcm2711_hdmi_l2_s *l2);
int bcm2711_hdmi_l2_uninitialize(struct bcm2711_hdmi_l2_s *l2);
