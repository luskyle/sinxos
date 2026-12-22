/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "sinxos/libs/mutex.h"

#include "bcm2711_rpivid.h"

struct bcm2711_rpivid_dev_result_s
{
  struct bcm2711_rpivid_identity_s identity;
  bool clock_enabled_before;
  bool clock_enabled_after;
};

struct bcm2711_rpivid_dev_ops_s
{
  int (*probe)(void *context, struct bcm2711_rpivid_dev_result_s *result);
};

struct bcm2711_rpivid_dev_s
{
  struct bcm2711_rpivid_dev_s *identity;
  mutex_t lock;
  const struct bcm2711_rpivid_dev_ops_s *ops;
  void *context;
  char path[32];
  uint32_t opens;
  bool registered;
};

int bcm2711_rpivid_dev_register(struct bcm2711_rpivid_dev_s *dev,
                                const char *path,
                                const struct bcm2711_rpivid_dev_ops_s *ops,
                                void *context);
int bcm2711_rpivid_dev_unregister(struct bcm2711_rpivid_dev_s *dev);
