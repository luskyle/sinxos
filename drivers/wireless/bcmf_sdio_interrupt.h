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
 * the SDIO core backplane `intstatus` register. HOSTINTMASK is the filter
 * of device events allowed to assert Function 2. */
struct bcmf_sdio_interrupt_s
{
  struct bcmf_sdio_bus_s *bus;
  uint32_t status_address;
  uint32_t mask_address;
  uint32_t pending;
  uint32_t last_pending;
  uint32_t last_status;
  uint32_t last_mask;
  unsigned int reads;
  unsigned int clears;
  bool enabled;
  bool armed;
  bool ready;
};

/* Bind the already active bus and the explicitly known SDIO-core status
 * address. No register is accessed here. */
int bcmf_sdio_interrupt_initialize(struct bcmf_sdio_interrupt_s *interrupt,
                                   struct bcmf_sdio_bus_s *bus,
                                   uint32_t status_address);
/* Enable the SDIO-core host interrupt mask before CCCR Function 2. The
 * mask is written and read back; failure leaves enabled false and returns
 * -EUCLEAN when the original mask cannot be verified or the new mask does
 * not stick. */
int bcmf_sdio_interrupt_enable(struct bcmf_sdio_interrupt_s *interrupt,
                               uint32_t mask);
/* Disable all SDIO-core host interrupt sources and read back the mask.
 * This does not call the SDHCI CCCR shutdown; the caller owns that ordered
 * transition. */
int bcmf_sdio_interrupt_disable(struct bcmf_sdio_interrupt_s *interrupt);
/* Start the complete Function-2 notification lifecycle: program the device
 * HOSTINTMASK with readback, then enable CCCR Function 2 and the host
 * CARD_INT path. If CCCR enable fails, the device mask is disabled again.
 */
int bcmf_sdio_interrupt_start(struct bcmf_sdio_interrupt_s *interrupt,
                              uint32_t mask);
/* Disable CCCR Function 2 before clearing HOSTINTMASK. If either stage
 * fails, no register is replayed and the object remains ready for retry. */
int bcmf_sdio_interrupt_stop(struct bcmf_sdio_interrupt_s *interrupt);

/* Read CCCR.INTx and the device status, returning 1 when both report a
 * Function-2 interrupt, 0 otherwise, or a negative errno. Only the
 * HOSTINTMASK-qualified status bits are retained for acknowledge; unrelated
 * status bits are never written. */
int bcmf_sdio_interrupt_poll(struct bcmf_sdio_interrupt_s *interrupt,
                             bool *function_pending);

/* Clear the exact observed HOSTINTMASK-qualified status bits and verify them
 * before re-arming the host CARD_INT state, only after the caller consumed
 * the function interrupt. A device failure leaves the snapshot and host
 * interrupt masked; a failed host ACK leaves the already-cleared device
 * source and reports -EUCLEAN for recovery. */
int bcmf_sdio_interrupt_ack(struct bcmf_sdio_interrupt_s *interrupt);
