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

#define V3D_TFU_ICFG   UINT32_C(0x408)
#define V3D_TFU_IIA    UINT32_C(0x40c)
#define V3D_TFU_ICA    UINT32_C(0x410)
#define V3D_TFU_IIS    UINT32_C(0x414)
#define V3D_TFU_IUA    UINT32_C(0x418)
#define V3D_TFU_IOA    UINT32_C(0x41c)
#define V3D_TFU_IOS    UINT32_C(0x420)
#define V3D_TFU_COEF0  UINT32_C(0x424)
#define V3D_TFU_COEF1  UINT32_C(0x428)
#define V3D_TFU_COEF2  UINT32_C(0x42c)
#define V3D_TFU_COEF3  UINT32_C(0x430)
#define V3D_TFU_ICFG_IOC (UINT32_C(1) << 0)
#define V3D_TFU_IOA_FLAGS_MASK UINT32_C(0x7f)

#define V3D_CSD_QUEUED_CFG0 UINT32_C(0x904)
#define V3D_CSD_CFG_COUNT   7u

#define V3D_INT_FRDONE  (UINT32_C(1) << 0)
#define V3D_INT_FLDONE  (UINT32_C(1) << 1)
#define V3D_INT_OUTOMEM (UINT32_C(1) << 2)
#define V3D_INT_GMPV    (UINT32_C(1) << 5)
#define V3D_INT_CSDDONE (UINT32_C(1) << 7)
#define V3D_HUB_INT_TFUC (UINT32_C(1) << 1)
#define V3D_HUB_MMU_ERRORS UINT32_C(0x38)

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
      ops->clean_caches == NULL ||
      core_base == 0 || (core_base & 3u) != 0 ||
      core_base > UINTPTR_MAX - (V3D_CSD_QUEUED_CFG0 +
                                4u * V3D_CSD_CFG_COUNT) || mmu == NULL ||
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

static bool queue_has_no_control_list(
  const struct bcm2711_v3d_queue_submit_s *submit)
{
  return submit->start == 0 && submit->end == 0 && submit->qma == 0 &&
         submit->qms == 0 && submit->qts == 0 && submit->qts_bytes == 0;
}

static int queue_validate_control_list(
  struct bcm2711_v3d_queue_s *session,
  const struct bcm2711_v3d_queue_submit_s *submit)
{
  uint32_t length;
  int ret;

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
  if (submit->kind == BCM2711_V3D_QUEUE_RENDER)
    {
      return submit->qma != 0 || submit->qms != 0 ||
             submit->qts != 0 || submit->qts_bytes != 0 ? -EINVAL : 0;
    }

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
  return ret;
}

static int queue_validate_tfu(
  struct bcm2711_v3d_queue_s *session,
  const struct bcm2711_v3d_queue_submit_s *submit)
{
  const struct bcm2711_v3d_tfu_submit_s *tfu = &submit->args.tfu;
  uint32_t input_format = (tfu->icfg >> 18) & 0xfu;
  uint32_t output_format = (tfu->ioa >> 3) & 0xfu;
  uint32_t width = tfu->ios & 0xffffu;
  uint32_t height = tfu->ios >> 16;
  uint32_t output_address = tfu->ioa & ~V3D_TFU_IOA_FLAGS_MASK;
  int ret;

  if (!queue_has_no_control_list(submit) || tfu->iia == 0 ||
      output_address == 0 || tfu->iia_bytes == 0 || tfu->ioa_bytes == 0 ||
      (tfu->iia & 3u) != 0 || (tfu->ioa & 6u) != 0 ||
      ((tfu->ica == 0) != (tfu->ica_bytes == 0)) ||
      ((tfu->iua == 0) != (tfu->iua_bytes == 0)) ||
      (tfu->ica & 3u) != 0 || (tfu->iua & 3u) != 0)
    {
      return -EINVAL;
    }
  if (width == 0 || height == 0 || width > BCM2711_V3D_TFU_MAX_DIM ||
      height > BCM2711_V3D_TFU_MAX_DIM)
    {
      return -ERANGE;
    }
  if (!(input_format == 0 ||
        (input_format >= 11u && input_format <= 15u)) ||
      output_format < 3u || output_format > 7u ||
      ((tfu->coef[0] & BCM2711_V3D_TFU_COEF0_USECOEF) == 0 &&
       (tfu->coef[1] | tfu->coef[2] | tfu->coef[3]) != 0))
    {
      return -EINVAL;
    }

  ret = bcm2711_v3d_mmu_lookup(session->mmu, tfu->iia, tfu->iia_bytes,
                               false);
  if (ret == 0 && tfu->ica != 0)
    {
      ret = bcm2711_v3d_mmu_lookup(session->mmu, tfu->ica,
                                   tfu->ica_bytes, false);
    }
  if (ret == 0 && tfu->iua != 0)
    {
      ret = bcm2711_v3d_mmu_lookup(session->mmu, tfu->iua,
                                   tfu->iua_bytes, false);
    }
  if (ret == 0)
    {
      ret = bcm2711_v3d_mmu_lookup(session->mmu, output_address,
                                   tfu->ioa_bytes,
                                   true);
    }
  return ret;
}

static int queue_validate_csd(
  struct bcm2711_v3d_queue_s *session,
  const struct bcm2711_v3d_queue_submit_s *submit)
{
  const struct bcm2711_v3d_csd_submit_s *csd = &submit->args.csd;
  uint32_t shader = csd->cfg[5] & BCM2711_V3D_CSD_SHADER_MASK;
  int ret;

  if (!queue_has_no_control_list(submit) ||
      (csd->cfg[0] >> 16) == 0 || (csd->cfg[1] >> 16) == 0 ||
      (csd->cfg[2] >> 16) == 0 || shader == 0 ||
      (shader & 7u) != 0 || csd->shader_bytes == 0 ||
      (csd->shader_bytes & 7u) != 0 || csd->cfg[6] == 0 ||
      (csd->cfg[6] & 3u) != 0 || csd->uniforms_bytes == 0)
    {
      return -EINVAL;
    }
  ret = bcm2711_v3d_mmu_lookup(session->mmu, shader,
                               csd->shader_bytes, false);
  if (ret < 0)
    {
      return ret;
    }
  return bcm2711_v3d_mmu_lookup(session->mmu, csd->cfg[6],
                                csd->uniforms_bytes, false);
}

static int queue_write_tfu(struct bcm2711_v3d_queue_s *session,
                           const struct bcm2711_v3d_tfu_submit_s *tfu)
{
  int ret;

  ret = queue_write(session, V3D_TFU_IIA, tfu->iia);
  if (ret == 0)
    {
      ret = queue_write(session, V3D_TFU_IIS, tfu->iis);
    }
  if (ret == 0)
    {
      ret = queue_write(session, V3D_TFU_ICA, tfu->ica);
    }
  if (ret == 0)
    {
      ret = queue_write(session, V3D_TFU_IUA, tfu->iua);
    }
  if (ret == 0)
    {
      ret = queue_write(session, V3D_TFU_IOA, tfu->ioa);
    }
  if (ret == 0)
    {
      ret = queue_write(session, V3D_TFU_IOS, tfu->ios);
    }
  if (ret == 0)
    {
      ret = queue_write(session, V3D_TFU_COEF0, tfu->coef[0]);
    }
  if (ret == 0 &&
      (tfu->coef[0] & BCM2711_V3D_TFU_COEF0_USECOEF) != 0)
    {
      ret = queue_write(session, V3D_TFU_COEF1, tfu->coef[1]);
      if (ret == 0)
        {
          ret = queue_write(session, V3D_TFU_COEF2, tfu->coef[2]);
        }
      if (ret == 0)
        {
          ret = queue_write(session, V3D_TFU_COEF3, tfu->coef[3]);
        }
    }
  if (ret == 0)
    {
      ret = queue_write(session, V3D_TFU_ICFG,
                        tfu->icfg | V3D_TFU_ICFG_IOC);
    }
  return ret;
}

static int queue_write_csd(struct bcm2711_v3d_queue_s *session,
                           const struct bcm2711_v3d_csd_submit_s *csd)
{
  uint32_t i;
  int ret = 0;

  for (i = 1; i < V3D_CSD_CFG_COUNT; i++)
    {
      ret = queue_write(session, V3D_CSD_QUEUED_CFG0 + 4u * i,
                        csd->cfg[i]);
      if (ret < 0)
        {
          break;
        }
    }
  if (ret == 0)
    {
      ret = queue_write(session, V3D_CSD_QUEUED_CFG0, csd->cfg[0]);
    }
  return ret;
}

static int queue_write_job(struct bcm2711_v3d_queue_s *session,
                           const struct bcm2711_v3d_queue_submit_s *submit)
{
  int ret;

  switch (submit->kind)
    {
      case BCM2711_V3D_QUEUE_BIN:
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
        return ret;

      case BCM2711_V3D_QUEUE_RENDER:
        ret = queue_write(session, V3D_CLE_CT1QBA, submit->start);
        if (ret == 0)
          {
            ret = queue_write(session, V3D_CLE_CT1QEA, submit->end);
          }
        return ret;

      case BCM2711_V3D_QUEUE_TFU:
        return queue_write_tfu(session, &submit->args.tfu);

      case BCM2711_V3D_QUEUE_CSD:
        return queue_write_csd(session, &submit->args.csd);
    }
  return -EINVAL;
}

int bcm2711_v3d_queue_submit(struct bcm2711_v3d_queue_s *session,
                             const struct bcm2711_v3d_queue_submit_s *submit)
{
  uint32_t expected_core = 0;
  uint32_t expected_hub = 0;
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
       submit->kind != BCM2711_V3D_QUEUE_RENDER &&
       submit->kind != BCM2711_V3D_QUEUE_TFU &&
       submit->kind != BCM2711_V3D_QUEUE_CSD) ||
      !session->mmu->active || session->mmu->fault ||
      !session->irq->active || session->irq->fault)
    {
      return -EINVAL;
    }

  switch (submit->kind)
    {
      case BCM2711_V3D_QUEUE_BIN:
        ret = queue_validate_control_list(session, submit);
        expected_core = V3D_INT_FLDONE;
        break;
      case BCM2711_V3D_QUEUE_RENDER:
        ret = queue_validate_control_list(session, submit);
        expected_core = V3D_INT_FRDONE;
        break;
      case BCM2711_V3D_QUEUE_TFU:
        ret = queue_validate_tfu(session, submit);
        expected_hub = V3D_HUB_INT_TFUC;
        break;
      case BCM2711_V3D_QUEUE_CSD:
        ret = queue_validate_csd(session, submit);
        expected_core = V3D_INT_CSDDONE;
        break;
    }
  if (ret < 0)
    {
      return ret;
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
  session->start = (submit->kind == BCM2711_V3D_QUEUE_BIN ||
                    submit->kind == BCM2711_V3D_QUEUE_RENDER) ?
                     submit->start : 0;
  session->end = (submit->kind == BCM2711_V3D_QUEUE_BIN ||
                  submit->kind == BCM2711_V3D_QUEUE_RENDER) ?
                   submit->end : 0;
  session->completion_mask = expected_core;
  session->completion_observed = 0;
  session->completion_hub_mask = expected_hub;
  session->completion_hub_observed = 0;
  session->busy = true;

  ret = queue_write_job(session, submit);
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
  uint32_t fatal_hub = V3D_HUB_MMU_ERRORS;
  uint32_t core;
  uint32_t hub;
  unsigned int i;
  int ret;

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
      if ((hub & fatal_hub) != 0 || (core & V3D_INT_GMPV) != 0)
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
      if ((hub & ~(session->completion_hub_mask | fatal_hub)) != 0)
        {
          return queue_fault(session, -EIO);
        }
      if ((core & session->completion_mask) != 0 ||
          (hub & session->completion_hub_mask) != 0)
        {
          if (session->active_kind == BCM2711_V3D_QUEUE_CSD)
            {
              ret = session->ops->clean_caches(session->context);
              if (ret < 0)
                {
                  return queue_fault(session, ret);
                }
            }
          session->completion_observed = core & session->completion_mask;
          session->completion_hub_observed =
            hub & session->completion_hub_mask;
          session->busy = false;
          session->completion_mask = 0;
          session->completion_hub_mask = 0;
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
  session->completion_hub_mask = 0;
  session->completion_hub_observed = 0;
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
