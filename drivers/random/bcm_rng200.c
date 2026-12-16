/*
 * Copyright 2019 Broadcom.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 *
 * Adapted from OP-TEE core/drivers/bcm_hwrng.c at
 * bce2f88ab347b28f4149dacef2ad48ac67a500b6. The SinxOS interface
 * serializes access, checks health status and reports timeout errors.
 */

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/stddef.h"

#include "bcm_rng200.h"

#define RNG_CONTROL       0x00u
#define RNG_STATUS        0x18u
#define RNG_DATA          0x20u
#define RNG_COUNT         0x24u
#define RNG_CONTROL_MASK  0x1fffu
#define RNG_ENABLE        0x1u
#define RNG_MASTER_FAIL   (1u << 31)
#define RNG_NIST_FAIL     (1u << 5)
#define RNG_COUNT_MASK    0xffu
#define RNG_POLL_US       10u
#define RNG_TIMEOUT_US    10000u

static mutex_t g_rng_lock = NXMUTEX_INITIALIZER;

int bcm_rng200_read_word(uintptr_t base, uint32_t *value)
{
  uint32_t control;
  uint32_t result = 0;
  unsigned int elapsed;
  int ret;
  int unlock_ret;

  if (base == 0 || (base & 3u) != 0 || base > UINTPTR_MAX - RNG_COUNT ||
      value == NULL)
    {
      return -EINVAL;
    }

  ret = nxmutex_lock(&g_rng_lock);
  if (ret < 0)
    {
      return ret;
    }

  if ((getreg32(base + RNG_STATUS) & (RNG_MASTER_FAIL | RNG_NIST_FAIL)) != 0)
    {
      ret = -EIO;
      goto out;
    }

  control = getreg32(base + RNG_CONTROL);
  if ((control & RNG_CONTROL_MASK) == 0)
    {
      putreg32(control | RNG_ENABLE, base + RNG_CONTROL);
    }
  else if ((control & RNG_ENABLE) == 0)
    {
      ret = -EBUSY;
      goto out;
    }

  ret = -ETIMEDOUT;
  for (elapsed = 0; elapsed < RNG_TIMEOUT_US; elapsed += RNG_POLL_US)
    {
      if ((getreg32(base + RNG_STATUS) &
           (RNG_MASTER_FAIL | RNG_NIST_FAIL)) != 0)
        {
          ret = -EIO;
          break;
        }

      if ((getreg32(base + RNG_COUNT) & RNG_COUNT_MASK) != 0)
        {
          result = getreg32(base + RNG_DATA);
          ret = (getreg32(base + RNG_STATUS) &
                 (RNG_MASTER_FAIL | RNG_NIST_FAIL)) != 0 ? -EIO : 0;
          break;
        }

      up_udelay(RNG_POLL_US);
    }

out:
  unlock_ret = nxmutex_unlock(&g_rng_lock);
  if (ret == 0 && unlock_ret < 0)
    {
      ret = unlock_ret;
    }

  if (ret == 0)
    {
      *value = result;
    }

  return ret;
}
