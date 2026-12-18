/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pcie_owner.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "raspi4b_pcie_internal.h"
#include "raspi4b_xhci_owner.h"
#ifdef CONFIG_RASPI4B_XHCI_SELFTEST
#include "raspi4b_xhci.h"
#endif

static int admission(void)
{
  if (!raspi4b_xhci_owner_held()) { return -EPERM; }
#ifdef CONFIG_RASPI4B_XHCI_SELFTEST
  return raspi4b_xhci_admit_pcie();
#else
  return 0;
#endif
}

static int probe(struct raspi4b_pcie_bringup_result_s *result,
                  int (*body)(struct raspi4b_pcie_bringup_result_s *))
{
  if (result == NULL) { return -EINVAL; }
  memset(result, 0, sizeof(*result));
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  int ret = owner->lock(owner->context);
  if (ret == 0)
    {
      ret = admission();
      if (ret == 0) { ret = body(result); }
      if (owner->unlock(owner->context) != 0) { ret = -EUCLEAN; }
    }
  result->error = ret > 0 ? -EIO : ret;
  return result->error;
}

int raspi4b_pcie_bringup_selftest(struct raspi4b_pcie_bringup_result_s *result)
{ return probe(result, raspi4b_pcie_bringup_owned); }

int raspi4b_pcie_xhci_selftest(struct raspi4b_pcie_bringup_result_s *result)
{ return probe(result, raspi4b_pcie_xhci_owned); }

int raspi4b_pcie_prepare_xhci(struct raspi4b_pcie_bringup_result_s *bridge,
                             struct raspi4b_pcie_bringup_result_s *capability)
{
  if (bridge == NULL || capability == NULL) { return -EINVAL; }
  memset(bridge, 0, sizeof(*bridge));
  memset(capability, 0, sizeof(*capability));
  int ret = admission();
  if (ret == 0) { ret = raspi4b_pcie_bringup_owned(bridge); }
  if (ret == 0) { ret = raspi4b_pcie_xhci_owned(capability); }
  return ret > 0 ? -EIO : ret;
}
