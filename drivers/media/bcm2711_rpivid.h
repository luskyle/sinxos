/****************************************************************************
 * drivers/media/bcm2711_rpivid.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#define BCM2711_RPIVID_INTC_SIZE  UINT32_C(0x00001000)
#define BCM2711_RPIVID_HEVC_SIZE  UINT32_C(0x00010000)
#define BCM2711_RPIVID_IRQ        130u
#define BCM2711_RPIVID_HEVC_CLOCK 11u

struct bcm2711_rpivid_ops_s
{
  int (*read32)(void *context, uintptr_t base, uint32_t offset,
                uint32_t *value);
};

struct bcm2711_rpivid_identity_s
{
  uintptr_t intc_base;
  uintptr_t hevc_base;
  uint32_t ictrl;
  uint32_t version;
  bool active1_status;
  bool active2_status;
};

/* Read-only RPiVid HEVC identification. Both windows must be word aligned,
 * non-overlapping and large enough for the accessed words. Only ICTRL and
 * RPI_VERSION are read; there is no write callback or hardware transition.
 * Identity is published only after both reads succeed and version is not the
 * bus-fault all-ones value. */
int bcm2711_rpivid_read_identity(
  const struct bcm2711_rpivid_ops_s *ops, void *context,
  uintptr_t intc_base, uintptr_t hevc_base,
  struct bcm2711_rpivid_identity_s *identity);
