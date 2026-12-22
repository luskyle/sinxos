/* SPDX-License-Identifier: Apache-2.0 */
#include "sinxos/errno.h"
#include "drivers/media/bcm2711_rpivid_dev.h"
#include "raspi4b_rpivid.h"
#include "raspi4b_rpivid_dev.h"

static struct bcm2711_rpivid_dev_s g_rpivid_dev;

static int rpivid_dev_probe(void *context, struct bcm2711_rpivid_dev_result_s *r)
{
  struct raspi4b_rpivid_probe_result_s native;
  int ret;
  (void)context;
  ret = raspi4b_rpivid_probe_native(&native);
  if (ret < 0) return ret;
  r->identity = native.identity;
  r->clock_enabled_before = native.clock_enabled_before;
  r->clock_enabled_after = native.clock_enabled_after;
  return 0;
}

int raspi4b_rpivid_dev_initialize(void)
{
  static const struct bcm2711_rpivid_dev_ops_s ops = { .probe = rpivid_dev_probe };
  return bcm2711_rpivid_dev_register(&g_rpivid_dev, "/dev/rpivid0", &ops, NULL);
}
