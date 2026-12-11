/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_emmc2_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"

#include "raspi4b_emmc2.h"

int raspi4b_emmc2_selftest(struct raspi4b_emmc2_info_s *info)
{
  if (raspi4b_emmc2_probe(NULL) != -EINVAL)
    {
      return -EIO;
    }

  return raspi4b_emmc2_probe(info);
}
