/****************************************************************************
 * drivers/gpu/bcm2711_v3d_queue.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Control-list register sequence cross-checked against Linux rpi-6.6.y
 * drivers/gpu/drm/v3d/v3d_sched.c and v3d_regs.h (GPL-2.0+). This is an
 * independent Apache-2.0 bounded queue-control implementation.
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_v3d_queue.h"

#define V3D_CLE_CT0QTS  UINT32_C(0x15c)
#define V3D_CLE_CT0QBA  UINT32_C(0x160)
#define V3D_CLE_CT1QBA  UINT32_C(0x164)
#define V3D_CLE_CT0QEA  UINT32_C(0x168)
#define V3D_CLE_CT1QEA  UINT32_C(0x16c)
#define V3D_CLE_CT0QMA  UINT32_C(0x170)
#define V3D_CLE_CT0QMS  UINT32_C(0x174)
#define V3D_CLE_CT0QTS_ENABLE (UINT32_C(1) << 1)

#define V3D_INT_FRDONE  (UINT32_C(1) << 0)
#define V3D_INT_FLDONE  (UINT32_C(1) << 1)
#define V3D_INT_OUTOMEM (UINT32_C(1) << 2)
#define V3D_INT_GMPV    (UINT32_C(1) << 5)

static bool queue_valid(const struct bcm2711_v3d_queue_s *session)
{
  return session != NULL && session->identity == session &&
         session->ready && session->ops != NULL && session->mmu != NULL &&
         session->irq != NULL;
}

static int queue_fault(struct bcm2711_v3d_queue_s *session, int error)
{
  session->fault = true;
  session->last_error = error;
  return error;
}

static int queue_irq_error(const struct bcm2711_v3d_queue_s *session)
{
  return session->irq->last_error < 0 ? session->irq->last_error : -EIO;
}

static int queue_write(struct bcm2711_v3d_queue_s *session, uint32_t offset,
                       uint32_t value)
{
  return session->ops->write32(session->context,
                               session->core_base + offset, value);
}

int bcm2711_v3d_queue_initialize(
  struct bcm2711_v3d_queue_s *session,
  const struct bcm2711_v3d_queue_ops_s *ops, void *context,
  uintptr_t core_base, struct bcm2711_v3d_mmu_s *mmu,
  struct bcm2711_v3d_irq_s *irq)
{
  struct bcm2711_v3d_queue_s local;

  if (session == NULL || ops == NULL || ops->write32 == NULL ||
      ops->delay_us == NULL || ops->invalidate_caches == NULL ||
      core_base == 0 || (core_base & 3u) != 0 ||
      core_base > UINTPTR_MAX - V3D_CLE_CT0QMS || mmu == NULL ||
      mmu->identity != mmu || !mmu->ready || irq == NULL ||
      irq->identity != irq || !irq->ready)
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
  local.mmu = mmu;
  local.irq = irq;
  local.identity = session;
  local.ready = true;
  *session = local;
  return 0;
}

int bcm2711_v3d_queue_submit(struct bcm2711_v3d_queue_s *session,
                             const struct bcm2711_v3d_queue_submit_s *submit)
{
  uint32_t length;
  uint32_t expected;
  int ret = 0;

  if (!queue_valid(session))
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
  if (session->busy)
    {
      return -EBUSY;
    }
  if (submit == NULL ||
      (submit->kind != BCM2711_V3D_QUEUE_BIN &&
       submit->kind != BCM2711_V3D_QUEUE_RENDER) ||
      !session->mmu->active || session->mmu->fault ||
      !session->irq->active || session->irq->fault)
    {
      return -EINVAL;
    }
  if (submit->start == 0 || submit->end <= submit->start ||
      (submit->start & 3u) != 0 || (submit->end & 3u) != 0)
    {
      return -EINVAL;
    }
  length = submit->end - submit->start;
  if (length > BCM2711_V3D_QUEUE_MAX_LIST_BYTES)
    {
      return -ERANGE;
    }
  /* V3D 4.2 CLE prefetches up to 256 bytes beyond the submitted end.
   * Require that tail to be mapped even though it is not executed. */

  ret = bcm2711_v3d_mmu_lookup(session->mmu, submit->start,
                               length + BCM2711_V3D_CLE_READAHEAD_BYTES,
                               false);
  if (ret < 0)
    {
      return ret;
    }

  if (submit->kind == BCM2711_V3D_QUEUE_BIN)
    {
      if (submit->qma == 0 || submit->qms == 0 ||
          (submit->qma & 3u) != 0 || (submit->qms & 3u) != 0 ||
          submit->qma > UINT32_MAX - submit->qms ||
          (submit->qts == 0 && submit->qts_bytes != 0) ||
          (submit->qts != 0 &&
           (submit->qts_bytes == 0 || (submit->qts & 3u) != 0 ||
            (submit->qts_bytes & 3u) != 0)))
        {
          return -EINVAL;
        }
      ret = bcm2711_v3d_mmu_lookup(session->mmu, submit->qma,
                                  submit->qms, true);
      if (ret == 0 && submit->qts != 0)
        {
          ret = bcm2711_v3d_mmu_lookup(session->mmu, submit->qts,
                                       submit->qts_bytes, true);
        }
      if (ret < 0)
        {
          return ret;
        }
      expected = V3D_INT_FLDONE;
    }
  else
    {
      if (submit->qma != 0 || submit->qms != 0 || submit->qts != 0 ||
          submit->qts_bytes != 0)
        {
          return -EINVAL;
        }
      expected = V3D_INT_FRDONE;
    }

  if (bcm2711_v3d_irq_peek_core(session->irq,
                                BCM2711_V3D_CORE_IRQ_OWNED) != 0 ||
      bcm2711_v3d_irq_peek_hub(session->irq,
                               BCM2711_V3D_HUB_IRQ_OWNED) != 0)
    {
      return -EBUSY;
    }

  ret = session->ops->invalidate_caches(session->context);
  if (ret < 0)
    {
      return queue_fault(session, ret);
    }

  session->active_kind = submit->kind;
  session->start = submit->start;
  session->end = submit->end;
  session->completion_mask = expected;
  session->completion_observed = 0;
  session->busy = true;

  if (submit->kind == BCM2711_V3D_QUEUE_BIN)
    {
      ret = queue_write(session, V3D_CLE_CT0QMA, submit->qma);
      if (ret == 0)
        {
          ret = queue_write(session, V3D_CLE_CT0QMS, submit->qms);
        }
      if (ret == 0 && submit->qts != 0)
        {
          ret = queue_write(session, V3D_CLE_CT0QTS,
                            submit->qts | V3D_CLE_CT0QTS_ENABLE);
        }
      if (ret == 0)
        {
          ret = queue_write(session, V3D_CLE_CT0QBA, submit->start);
        }
      if (ret == 0)
        {
          ret = queue_write(session, V3D_CLE_CT0QEA, submit->end);
        }
    }
  else
    {
      ret = queue_write(session, V3D_CLE_CT1QBA, submit->start);
      if (ret == 0)
        {
          ret = queue_write(session, V3D_CLE_CT1QEA, submit->end);
        }
    }
  if (ret < 0)
    {
      return queue_fault(session, ret);
    }

  session->submitted++;
  return 0;
}

int bcm2711_v3d_queue_wait(struct bcm2711_v3d_queue_s *session,
                           unsigned int timeout_us)
{
  uint32_t fatal_core = V3D_INT_OUTOMEM | V3D_INT_GMPV;
  uint32_t core;
  uint32_t hub;
  unsigned int i;

  if (!queue_valid(session))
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
  if (!session->busy || timeout_us == 0)
    {
      return -EINVAL;
    }
  if (!session->irq->active)
    {
      return queue_fault(session, -EUCLEAN);
    }
  if (session->irq->fault)
    {
      return queue_fault(session, queue_irq_error(session));
    }

  for (i = 0; i < timeout_us; i++)
    {
      if (session->irq->fault)
        {
          return queue_fault(session, queue_irq_error(session));
        }
      core = bcm2711_v3d_irq_take_core(session->irq,
                                       BCM2711_V3D_CORE_IRQ_OWNED);
      hub = bcm2711_v3d_irq_take_hub(session->irq,
                                     BCM2711_V3D_HUB_IRQ_OWNED);
      if (session->irq->fault)
        {
          return queue_fault(session, queue_irq_error(session));
        }
      if ((hub & BCM2711_V3D_HUB_IRQ_OWNED) != 0 ||
          (core & V3D_INT_GMPV) != 0)
        {
          return queue_fault(session, -EIO);
        }
      if ((core & V3D_INT_OUTOMEM) != 0)
        {
          return queue_fault(session, -ENOSPC);
        }
      if ((core & ~(session->completion_mask | fatal_core)) != 0)
        {
          return queue_fault(session, -EIO);
        }
      if ((core & session->completion_mask) != 0)
        {
          session->completion_observed = core & session->completion_mask;
          session->busy = false;
          session->completion_mask = 0;
          session->completed++;
          return 0;
        }
      if (i + 1u < timeout_us)
        {
          session->ops->delay_us(session->context, 1u);
        }
    }

  session->timeouts++;
  return queue_fault(session, -ETIMEDOUT);
}

int bcm2711_v3d_queue_acknowledge_reset(struct bcm2711_v3d_queue_s *session)
{
  if (!queue_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  session->busy = false;
  session->fault = false;
  session->completion_mask = 0;
  session->completion_observed = 0;
  session->last_error = 0;
  return 0;
}

int bcm2711_v3d_queue_close(struct bcm2711_v3d_queue_s *session)
{
  if (!queue_valid(session))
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
  if (session->busy)
    {
      return -EBUSY;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_v3d_queue_recover_close(struct bcm2711_v3d_queue_s *session)
{
  if (!queue_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->busy)
    {
      return -EBUSY;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
