/****************************************************************************
 * drivers/gpu/bcm2711_v3d_cache.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Register fields and invalidation order cross-checked against Linux
 * rpi-6.6.y drivers/gpu/drm/v3d/v3d_gem.c and v3d_regs.h (GPL-2.0+).
 * This is an independent Apache-2.0 implementation.
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_v3d_cache.h"

#define V3D_CTL_L2TCACTL          UINT32_C(0x030)
#define V3D_L2TCACTL_TMUWCF       (UINT32_C(1) << 8)
#define V3D_L2TCACTL_FLM_MASK     (UINT32_C(3) << 1)
#define V3D_L2TCACTL_FLM_FLUSH    UINT32_C(0)
#define V3D_L2TCACTL_FLM_CLEAN    UINT32_C(2)
#define V3D_L2TCACTL_L2TFLS       (UINT32_C(1) << 0)
#define V3D_L2TCACTL_BUSY_MASK \
  (V3D_L2TCACTL_L2TFLS | V3D_L2TCACTL_TMUWCF)

#define V3D_CTL_SLCACTL           UINT32_C(0x024)
#define V3D_SLCACTL_ALL           UINT32_C(0x0f0f0f0f)
#define V3D_CACHE_MIN_SIZE        (V3D_CTL_L2TCACTL + sizeof(uint32_t))
#define V3D_CACHE_POLL_LIMIT      1000u

static bool cache_valid(const struct bcm2711_v3d_cache_s *session)
{
  return session != NULL && session->identity == session &&
         session->ready && session->ops != NULL;
}

static int cache_read(const struct bcm2711_v3d_cache_s *session,
                      uint32_t offset, uint32_t *value)
{
  return session->ops->read32(session->context,
                              session->core_base + offset, value);
}

static int cache_write(const struct bcm2711_v3d_cache_s *session,
                       uint32_t offset, uint32_t value)
{
  return session->ops->write32(session->context,
                               session->core_base + offset, value);
}

static int cache_fault(struct bcm2711_v3d_cache_s *session, int error)
{
  session->fault = true;
  session->last_error = error;
  return error;
}

static int cache_wait_clear(struct bcm2711_v3d_cache_s *session,
                            uint32_t mask)
{
  uint32_t value;
  unsigned int i;
  int ret;

  for (i = 0; i < V3D_CACHE_POLL_LIMIT; i++)
    {
      ret = cache_read(session, V3D_CTL_L2TCACTL, &value);
      if (ret < 0)
        {
          return cache_fault(session, ret);
        }
      if ((value & mask) == 0)
        {
          return 0;
        }
      if (i + 1u < V3D_CACHE_POLL_LIMIT)
        {
          session->ops->delay_us(session->context, 1u);
        }
    }
  return cache_fault(session, -ETIMEDOUT);
}

int bcm2711_v3d_cache_initialize(struct bcm2711_v3d_cache_s *session,
                                 const struct bcm2711_v3d_cache_ops_s *ops,
                                 void *context, uintptr_t core_base)
{
  struct bcm2711_v3d_cache_s local;
  uint32_t value;
  int ret;

  if (session == NULL || ops == NULL || ops->read32 == NULL ||
      ops->write32 == NULL || ops->delay_us == NULL || core_base == 0 ||
      (core_base & 3u) != 0 ||
      core_base > UINTPTR_MAX - (V3D_CACHE_MIN_SIZE - 1u))
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }

  memset(&local, 0, sizeof(local));
  local.ops = ops;
  local.context = context;
  local.core_base = core_base;
  ret = cache_read(&local, V3D_CTL_L2TCACTL, &value);
  if (ret < 0)
    {
      return ret;
    }
  if ((value & V3D_L2TCACTL_BUSY_MASK) != 0)
    {
      return -EBUSY;
    }

  local.identity = session;
  local.ready = true;
  *session = local;
  return 0;
}

int bcm2711_v3d_cache_start(struct bcm2711_v3d_cache_s *session)
{
  if (!cache_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (session->active)
    {
      return -EBUSY;
    }
  session->active = true;
  return 0;
}

int bcm2711_v3d_cache_invalidate(struct bcm2711_v3d_cache_s *session)
{
  int ret;

  if (!cache_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (!session->active)
    {
      return -EINVAL;
    }

  ret = cache_wait_clear(session, V3D_L2TCACTL_BUSY_MASK);
  if (ret == 0)
    {
      ret = cache_write(session, V3D_CTL_L2TCACTL,
                        V3D_L2TCACTL_L2TFLS |
                        (V3D_L2TCACTL_FLM_FLUSH << 1));
    }
  if (ret == 0)
    {
      ret = cache_write(session, V3D_CTL_SLCACTL, V3D_SLCACTL_ALL);
    }
  if (ret < 0)
    {
      return cache_fault(session, ret);
    }
  session->invalidations++;
  return 0;
}

int bcm2711_v3d_cache_clean(struct bcm2711_v3d_cache_s *session)
{
  int ret;

  if (!cache_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (!session->active)
    {
      return -EINVAL;
    }

  ret = cache_write(session, V3D_CTL_L2TCACTL, V3D_L2TCACTL_TMUWCF);
  if (ret == 0)
    {
      ret = cache_wait_clear(session, V3D_L2TCACTL_TMUWCF);
    }
  if (ret == 0)
    {
      ret = cache_write(session, V3D_CTL_L2TCACTL,
                        V3D_L2TCACTL_L2TFLS |
                        (V3D_L2TCACTL_FLM_CLEAN << 1));
    }
  if (ret == 0)
    {
      ret = cache_wait_clear(session, V3D_L2TCACTL_L2TFLS);
    }
  if (ret < 0)
    {
      return cache_fault(session, ret);
    }
  session->cleans++;
  return 0;
}

int bcm2711_v3d_cache_close(struct bcm2711_v3d_cache_s *session)
{
  int ret;

  if (!cache_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (session->active)
    {
      ret = cache_wait_clear(session, V3D_L2TCACTL_BUSY_MASK);
      if (ret < 0)
        {
          return ret;
        }
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_v3d_cache_recover_close(struct bcm2711_v3d_cache_s *session)
{
  int ret;

  if (!cache_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->active)
    {
      ret = cache_wait_clear(session, V3D_L2TCACTL_BUSY_MASK);
      if (ret < 0)
        {
          return ret;
        }
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
