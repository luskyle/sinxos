/****************************************************************************
 * drivers/net/bcmgenet/bcmgenet_dma.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdint.h"

/* Caller owns the validated mapped controller and serializes all users.
 * The call can leave a partially stopped controller on failure. Even success
 * is not a buffer-reclamation guarantee; callers must retain DMA buffers
 * until device-specific ownership and recovery have been established.
 */

int bcmgenet_dma_stop(uintptr_t base);
