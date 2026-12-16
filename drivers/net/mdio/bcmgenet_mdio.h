/****************************************************************************
 * drivers/net/mdio/bcmgenet_mdio.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdint.h"

/* The caller supplies a mapped controller command register and owns PHY
 * configuration. Read output is modified only on success. An error after
 * submitting a write does not prove that the PHY was unchanged; do not
 * retry blindly.
 */

int bcmgenet_mdio_read(uintptr_t address, unsigned int phy, unsigned int reg,
                       unsigned int *value);
int bcmgenet_mdio_write(uintptr_t address, unsigned int phy, unsigned int reg,
                        uint16_t value);
