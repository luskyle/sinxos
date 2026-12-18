/****************************************************************************
 * tests/usb/owner_fixture.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/mutex.h"

extern struct owner_fixture_s
{
  int task;
  bool irq;
  unsigned int locks;
  unsigned int unlocks;
  unsigned int sched_depth;
  int lock_error;
  int unlock_error;
  bool release_on_error;
  void (*after_acquire)(void);
  void (*after_release)(void);
} owner_fixture;
