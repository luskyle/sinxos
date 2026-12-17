/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_mailbox.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdint.h"

int raspi4b_mailbox_resources(const void *fdt, unsigned int fdt_size,
                              uintptr_t buffer, uintptr_t *base,
                              uint32_t *bus_address);
int raspi4b_mailbox_initialize(uintptr_t *base, uint32_t *bus_address);
int raspi4b_mailbox_selftest(uint32_t *revision, uint32_t *millidegrees,
                             uint32_t *uart_hz);
