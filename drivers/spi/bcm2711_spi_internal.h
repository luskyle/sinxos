/****************************************************************************
 * drivers/spi/bcm2711_spi_internal.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "bcm2711_spi.h"

/* Read-only request/state preflight, shared by the register core and the
 * task sequence adapter. Does not read MMIO or reserve resources.
 */
int bcm2711_spi_validate(struct bcm2711_spi_s *controller,
                          const struct bcm2711_spi_transfer_s *transfer,
                          uint32_t *divider);
