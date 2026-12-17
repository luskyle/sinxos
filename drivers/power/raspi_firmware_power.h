/****************************************************************************
 * drivers/power/raspi_firmware_power.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

/* Indices 0..22 are device-tree power-domain indices. The mailbox request uses
 * the VideoCore firmware domain ID (index plus one).
 */

#define RASPI_FIRMWARE_POWER_MIN 0u
#define RASPI_FIRMWARE_POWER_MAX 22u

struct raspi_firmware_power_s
{
  uintptr_t mailbox_base;
  uint32_t mailbox_bus_address;
};

int raspi_firmware_power_initialize(struct raspi_firmware_power_s *power,
                                    uintptr_t mailbox_base,
                                    uint32_t mailbox_bus_address);
int raspi_firmware_power_get_state(struct raspi_firmware_power_s *power,
                                   unsigned int domain, bool *on,
                                   bool *exists);
int raspi_firmware_power_set_state(struct raspi_firmware_power_s *power,
                                   unsigned int domain, bool on,
                                   bool *result_on, bool *exists);
