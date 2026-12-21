/****************************************************************************
 * sinxos/libs/spi/spi_master.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/spi/spi_transfer.h"

/* Error-returning lower-half contract for the generic SPI character driver.
 * It deliberately uses the existing sequence description instead of the
 * void-returning legacy spi_dev_s exchange vtable, whose callbacks cannot
 * report controller, allocation or cleanup failures.
 */
struct spi_master_s;

struct spi_master_ops_s
{
  int (*transfer)(struct spi_master_s *master,
                  const struct spi_sequence_s *sequence);
};

struct spi_master_s
{
  const struct spi_master_ops_s *ops;
};

/* spi_register()/spi_unregister() are declared by spi_transfer.h because
 * SPIIOC_TRANSFER and their public path share the same configured interface.
 * Success registers /dev/spi0../dev/spi99; the caller retains the master,
 * clock and pin resources until unregistration succeeds.
 */
