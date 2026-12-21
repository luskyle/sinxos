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
#include "sinxos/string.h"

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
static struct bcm_rng200_session_s *g_active_session;

static int read_word_locked(uintptr_t base, uint32_t *value)
{
  uint32_t control;
  uint32_t result = 0;
  unsigned int elapsed;
  int ret;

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
  if (ret == 0)
    {
      *value = result;
    }

  return ret;
}

int bcm_rng200_read_word(uintptr_t base, uint32_t *value)
{
  uint32_t result = 0;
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

  if (g_active_session != NULL)
    {
      ret = -EBUSY;
    }
  else
    {
      ret = read_word_locked(base, &result);
    }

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

static int session_health(struct bcm_rng200_session_s *session,
                          uint32_t word)
{
  if (word == 0 || word == UINT32_MAX)
    {
      return -EIO;
    }
  if (session->has_last && word == session->last_word)
    {
      if (++session->repeats >= BCM_RNG200_REPEAT_LIMIT)
        {
          return -EIO;
        }
    }
  else
    {
      session->has_last = true;
      session->last_word = word;
      session->repeats = 1;
    }
  return 0;
}

static bool session_base_valid(uintptr_t base)
{
  return base != 0 && (base & 3u) == 0 && base <= UINTPTR_MAX - RNG_COUNT;
}

int bcm_rng200_session_initialize(struct bcm_rng200_session_s *session,
                                  uintptr_t base)
{
  struct bcm_rng200_session_s local;
  uint32_t status;
  uint32_t control;
  int ret;
  int unlock_ret;

  if (!session_base_valid(base) || session == NULL)
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }

  ret = nxmutex_lock(&g_rng_lock);
  if (ret < 0)
    {
      return ret;
    }
  if (g_active_session != NULL)
    {
      ret = -EBUSY;
    }
  else
    {
      status = getreg32(base + RNG_STATUS);
      control = getreg32(base + RNG_CONTROL);
      if ((status & (RNG_MASTER_FAIL | RNG_NIST_FAIL)) != 0)
        {
          ret = -EIO;
        }
      else if ((control & RNG_CONTROL_MASK) != 0 &&
               (control & RNG_ENABLE) == 0)
        {
          ret = -EBUSY;
        }
      else
        {
          local = (struct bcm_rng200_session_s)
            {
              .identity = session,
              .base = base,
              .original_control = control,
              .expected_control = control,
              .active = true
            };
          ret = 0;
        }
    }
  if (ret == 0)
    {
      *session = local;
      g_active_session = session;
    }
  unlock_ret = nxmutex_unlock(&g_rng_lock);
  if (unlock_ret < 0)
    {
      if (session->identity == session)
        {
          memset(session, 0, sizeof(*session));
          g_active_session = NULL;
        }
      return unlock_ret;
    }
  if (ret < 0)
    {
      return ret;
    }
  return 0;
}

int bcm_rng200_session_read(struct bcm_rng200_session_s *session,
                            uint32_t *value)
{
  uint32_t control;
  uint32_t result = 0;
  int ret;
  int unlock_ret;

  if (session == NULL || value == NULL)
    {
      return -EINVAL;
    }
  if (session->identity != session || !session->active)
    {
      return -ENODEV;
    }
  if (session->fault || session->identity != g_active_session)
    {
      return -EUCLEAN;
    }

  ret = nxmutex_lock(&g_rng_lock);
  if (ret < 0)
    {
      return ret;
    }
  if (g_active_session != session || !session->active)
    {
      ret = -EUCLEAN;
    }
  else if (session->fault)
    {
      ret = -EUCLEAN;
    }
  else
    {
      control = getreg32(session->base + RNG_CONTROL);
      if ((control & RNG_CONTROL_MASK) !=
          (session->expected_control & RNG_CONTROL_MASK))
        {
          ret = -EUCLEAN;
        }
      else if ((control & RNG_CONTROL_MASK) == 0)
        {
          control |= RNG_ENABLE;
          putreg32(control, session->base + RNG_CONTROL);
          uint32_t actual = getreg32(session->base + RNG_CONTROL);
          if (actual != control)
            {
              ret = -EIO;
            }
          else
            {
              session->expected_control = control;
              session->changed = true;
              ret = read_word_locked(session->base, &result);
            }
        }
      else
        {
          ret = read_word_locked(session->base, &result);
        }

      if (ret == 0)
        {
          ret = session_health(session, result);
        }
      if (ret < 0)
        {
          session->fault = true;
        }
    }
  unlock_ret = nxmutex_unlock(&g_rng_lock);
  if (unlock_ret < 0)
    {
      session->fault = true;
    }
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

static int session_close_common(struct bcm_rng200_session_s *session,
                                bool recover)
{
  uint32_t control;
  uint32_t target;
  uint32_t actual;
  uint32_t original_mask;
  uint32_t current_mask;
  int ret;
  int unlock_ret;

  if (session == NULL || session->identity != session ||
      !session->active)
    {
      return -ENODEV;
    }
  if (session->fault && !recover)
    {
      return -EUCLEAN;
    }

  ret = nxmutex_lock(&g_rng_lock);
  if (ret < 0)
    {
      return ret;
    }
  control = getreg32(session->base + RNG_CONTROL);
  current_mask = control & RNG_CONTROL_MASK;
  original_mask = session->original_control & RNG_CONTROL_MASK;
  if (current_mask != (session->expected_control & RNG_CONTROL_MASK) &&
      current_mask != original_mask)
    {
      ret = -EUCLEAN;
      goto fault;
    }

  if (current_mask != original_mask)
    {
      target = (control & ~RNG_CONTROL_MASK) | original_mask;
      putreg32(target, session->base + RNG_CONTROL);
      actual = getreg32(session->base + RNG_CONTROL);
      if (actual != target)
        {
          ret = -EUCLEAN;
          goto fault;
        }
    }

  if (g_active_session == session)
    {
      g_active_session = NULL;
    }
  unlock_ret = nxmutex_unlock(&g_rng_lock);
  if (unlock_ret < 0)
    {
      session->fault = true;
      return unlock_ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;

fault:
  session->fault = true;
  unlock_ret = nxmutex_unlock(&g_rng_lock);
  if (unlock_ret < 0)
    {
      return unlock_ret;
    }
  return ret;
}

int bcm_rng200_session_close(struct bcm_rng200_session_s *session)
{
  return session_close_common(session, false);
}

int bcm_rng200_session_recover_close(struct bcm_rng200_session_s *session)
{
  return session_close_common(session, true);
}
