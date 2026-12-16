/*
 * Copyright 2019 Broadcom.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include "sinxos/stdint.h"

/* The caller must validate and map the controller and ensure exclusive
 * ownership. On success a raw word is returned; it is not credited as
 * entropy. The output is unchanged on failure.
 */

int bcm_rng200_read_word(uintptr_t base, uint32_t *value);

struct bcm_rng200_dev_s
{
  uintptr_t base;
};

/* The caller owns dev for the lifetime of the registered device. Reads are
 * capped at 128 bytes and may return short; nonblocking opens are unsupported.
 */

int bcm_rng200_register(const char *path, struct bcm_rng200_dev_s *dev);
