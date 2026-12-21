/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_edid.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"

#include "raspi4b_edid.h"
#include "raspi4b_mailbox.h"

int raspi4b_edid_read(struct raspberrypi_edid_s *edid)
{
  uintptr_t base;
  uint32_t bus_address;
  int ret;
  if (edid == NULL)
    {
      return -EINVAL;
    }
  ret = raspi4b_mailbox_initialize(&base, &bus_address);
  if (ret < 0)
    {
      return ret;
    }
  return raspberrypi_edid_read(base, bus_address, edid);
}
