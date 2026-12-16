/****************************************************************************
 * drivers/watchdog/bcm_pm_reset.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

int bcm_pm_reset(uintptr_t base, size_t size);
