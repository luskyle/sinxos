/****************************************************************************
 * drivers/media/bcm2711_rpivid_phase2.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid_phase2.h"

#define PURBASE        UINT32_C(0x8000)
#define PURSTRIDE      UINT32_C(0x8004)
#define COEFFRBASE     UINT32_C(0x8008)
#define COEFFRSTRIDE   UINT32_C(0x800c)
#define NUMROWS        UINT32_C(0x8010)
#define CONFIG2        UINT32_C(0x8014)
#define OUTYBASE       UINT32_C(0x8018)
#define OUTYSTRIDE     UINT32_C(0x801c)
#define OUTCBASE       UINT32_C(0x8020)
#define OUTCSTRIDE     UINT32_C(0x8024)
#define FRAMESIZE      UINT32_C(0x802c)
#define MVBASE         UINT32_C(0x8030)
#define MVSTRIDE       UINT32_C(0x8034)
#define COLBASE        UINT32_C(0x8038)
#define COLSTRIDE      UINT32_C(0x803c)
#define CURRPOC        UINT32_C(0x8040)
#define REFBASE        UINT32_C(0x9000)
#define SURFACE_LIMIT  (32u * 1024u * 1024u)

static int rpivid_phase2_valid(const struct bcm2711_rpivid_phase2_s *session)
{
  return session != NULL && session->identity == session && session->ready &&
         session->ops != NULL && session->ops->write32 != NULL;
}

static bool rpivid_phase2_range(uint64_t address, size_t size)
{
  return address != 0 && size != 0 &&
         (address & (BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u)) == 0 &&
         address < BCM2711_RPIVID_COMMAND_DEVICE_LIMIT &&
         (uint64_t)size <= BCM2711_RPIVID_COMMAND_DEVICE_LIMIT - address;
}

static void rpivid_phase2_add(struct bcm2711_rpivid_phase2_plan_s *plan,
                              uint32_t offset, uint32_t value)
{
  plan->writes[plan->count].offset = offset;
  plan->writes[plan->count].value = value;
  plan->count++;
}

static int rpivid_phase2_prepare_internal(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const struct bcm2711_rpivid_phase1_plan_s *phase1,
  const struct bcm2711_rpivid_phase2_output_s *output,
  const struct bcm2711_rpivid_phase2_aux_s *aux,
  const struct bcm2711_rpivid_phase2_references_s *references,
  struct bcm2711_rpivid_phase2_plan_s *plan)
{
  struct bcm2711_rpivid_phase2_plan_s local;
  uint32_t aligned_height;
  uint32_t aligned_width;
  uint32_t minimum_column;
  uint64_t frame_stride;
  uint64_t minimum_size;
  uint64_t chroma_offset;
  uint64_t aux_stride = 0;
  uint64_t aux_size = 0;
  uint32_t config2;
  uint64_t collocated_aux = 0;
  unsigned int reference;

  if (sps == NULL || pps == NULL || slice == NULL || phase1 == NULL ||
      output == NULL || plan == NULL || pps->sps_id != sps->sps_id ||
      slice->pps_id != pps->pps_id || phase1->cmd_count == 0 ||
      phase1->pu_base == 0 || phase1->pu_stride == 0 ||
      phase1->coeff_base == 0 || phase1->coeff_stride == 0)
    {
      return -EINVAL;
    }
  if (!slice->first_slice_segment_in_pic ||
      slice->dependent_slice_segment ||
      sps->separate_colour_plane || sps->chroma_format_idc != 1u ||
      sps->bit_depth_luma_minus8 != sps->bit_depth_chroma_minus8 ||
      (sps->bit_depth_luma_minus8 != 0u &&
       sps->bit_depth_luma_minus8 != 2u))
    {
      return -ENOTSUP;
    }
  if (slice->nal_unit_type >= BCM2711_RPIVID_HEVC_NAL_BLA_W_LP &&
      slice->nal_unit_type <= BCM2711_RPIVID_HEVC_NAL_CRA)
    {
      if (slice->slice_type != 2u ||
          (references != NULL && references->valid_mask != 0))
        {
          return slice->slice_type != 2u ? -ENOTSUP : -EINVAL;
        }
    }
  else if ((slice->nal_unit_type == BCM2711_RPIVID_HEVC_NAL_TRAIL_N ||
            slice->nal_unit_type == BCM2711_RPIVID_HEVC_NAL_TRAIL_R ||
            slice->nal_unit_type == BCM2711_RPIVID_HEVC_NAL_RASL_N ||
            slice->nal_unit_type == BCM2711_RPIVID_HEVC_NAL_RASL_R) &&
           (slice->slice_type == 0u || slice->slice_type == 1u ||
            slice->slice_type == 2u) &&
           references != NULL)
    {
      if ((slice->slice_type == 0u || slice->slice_type == 1u) &&
          slice->slice_temporal_mvp_enabled &&
          (references->collocated_index >= 16u ||
           (references->valid_mask &
            (UINT16_C(1) << references->collocated_index)) == 0))
        {
          return references->valid_mask == 0 ? -ENODATA : -ERANGE;
        }
      if (slice->slice_type == 2u && slice->slice_temporal_mvp_enabled)
        {
          return -ENOTSUP;
        }
    }
  else
    {
      return -ENOTSUP;
    }
  if (sps->width == 0 || sps->height == 0 || sps->width > 4096u ||
      sps->height > 4096u || sps->log2_ctb_size > 6u)
    {
      return -ERANGE;
    }

  aligned_height = (sps->height + 15u) & ~15u;
  if (sps->bit_depth_luma_minus8 == 0u)
    {
      aligned_width = (sps->width + 127u) & ~127u;
    }
  else
    {
      aligned_width = (((sps->width + 2u) / 3u + 31u) & ~31u) * 3u;
    }
  minimum_column = aligned_height * 3u / 2u;
  if (output->column_bytes < minimum_column ||
      output->column_bytes > minimum_column * 2u)
    {
      return -EINVAL;
    }
  frame_stride = (uint64_t)output->column_bytes * 128u;
  minimum_size = (uint64_t)output->column_bytes * aligned_width;
  if (sps->bit_depth_luma_minus8 == 2u)
    {
      minimum_size = minimum_size * 4u / 3u;
    }
  chroma_offset = (uint64_t)aligned_height * 128u;
  if (frame_stride > UINT32_MAX || minimum_size > SURFACE_LIMIT ||
      output->size < minimum_size || output->size > SURFACE_LIMIT ||
      chroma_offset >= output->size ||
      !rpivid_phase2_range(output->address, output->size) ||
      !rpivid_phase2_range(output->address + chroma_offset,
                           output->size - chroma_offset))
    {
      return -ERANGE;
    }

  if (sps->temporal_mvp_enabled)
    {
      uint64_t aligned_aux_height = (uint64_t)(sps->height + 63u) & ~UINT64_C(63);

      aux_stride = (uint64_t)(sps->width + 63u) & ~UINT64_C(63);
      aux_size = aux_stride * (aligned_aux_height >> 4);
      if (aux == NULL || aux->size < aux_size ||
          !rpivid_phase2_range(aux->address, aux->size))
        {
          return -EINVAL;
        }
    }
  if (references != NULL)
    {
      for (reference = 0; reference < BCM2711_RPIVID_PHASE2_REFERENCES;
           reference++)
        {
          const struct bcm2711_rpivid_phase2_reference_s *input =
            &references->reference[reference];

          if ((references->valid_mask & (UINT16_C(1) << reference)) == 0)
            {
              continue;
            }
          if (input->size < minimum_size || input->size > SURFACE_LIMIT ||
              !rpivid_phase2_range(input->address, input->size) ||
              !rpivid_phase2_range(input->address + chroma_offset,
                                   input->size - chroma_offset))
            {
              return -ERANGE;
            }
        }
      if (slice->slice_temporal_mvp_enabled)
        {
          const struct bcm2711_rpivid_phase2_reference_s *collocated =
            &references->reference[references->collocated_index];

          if (collocated->aux_size < aux_size ||
              !rpivid_phase2_range(collocated->aux_address,
                                   collocated->aux_size))
            {
              return -ERANGE;
            }
          collocated_aux = collocated->aux_address;
        }
    }
  else if (slice->slice_temporal_mvp_enabled)
    {
      return -EINVAL;
    }

  config2 = ((uint32_t)(sps->bit_depth_luma_minus8 + 8u) << 0) |
            ((uint32_t)(sps->bit_depth_chroma_minus8 + 8u) << 4) |
            ((uint32_t)sps->log2_ctb_size << 10) |
            ((uint32_t)pps->constrained_intra_pred << 13) |
            ((uint32_t)sps->strong_intra_smoothing_enabled << 14) |
            ((uint32_t)sps->temporal_mvp_enabled << 15) |
            ((uint32_t)(pps->log2_parallel_merge_level_minus2 + 2u) << 16) |
            (((uint32_t)pps->cb_qp_offset & 31u) << 21) |
            (((uint32_t)pps->cr_qp_offset & 31u) << 26);
  if (sps->bit_depth_luma_minus8 != 0u)
    {
      config2 |= UINT32_C(1) << 8;
    }
  if (sps->bit_depth_chroma_minus8 != 0u)
    {
      config2 |= UINT32_C(1) << 9;
    }

  memset(&local, 0, sizeof(local));
  local.config2 = config2;
  local.frame_stride_encoded = (uint32_t)(frame_stride >> 6);
  local.colmv_stride_encoded = (uint32_t)(aux_stride >> 6);
  local.num_rows = (sps->height +
                    ((1u << sps->log2_ctb_size) - 1u)) >> sps->log2_ctb_size;
  rpivid_phase2_add(&local, PURBASE, phase1->pu_base);
  rpivid_phase2_add(&local, PURSTRIDE, phase1->pu_stride);
  rpivid_phase2_add(&local, COEFFRBASE, phase1->coeff_base);
  rpivid_phase2_add(&local, COEFFRSTRIDE, phase1->coeff_stride);
  rpivid_phase2_add(&local, OUTYBASE, (uint32_t)(output->address >> 6));
  rpivid_phase2_add(&local, OUTCBASE,
                    (uint32_t)((output->address + chroma_offset) >> 6));
  rpivid_phase2_add(&local, OUTYSTRIDE, local.frame_stride_encoded);
  rpivid_phase2_add(&local, OUTCSTRIDE, local.frame_stride_encoded);
  for (reference = 0; reference < 16; reference++)
    {
      uint64_t reference_address = output->address;

      if (references != NULL &&
          (references->valid_mask & (UINT16_C(1) << reference)) != 0)
        {
          reference_address = references->reference[reference].address;
        }
      rpivid_phase2_add(&local, REFBASE + 16u * reference,
                        (uint32_t)(reference_address >> 6));
      rpivid_phase2_add(&local, REFBASE + 16u * reference + 4u,
                        local.frame_stride_encoded);
      rpivid_phase2_add(&local, REFBASE + 16u * reference + 8u,
                        (uint32_t)((reference_address + chroma_offset) >> 6));
      rpivid_phase2_add(&local, REFBASE + 16u * reference + 12u,
                        local.frame_stride_encoded);
    }
  rpivid_phase2_add(&local, CONFIG2, config2);
  rpivid_phase2_add(&local, FRAMESIZE,
                    (sps->height << 16) | (sps->width & 0xffffu));
  rpivid_phase2_add(&local, CURRPOC,
                    references == NULL ? 0u :
                    (uint32_t)references->current_poc);
  rpivid_phase2_add(&local, COLSTRIDE, local.colmv_stride_encoded);
  rpivid_phase2_add(&local, MVSTRIDE, local.colmv_stride_encoded);
  rpivid_phase2_add(&local, MVBASE,
                    sps->temporal_mvp_enabled ?
                    (uint32_t)(aux->address >> 6) : 0u);
  rpivid_phase2_add(&local, COLBASE, 0u);
  if (collocated_aux != 0)
    {
      local.writes[local.count - 1u].value =
        (uint32_t)(collocated_aux >> 6);
    }
  rpivid_phase2_add(&local, NUMROWS, local.num_rows);
  if (local.count != BCM2711_RPIVID_PHASE2_WRITES)
    {
      return -EUCLEAN;
    }
  *plan = local;
  return 0;
}

int bcm2711_rpivid_phase2_prepare(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const struct bcm2711_rpivid_phase1_plan_s *phase1,
  const struct bcm2711_rpivid_phase2_output_s *output,
  const struct bcm2711_rpivid_phase2_aux_s *aux,
  struct bcm2711_rpivid_phase2_plan_s *plan)
{
  return rpivid_phase2_prepare_internal(sps, pps, slice, phase1, output, aux,
                                        NULL, plan);
}

int bcm2711_rpivid_phase2_prepare_references(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const struct bcm2711_rpivid_phase1_plan_s *phase1,
  const struct bcm2711_rpivid_phase2_output_s *output,
  const struct bcm2711_rpivid_phase2_aux_s *aux,
  const struct bcm2711_rpivid_phase2_references_s *references,
  struct bcm2711_rpivid_phase2_plan_s *plan)
{
  if (references == NULL)
    {
      return -EINVAL;
    }
  return rpivid_phase2_prepare_internal(sps, pps, slice, phase1, output, aux,
                                        references, plan);
}

int bcm2711_rpivid_phase2_initialize(
  struct bcm2711_rpivid_phase2_s *session,
  const struct bcm2711_rpivid_phase2_ops_s *ops, void *context,
  uintptr_t hevc_base)
{
  struct bcm2711_rpivid_phase2_s local;

  if (session == NULL || ops == NULL || ops->write32 == NULL ||
      hevc_base == 0 || (hevc_base & 3u) != 0 ||
      hevc_base > UINTPTR_MAX - CURRPOC)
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
  local.hevc_base = hevc_base;
  local.identity = session;
  local.ready = true;
  *session = local;
  return 0;
}

static int rpivid_phase2_fault(struct bcm2711_rpivid_phase2_s *session,
                               int error)
{
  session->fault = true;
  session->last_error = error;
  return error;
}

static int rpivid_phase2_start_internal(
  struct bcm2711_rpivid_phase2_s *session,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const struct bcm2711_rpivid_phase1_plan_s *phase1,
  const struct bcm2711_rpivid_phase2_output_s *output,
  const struct bcm2711_rpivid_phase2_aux_s *aux,
  const struct bcm2711_rpivid_phase2_references_s *references,
  const struct bcm2711_rpivid_irq_s *irq)
{
  struct bcm2711_rpivid_phase2_plan_s plan;
  unsigned int index;
  int ret;

  if (!rpivid_phase2_valid(session))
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
  if (session->busy || session->completed)
    {
      return -EBUSY;
    }
  ret = rpivid_phase2_prepare_internal(sps, pps, slice, phase1, output, aux,
                                       references, &plan);
  if (ret < 0)
    {
      return ret;
    }
  if (irq == NULL || irq->identity != irq || !irq->ready ||
      !irq->attached || !irq->active || irq->fault)
    {
      return irq != NULL && irq->fault ? -EUCLEAN : -EAGAIN;
    }

  session->irq = irq;
  session->active2_base = irq->active2_dispatches;
  for (index = 0; index < plan.count; index++)
    {
      if (index + 1u == plan.count)
        {
          session->busy = true;
        }
      ret = session->ops->write32(session->context,
                                  session->hevc_base +
                                    plan.writes[index].offset,
                                  plan.writes[index].value);
      if (ret < 0)
        {
          return rpivid_phase2_fault(session, ret);
        }
    }
  return 0;
}

int bcm2711_rpivid_phase2_start(
  struct bcm2711_rpivid_phase2_s *session,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const struct bcm2711_rpivid_phase1_plan_s *phase1,
  const struct bcm2711_rpivid_phase2_output_s *output,
  const struct bcm2711_rpivid_phase2_aux_s *aux,
  const struct bcm2711_rpivid_irq_s *irq)
{
  return rpivid_phase2_start_internal(session, sps, pps, slice, phase1,
                                      output, aux, NULL, irq);
}

int bcm2711_rpivid_phase2_start_references(
  struct bcm2711_rpivid_phase2_s *session,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const struct bcm2711_rpivid_phase1_plan_s *phase1,
  const struct bcm2711_rpivid_phase2_output_s *output,
  const struct bcm2711_rpivid_phase2_aux_s *aux,
  const struct bcm2711_rpivid_phase2_references_s *references,
  const struct bcm2711_rpivid_irq_s *irq)
{
  if (references == NULL)
    {
      return -EINVAL;
    }
  return rpivid_phase2_start_internal(session, sps, pps, slice, phase1,
                                      output, aux, references, irq);
}

int bcm2711_rpivid_phase2_poll(struct bcm2711_rpivid_phase2_s *session)
{
  if (!rpivid_phase2_valid(session))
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
  if (!session->busy)
    {
      return session->completed ? 1 : -ENODATA;
    }
  if (session->irq == NULL || session->irq->identity != session->irq ||
      !session->irq->ready || !session->irq->attached ||
      !session->irq->active || session->irq->fault)
    {
      return rpivid_phase2_fault(session,
                                 session->irq != NULL && session->irq->fault ?
                                 -EUCLEAN : -EIO);
    }
  if (session->irq->active2_dispatches == session->active2_base)
    {
      return -EAGAIN;
    }
  session->busy = false;
  session->completed = true;
  return 1;
}

int bcm2711_rpivid_phase2_timeout(struct bcm2711_rpivid_phase2_s *session)
{
  if (!rpivid_phase2_valid(session))
    {
      return -ENODEV;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (!session->busy)
    {
      return session->completed ? 1 : -ENODATA;
    }
  return rpivid_phase2_fault(session, -ETIMEDOUT);
}

int bcm2711_rpivid_phase2_finish(struct bcm2711_rpivid_phase2_s *session)
{
  if (!rpivid_phase2_valid(session))
    {
      return -ENODEV;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (session->busy)
    {
      return -EBUSY;
    }
  if (!session->completed)
    {
      return -ENODATA;
    }
  session->irq = NULL;
  session->active2_base = 0;
  session->last_error = 0;
  session->completed = false;
  return 0;
}

int bcm2711_rpivid_phase2_close(struct bcm2711_rpivid_phase2_s *session)
{
  if (!rpivid_phase2_valid(session))
    {
      return -ENODEV;
    }
  if (session->busy || session->completed)
    {
      return -EBUSY;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_rpivid_phase2_recover_close(
  struct bcm2711_rpivid_phase2_s *session)
{
  if (!rpivid_phase2_valid(session))
    {
      return -ENODEV;
    }
  if (session->busy || session->completed)
    {
      return -EBUSY;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
