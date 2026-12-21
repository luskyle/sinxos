/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rng200.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/random/bcm_rng200.h"

int raspi4b_rng200_register(void);

/* Validate the runtime DTB and start the controlled RNG session.  The caller
 * must own the controller and serialize all use; this performs no boot
 * registration, entropy-pool credit or cryptographic certification. */
int raspi4b_rng200_session_initialize(struct bcm_rng200_session_s *session,
                                      const void *fdt, unsigned int fdt_size);

#ifdef CONFIG_RASPI4B_RNG200_SELFTEST
int raspi4b_rng200_selftest(void);
#endif
