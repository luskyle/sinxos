/****************************************************************************
 * drivers/wireless/bcmf_sdio_interrupt.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "bcmf_firmware.h"

/* Function-2 interrupt state for the BCM43455 SDIO device. The caller owns
 * the active bus and serializes access with its receive worker. The
 * Func2 pending bit comes from CCCR.INTx; the device-side status lives at
 * the SDIO core backplane `intstatus` register. */
struct bcmf_sdio_interrupt_s
{
  struct bcmf_sdio_bus_s *bus;
  uint32_t status_address;
  uint32_t pending;
  unsigned int reads;
  unsigned int clears;
  bool ready;
};

/* Bind the already active bus and the explicitly known SDIO-core status
 * address. No register is accessed here. */
int bcmf_sdio_interrupt_initialize(struct bcmf_sdio_interrupt_s *interrupt,
                                   struct bcmf_sdio_bus_s *bus,
                                   uint32_t status_address);

/* Read CCCR.INTx and the device status, returning 1 when both report a
 * Function-2 receive interrupt, 0 otherwise, or a negative errno. Only that
 * jointly qualified I_RI source is retained for acknowledge; an unqualified
 * device bit and unrelated status bits are never written. */
int bcmf_sdio_interrupt_poll(struct bcmf_sdio_interrupt_s *interrupt,
                             bool *function_pending);

/* Clear the CARD_INT host state and the exact observed I_RI device bit only
 * after the caller has consumed the function interrupt. A failed write or
 * readback leaves the snapshot and reports -EUCLEAN so the caller must
 * recover; the successful host-side clear is not hidden by this return. */
int bcmf_sdio_interrupt_ack(struct bcmf_sdio_interrupt_s *interrupt);
