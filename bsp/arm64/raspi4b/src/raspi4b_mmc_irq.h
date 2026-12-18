/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "sinxos/arch/irq.h"

#define RASPI4B_MMC_IRQ 158
#define RASPI4B_MMC_IRQ_EMMC2 0u
#define RASPI4B_MMC_IRQ_SDIO  1u

/* Single-core board routing for the two controllers wired to GIC IRQ158.
 * Callers validate their DTB IRQ and own/mask their controller's signals.
 * Register/unregister are task-context operations, never called by a client
 * ISR. Each ISR checks and acknowledges only its own controller's status.
 * Unregister removes the client even if detaching the last GIC handler fails.
 */

int raspi4b_mmc_irq_register(unsigned int controller, xcpt_t handler, void *arg);
int raspi4b_mmc_irq_unregister(unsigned int controller, xcpt_t handler,
                               void *arg);
