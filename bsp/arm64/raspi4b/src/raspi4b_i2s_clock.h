/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2s_clock.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/bcm2711_cprman.h"
#include "raspi4b_i2s_bus.h"
#include "raspi4b_i2s_resources.h"

struct raspi4b_i2s_clock_s
{
  struct bcm2711_pcm_clock_s pcm;
  struct bcm2711_pcm_clock_ops_s ops;
  uint32_t parent_hz;
  unsigned int source;
  const struct bcm2711_cprman_s *parent_cprman;
  int cleanup_error;
  bool configured;
  bool held;
};

/* Prepare a resident PCM clock31 adapter for the raspi4b_i2s_platform callbacks
 * below. The caller still owns the verified CPRMAN mapping, exclusive
 * controller/pins and a stable parent_hz/source contract. configure performs
 * no MMIO and is rejected while a prior session remains held; NULL callbacks
 * are rejected.
 */
int raspi4b_i2s_clock_configure(struct raspi4b_i2s_clock_s *clock,
                                uint32_t parent_hz, unsigned int source,
                                const struct bcm2711_pcm_clock_ops_s *ops);
int raspi4b_i2s_clock_configure_observed(
  struct raspi4b_i2s_clock_s *clock, uint32_t parent_hz,
  unsigned int source, const struct bcm2711_pcm_clock_ops_s *ops,
  const struct bcm2711_cprman_s *cprman);

/* These three callbacks match struct raspi4b_i2s_platform_s. acquire admits
 * only clock_id31 and takes the read-only PCM stopped snapshot. set_rate
 * delegates to bcm2711_pcm_clock_set_rate and never invents a stable parent
 * rate. release recovers a faulted PCM clock, stops/restores originals,
 * uninitializes it and only then clears held; any uncertain step retains the
 * object for another owner-authorized release attempt.
 */
int raspi4b_i2s_clock_acquire(void *context,
                              const struct raspi4b_i2s_resources_s *resources);
int raspi4b_i2s_clock_set_rate(void *context, uint32_t requested_hz,
                               uint32_t *actual_hz);
int raspi4b_i2s_clock_release(void *context);
/* Fill an I2S platform callback table with this clock object as context.
 * This grants no controller/pin/parent ownership; configure/acquisition still
 * enforce their own preconditions.
 */
int raspi4b_i2s_clock_platform(struct raspi4b_i2s_clock_s *clock,
                               struct raspi4b_i2s_platform_s *platform);
