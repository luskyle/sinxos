/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_spi_boot.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_spi_node.h"

#define RASPI4B_SPI_BOOT_COUNT 7u
#define RASPI4B_SPI_BOOT_PARENT_MIN_HZ 250000000u
#define RASPI4B_SPI_BOOT_PARENT_MAX_HZ 500000000u

struct raspi4b_spi_boot_s
{
  struct raspi4b_spi_boot_s *identity;
  struct raspi4b_spi_node_s nodes[RASPI4B_SPI_BOOT_COUNT];
  unsigned int mask;
  int last_error;
  bool ready;
  bool fault;
};

struct raspi4b_spi_boot_status_s
{
  unsigned int buses;
  int last_error;
  bool ready;
  bool fault;
};

/* Register every FDT-enabled normal SPI0/3/4/5/6 bus using the explicit
 * 250..500 MHz VPU parent contract. Bus2 is the separate AUX SPI controller
 * and is not touched. Disabled nodes are skipped; other failures roll back
 * all earlier nodes. A cleanup failure retains the composition for recovery.
 * No transfer, reset, scan or client open occurs. */
int raspi4b_spi_boot_start(void);
int raspi4b_spi_boot_close(void);
int raspi4b_spi_boot_recover_close(void);
int raspi4b_spi_boot_status(struct raspi4b_spi_boot_status_s *status);

int raspi4b_spi_boot_initialize(struct raspi4b_spi_boot_s *boot);
int raspi4b_spi_boot_shutdown(struct raspi4b_spi_boot_s *boot,
                              bool recover);
