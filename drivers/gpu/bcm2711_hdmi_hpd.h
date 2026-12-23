/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_hpd.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2711_HDMI_HPD_EVENT_CONNECTED  (UINT32_C(1) << 0)
#define BCM2711_HDMI_HPD_EVENT_REMOVED    (UINT32_C(1) << 1)
#define BCM2711_HDMI_HPD_EVENT_ALL        (UINT32_C(1) | UINT32_C(2))

struct bcm2711_hdmi_hpd_ops_s
{
  /* Thread-context observation of the HDMI core. Must return a complete
   * observed status or a negative error. */
  int (*observe)(void *context, uint32_t *hotplug, bool *connected);
  void *context;
};

struct bcm2711_hdmi_hpd_s
{
  struct bcm2711_hdmi_hpd_s *identity;
  struct bcm2711_hdmi_hpd_ops_s ops;
  uint32_t pending;
  uint32_t observed;
  uint32_t hotplug;
  uint64_t services;
  int last_error;
  bool ready;
  bool connected;
  bool status_valid;
  bool fault;
};

/* Bind the two edge events defined by the Pi 4B HDMI hpd-connected and
 * hpd-removed L2 sources. No MMIO, clock or interrupt operation occurs. */
int bcm2711_hdmi_hpd_initialize(struct bcm2711_hdmi_hpd_s *hpd,
                                const struct bcm2711_hdmi_hpd_ops_s *ops);

/* Interrupt-context latch for the two HPD events. Unknown or zero events are
 * rejected; repeated edges merge in pending until service consumes them. */
int bcm2711_hdmi_hpd_irq(struct bcm2711_hdmi_hpd_s *hpd,
                         uint32_t events);
int bcm2711_hdmi_hpd_peek(const struct bcm2711_hdmi_hpd_s *hpd);

/* Observe the current HDMI hotplug state without consuming a pending edge.
 * This is used for initial display discovery and does not alter pending. */
int bcm2711_hdmi_hpd_observe(struct bcm2711_hdmi_hpd_s *hpd,
                             bool *connected, uint32_t *hotplug);

/* Thread-context service: consume latched HPD edges, perform one complete
 * observation, and publish the result only on success. Observation failure
 * restores pending and keeps the previous published status. */
int bcm2711_hdmi_hpd_service(struct bcm2711_hdmi_hpd_s *hpd,
                             bool *connected, uint32_t *hotplug);
/* Service one explicit HPD event source (normal or removed line), without
 * requiring the caller to construct the combined bit mask. */
int bcm2711_hdmi_hpd_service_line(struct bcm2711_hdmi_hpd_s *hpd,
                                  unsigned int line, bool *connected,
                                  uint32_t *hotplug);
int bcm2711_hdmi_hpd_recover_close(struct bcm2711_hdmi_hpd_s *hpd);
int bcm2711_hdmi_hpd_uninitialize(struct bcm2711_hdmi_hpd_s *hpd);
