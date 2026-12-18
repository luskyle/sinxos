/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include "test_kernel.h"
#define MSEC2TICK(ms) ((ms) / 10u)
int clock_systime_timespec(struct timespec *);
