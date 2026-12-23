/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_hpd.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpu/bcm2711_hdmi_hpd.h"

#include "raspi4b_hdmi.h"
#include "raspi4b_hdmi_l2.h"

#define RASPI4B_HDMI_HPD_BITS UINT32_C(0x00000600) /* lines 9 and 10 */

struct raspi4b_hdmi_hpd_s
{
  struct raspi4b_hdmi_hpd_s *identity;
  struct bcm2711_hdmi_hpd_s hpd;
  struct raspi4b_hdmi_s *hdmi;
  struct raspi4b_hdmi_l2_s *l2;
  int last_error;
  bool ready;
  bool started;
  bool fault;
};

int raspi4b_hdmi_hpd_initialize(struct raspi4b_hdmi_hpd_s *hpd,
                                struct raspi4b_hdmi_s *hdmi,
                                struct raspi4b_hdmi_l2_s *l2);
/* Start exposes only the two HPD L2 sources; no clock or HDMI MMIO occurs. */
int raspi4b_hdmi_hpd_start(struct raspi4b_hdmi_hpd_s *hpd);
/* Called from ISR context with the connected/removed event bits. */
int raspi4b_hdmi_hpd_irq(struct raspi4b_hdmi_hpd_s *hpd, uint32_t events);
/* Thread-context service: observe HDMI while clock13 is exclusively held. */
int raspi4b_hdmi_hpd_service(struct raspi4b_hdmi_hpd_s *hpd,
                             bool *connected, uint32_t *hotplug);
int raspi4b_hdmi_hpd_stop(struct raspi4b_hdmi_hpd_s *hpd);
int raspi4b_hdmi_hpd_recover_close(struct raspi4b_hdmi_hpd_s *hpd);
int raspi4b_hdmi_hpd_close(struct raspi4b_hdmi_hpd_s *hpd);
