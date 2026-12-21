/****************************************************************************
 * include/sinxos/spi/spi_transfer.h
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed to the Apache Software Foundation (ASF) under one or more
 * contributor license agreements.  See the NOTICE file distributed with
 * this work for additional information regarding copyright ownership.  The
 * ASF licenses this file to you under the Apache License, Version 2.0 (the
 * "License"); you may not use this file except in compliance with the
 * License.  You may obtain a copy of the License at
 *
 *   http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.  See the
 * License for the specific language governing permissions and limitations
 * under the License.
 *
 ****************************************************************************/

#ifndef __INCLUDE_SINXOS_SPI_TRANSFER_H
#define __INCLUDE_SINXOS_SPI_TRANSFER_H

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/sys/types.h"
#include "sinxos/stdint.h"
#include "sinxos/stdbool.h"

#include "sinxos/fs/ioctl.h"
#include "sinxos/libs/spi/spi.h"

#ifdef CONFIG_SPI_EXCHANGE

/* SPI Character Driver IOCTL Commands **************************************/

/* The SPI driver is intended to support application testing of the SPI bus.
 * The SPI driver simply provides a user-accessible wrapper around the
 * OS internal spi_transfer() function.  The following IOCTL commands to
 * supported by the SPI driver to perform SPI transfers
 */

/* Command:      SPIIOC_TRANSFER
 * Description:  Perform a sequence of SPI transfers
 * Argument:     A reference to an instance of struct spi_sequence_s.
 * Dependencies: CONFIG_SPI_DRIVER
 */

#define SPIIOC_TRANSFER _SPIIOC(0x0001)

/****************************************************************************
 * Public Types
 ****************************************************************************/

/* This describes one SPI transaction as handled by spi_transfer() */

struct spi_trans_s
{
  /* SPI attributes for unique to this transaction */

  bool deselect;            /* De-select after transfer */
#ifdef CONFIG_SPI_CMDDATA
  bool cmd;                 /* true=command; false=data */
#endif
#ifdef CONFIG_SPI_HWFEATURES
  spi_hwfeatures_t hwfeat;  /* H/W features to enable on this transfer */
#endif
  useconds_t delay;         /* Microsecond delay after transfer */

  /* These describe the single data transfer */

  size_t nwords;            /* Number of words in transfer */
  FAR const void *txbuffer; /* Source buffer for TX transfer */
  FAR void *rxbuffer;       /* Sink buffer for RX transfer */
};

/* This describes a sequence of SPI transactions as handled by spi_transfer.
 *
 * Example usage:
 *   struct spi_trans_s mytrans[5];
 *   struct spi_sequence_s myseq;
 *   ...
 *   myseq.ntrans = 5;
 *   myseq.trans  = mytrans;
 *   ...
 *   int ret = spi_transfer(spi, myseq);
 *   ...
 */

struct spi_sequence_s
{
  /* Properties that are fixed throughout the transfer */

  uint32_t dev;                /* See enum spi_devtype_e */
  uint8_t mode;                /* See enum spi_mode_e */
  uint8_t nbits;               /* Number of bits */
  uint8_t ntrans;              /* Number of transactions */
  uint32_t frequency;          /* SPI frequency (Hz) */
#ifdef CONFIG_SPI_DELAY_CONTROL
  uint32_t a;                  /* Arguments to setdelay() */
  uint32_t b;
  uint32_t c;
  uint32_t i;
#endif

  /* A pointer to the list of transfers to be be performed. */

  FAR struct spi_trans_s *trans;
};

/****************************************************************************
 * Public Functions Definitions
 ****************************************************************************/

/****************************************************************************
 * Name: spi_transfer
 *
 * Description:
 *   This is a helper function that can be used to encapsulate and manage
 *   a sequence of SPI transfers.  The SPI bus will be locked and the
 *   SPI device selected for the duration of the transfers.
 *
 * Input Parameters:
 *   spi - An instance of the SPI device to use for the transfer
 *   seq - Describes the sequence of transfers.
 *
 * Returned Value:
 *   Zero (OK) on success; a negated errno value on failure.
 *
 ****************************************************************************/

int spi_transfer(FAR struct spi_dev_s *spi, FAR struct spi_sequence_s *seq);

/****************************************************************************
 * Name: spi_register
 *
 * Description:
 *   Create and register the SPI character driver.
 *
 *   The SPI character driver exposes one configured error-returning
 *   spi_master_s through bounded SPIIOC_TRANSFER requests.  It validates
 *   descriptor structure before calling the lower half and keeps open-handle,
 *   unregistration and VFS-failure ownership explicit.
 *
 * Input Parameters:
 *   master - An initialized error-returning SPI master
 *   bus - The SPI bus number.  This will be used as the SPI device minor
 *     number.  The SPI character device will be registered as /dev/spiN
 *     where N is the minor number
 *
 * Returned Value:
 *   Zero on success; a negated errno value on failure.  spi_unregister()
 *   refuses open handles and reports an uncertain VFS removal as a retained
 *   quarantine rather than releasing the caller's lower-half resources.
 *
 ****************************************************************************/

#ifdef CONFIG_SPI_DRIVER
struct spi_master_s;
int spi_register(FAR struct spi_master_s *master, int bus);
int spi_unregister(FAR struct spi_master_s *master);
#endif

#undef EXTERN
#if defined(__cplusplus)
#define EXTERN extern "C"
extern "C"
{
#else
#define EXTERN extern
#endif

#undef EXTERN
#if defined(__cplusplus)
}
#endif

#endif /* CONFIG_SPI_EXCHANGE */
#endif /* __INCLUDE_SINXOS_SPI_TRANSFER_H */
