/****************************************************************************
 * drivers/net/mdio/bcmgenet_mdio.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdint.h"

/* The caller supplies a mapped controller command register. Output is
 * modified only on success. PHY writes are not provided.
 */

int bcmgenet_mdio_read(uintptr_t address, unsigned int phy, unsigned int reg,
                       unsigned int *value);
