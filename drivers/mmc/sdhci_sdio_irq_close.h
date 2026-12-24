/****************************************************************************
 * drivers/mmc/sdhci_sdio_irq_close.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sdhci_sdio.h"

/* A board can supply this callback to detach its shared IRQ route only after
 * the SDIO controller has verified that CCCR and CARD_INT masks are closed.
 * The callback returns 0, or a negative errno when route teardown fails. */
typedef int (*sdhci_sdio_irq_unregister_s)(void *context);

int sdhci_sdio_irq_close(struct sdhci_sdio_host_s *host,
                         sdhci_sdio_irq_unregister_s unregister,
                         void *context);
