/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_l2.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpu/bcm2711_hdmi_l2.h"

#include "raspi4b_hdmi_resources.h"

#define RASPI4B_HDMI_L2_CLIENT_HPD 0u
#define RASPI4B_HDMI_L2_CLIENT_CEC 1u
#define RASPI4B_HDMI_L2_CLIENT_COUNT 2u

struct raspi4b_hdmi_l2_client_s
{
  bcm2711_hdmi_l2_dispatch_t dispatch;
  void *context;
  uint32_t bits;
  bool active;
};

struct raspi4b_hdmi_l2_controller_s
{
  struct raspi4b_hdmi_l2_controller_s *identity;
  struct bcm2711_hdmi_l2_s controller;
  uintptr_t base;
  size_t size;
  int last_error;
  unsigned int parent_users;
  bool ready;
  bool parent_managed;
};

struct raspi4b_hdmi_l2_s
{
  struct raspi4b_hdmi_l2_s *identity;
  struct raspi4b_hdmi_l2_controller_s *controller;
  struct bcm2711_hdmi_l2_session_s session;
  struct raspi4b_hdmi_l2_client_s client[RASPI4B_HDMI_L2_CLIENT_COUNT];
  unsigned int port;
  int last_error;
  bool ready;
  bool fault;
};

/* Bind only the exact validated L2 window shared by the active HDMI ports. */
int raspi4b_hdmi_l2_controller_initialize(
  struct raspi4b_hdmi_l2_controller_s *controller,
  const struct raspi4b_hdmi_resources_s *resources);
int raspi4b_hdmi_l2_initialize(struct raspi4b_hdmi_l2_s *session,
                               struct raspi4b_hdmi_l2_controller_s *controller,
                               unsigned int port);
int raspi4b_hdmi_l2_start(struct raspi4b_hdmi_l2_s *session);
int raspi4b_hdmi_l2_mask(struct raspi4b_hdmi_l2_s *session);
int raspi4b_hdmi_l2_clear(struct raspi4b_hdmi_l2_s *session);
int raspi4b_hdmi_l2_unmask(struct raspi4b_hdmi_l2_s *session);
int raspi4b_hdmi_l2_take(struct raspi4b_hdmi_l2_s *session,
                         uint32_t *pending);
int raspi4b_hdmi_l2_stop(struct raspi4b_hdmi_l2_s *session);
int raspi4b_hdmi_l2_recover_close(struct raspi4b_hdmi_l2_s *session);
int raspi4b_hdmi_l2_close(struct raspi4b_hdmi_l2_s *session);
/* Explicit legacy control of the L2 GIC parent. Managed HPD/CEC clients use
 * the lease helpers below and are refused while explicit parent state exists. */
int raspi4b_hdmi_l2_controller_parent_attach(
  struct raspi4b_hdmi_l2_controller_s *controller);
int raspi4b_hdmi_l2_controller_parent_enable(
  struct raspi4b_hdmi_l2_controller_s *controller);
int raspi4b_hdmi_l2_controller_parent_disable(
  struct raspi4b_hdmi_l2_controller_s *controller);
int raspi4b_hdmi_l2_controller_parent_detach(
  struct raspi4b_hdmi_l2_controller_s *controller);
int raspi4b_hdmi_l2_controller_parent_recover_close(
  struct raspi4b_hdmi_l2_controller_s *controller);
/* Take a shared lease for managed clients. A lease starts fully masked: it
 * attaches GIC128 only, then arms the parent after the owner has unmasked its
 * child lines. Disarming returns the parent to fully masked without detaching
 * it. Release disarms and detaches only the last lease. */
int raspi4b_hdmi_l2_controller_parent_acquire(
  struct raspi4b_hdmi_l2_controller_s *controller);
int raspi4b_hdmi_l2_controller_parent_arm(
  struct raspi4b_hdmi_l2_controller_s *controller);
int raspi4b_hdmi_l2_controller_parent_disarm(
  struct raspi4b_hdmi_l2_controller_s *controller);
int raspi4b_hdmi_l2_controller_parent_release(
  struct raspi4b_hdmi_l2_controller_s *controller);
int raspi4b_hdmi_l2_set_dispatch(struct raspi4b_hdmi_l2_s *session,
                                 bcm2711_hdmi_l2_dispatch_t dispatch,
                                 void *context);
/* Register one named client on the shared port. HPD and CEC clients use
 * disjoint port-specific L2 lines and share one underlying L2 lease. */
int raspi4b_hdmi_l2_client_start(
  struct raspi4b_hdmi_l2_s *session, unsigned int client,
  bcm2711_hdmi_l2_dispatch_t dispatch, void *context);
int raspi4b_hdmi_l2_client_stop(struct raspi4b_hdmi_l2_s *session,
                                unsigned int client);
int raspi4b_hdmi_l2_controller_close(
  struct raspi4b_hdmi_l2_controller_s *controller);
