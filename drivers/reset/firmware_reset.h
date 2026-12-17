/****************************************************************************
 * drivers/reset/firmware_reset.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdint.h"

#define FIRMWARE_RESET_ID_USB 0u
#define FIRMWARE_RESET_COUNT  1u

struct firmware_reset_s
{
  uintptr_t mailbox_base;
  uint32_t mailbox_bus_address;
};

int firmware_reset_initialize(struct firmware_reset_s *reset,
                              uintptr_t mailbox_base,
                              uint32_t mailbox_bus_address);
int firmware_reset_assert(struct firmware_reset_s *reset, unsigned int id);
