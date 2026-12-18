/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "bcm2711_bsc.h"

/* Shared preflight for the core and OS adapter. No MMIO or state mutation. */
int bcm2711_bsc_validate(struct bcm2711_bsc_s *controller,
                         const struct bcm2711_bsc_message_s *messages,
                         unsigned int count, uint32_t *divider);
