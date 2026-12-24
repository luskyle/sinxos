/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_sdio_hal.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/mmc/sdhci_sdio.h"

/* Board-private HAL shared by diagnostics and resident WLAN transport.
 * Ownership serializes all access to the same controller and shared IRQ.
 * claim/release are local-IRQ protected; release requires verified cleanup.
 */
int raspi4b_sdio_claim(void);
void raspi4b_sdio_release(void);
uint32_t raspi4b_sdio_reg_read(void *context, unsigned int offset);
void raspi4b_sdio_reg_write(void *context, unsigned int offset, uint32_t value);
void raspi4b_sdio_delay(void *context, unsigned int microseconds);
int raspi4b_sdio_io_reset(struct sdhci_sdio_host_s *host);
int raspi4b_sdio_function1_enable(struct sdhci_sdio_host_s *host,
                                 bool *changed, bool *was_enabled);
int raspi4b_sdio_irq_setup(struct sdhci_sdio_host_s *host, unsigned int irq);
/* Optional IRQ-safe consumer wake for CARD_INT. The callback must not
 * access SDIO registers and is invoked while the host event lock is held. */
int raspi4b_sdio_irq_set_wake(int (*wake)(void));
int raspi4b_sdio_irq_release(struct sdhci_sdio_host_s *host);

/* Diagnostic ownership invalidates the stopped host left by WLAN close.
 * Only call after a successful claim; never from another active owner.
 */
void raspi4b_sdio_wifi_invalidate_host(void);
