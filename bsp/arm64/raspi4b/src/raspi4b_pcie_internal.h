/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include "raspi4b_pcie.h"

/* Internal hardware bodies. Owner must be held; external callers use the
 * public wrappers, which also reject a retained controller/session.
 */
int raspi4b_pcie_bringup_owned(struct raspi4b_pcie_bringup_result_s *result);
int raspi4b_pcie_xhci_owned(struct raspi4b_pcie_bringup_result_s *result);
int raspi4b_pcie_prepare_xhci(struct raspi4b_pcie_bringup_result_s *bridge,
                             struct raspi4b_pcie_bringup_result_s *capability);
