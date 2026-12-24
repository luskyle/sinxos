/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_aux_irq_board.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_aux_irq.h"

/* Bind the shared AUX IRQ dispatcher to the Pi 4B runtime DTB and real
 * hardware routing: the validated /soc/aux@7e215000 8-byte block, the
 * level-high GIC line 125 (DT SPI93 + 32), exclusive irq_attach_exclusive /
 * up_enable_irq / up_disable_irq, and direct identity-mapped AUX_IRQ reads.
 *
 * Initialization only validates resources and builds the ops; it performs no
 * MMIO access, no GIC attach and no enable. The caller still owns the AUX
 * clock gate, peripheral routing and every slot's quiesce/handle contract.
 */
int raspi4b_aux_irq_initialize_board(struct raspi4b_aux_irq_s *owner);

/* Install the native ops on an existing owner configuration without
 * validating the DTB. Useful for a caller that already resolved the exact
 * resources. No MMIO or GIC access. */
int raspi4b_aux_irq_board_ops(struct raspi4b_aux_irq_config_s *config);
