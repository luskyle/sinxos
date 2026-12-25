/****************************************************************************
 * drivers/media/bcm2711_rpivid_device.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"

#include "bcm2711_rpivid.h"

struct bcm2711_rpivid_device_ops_s
{
  int (*clock_state)(void *context, bool *enabled);
  int (*clock_acquire)(void *context);
  int (*clock_set)(void *context, bool enabled);
  int (*clock_restore)(void *context);
  int (*clock_recover_close)(void *context);
  int (*read_identity)(void *context,
                       struct bcm2711_rpivid_identity_s *identity);
};

struct bcm2711_rpivid_device_s
{
  struct bcm2711_rpivid_device_s *identity;
  const struct bcm2711_rpivid_device_ops_s *ops;
  void *context;
  struct bcm2711_rpivid_identity_s hardware;
  bool clock_original_enabled;
  bool clock_current_enabled;
  bool clock_owned;
  bool ready;
  bool started;
  bool fault;
};

int bcm2711_rpivid_device_initialize(
  struct bcm2711_rpivid_device_s *session,
  const struct bcm2711_rpivid_device_ops_s *ops, void *context);
int bcm2711_rpivid_device_start(struct bcm2711_rpivid_device_s *session);
int bcm2711_rpivid_device_cycle_clock(
  struct bcm2711_rpivid_device_s *session);
int bcm2711_rpivid_device_restore(struct bcm2711_rpivid_device_s *session);
int bcm2711_rpivid_device_close(struct bcm2711_rpivid_device_s *session);
int bcm2711_rpivid_device_recover_close(
  struct bcm2711_rpivid_device_s *session);
