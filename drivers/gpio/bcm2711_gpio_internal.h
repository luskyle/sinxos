/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include "sinxos/libs/spinlock.h"

/* GPIO and pinctrl serialize fields sharing a register and pin ownership. */
extern spinlock_t g_bcm2711_gpio_lock;
