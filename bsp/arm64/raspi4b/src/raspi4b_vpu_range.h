/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_vpu_range.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/bcm2711_cprman.h"

/* Read-only boundary check for a caller-supplied continuous VPU range.
 * Callers retain ownership of the continuous guarantee for the whole session
 * and every failure/recovery path.  This function only observes CPRMAN once;
 * it cannot prove continuity, prevent firmware changes, or create a lease.
 * It writes no VPU/PLL/gate register and publishes observed_hz only on success.
 */
int raspi4b_vpu_range_observe(struct bcm2711_cprman_s *cprman,
                              uint32_t minimum_hz, uint32_t maximum_hz,
                              uint32_t *observed_hz);
