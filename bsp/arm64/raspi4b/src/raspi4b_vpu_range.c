/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_vpu_range.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"

#include "raspi4b_vpu_range.h"

int raspi4b_vpu_range_observe(struct bcm2711_cprman_s *cprman,
                              uint32_t minimum_hz, uint32_t maximum_hz,
                              uint32_t *observed_hz)
{
  struct bcm2711_cprman_clock_info_s info;
  int ret;
  if (cprman == NULL || cprman->identity != cprman || cprman->base == NULL ||
      cprman->oscillator_hz == 0 || observed_hz == NULL || minimum_hz == 0 ||
      minimum_hz > maximum_hz)
    {
      return -EINVAL;
    }
  if (cprman->fault)
    {
      return -EIO;
    }
  ret = bcm2711_cprman_get_clock(cprman, BCM2711_CPRMAN_CLOCK_VPU, &info);
  if (ret < 0)
    {
      return ret;
    }
  if (!info.enabled || info.source == 0 || info.parent_hz == 0 ||
      info.rate_hz == 0 || info.rate_hz > UINT32_MAX ||
      info.rate_hz < minimum_hz || info.rate_hz > maximum_hz)
    {
      return -ERANGE;
    }
  *observed_hz = (uint32_t)info.rate_hz;
  return 0;
}
