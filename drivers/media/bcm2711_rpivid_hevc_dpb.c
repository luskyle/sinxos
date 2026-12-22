/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_dpb.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Decode-order reference picture management for the RPiVid HEVC subset.
 * Preparation is side-effect free; a picture becomes resident only after the
 * corresponding command plan is accepted, which makes a failed command build
 * safe to discard.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid_command.h"
#include "bcm2711_rpivid_hevc_dpb.h"

static bool rpivid_dpb_range(uint64_t address, size_t size)
{
  return address != 0 && size != 0 &&
         (address & (BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u)) == 0 &&
         address < BCM2711_RPIVID_COMMAND_DEVICE_LIMIT &&
         (uint64_t)size <= BCM2711_RPIVID_COMMAND_DEVICE_LIMIT - address;
}

static bool rpivid_dpb_overlap(uint64_t first, size_t first_size,
                               uint64_t second, size_t second_size)
{
  uint64_t first_end = first + first_size;
  uint64_t second_end = second + second_size;

  return first < second_end && second < first_end;
}

static bool rpivid_dpb_valid(
  const struct bcm2711_rpivid_hevc_dpb_s *dpb)
{
  return dpb != NULL && dpb->identity == dpb && dpb->ready &&
         dpb->surface_count >= 1u &&
         dpb->surface_count <= BCM2711_RPIVID_HEVC_DPB_MAX_PICTURES;
}

static bool rpivid_dpb_idr(unsigned int type)
{
  return type == BCM2711_RPIVID_HEVC_NAL_IDR_W_RADL ||
         type == BCM2711_RPIVID_HEVC_NAL_IDR_N_LP;
}

static bool rpivid_dpb_irap(unsigned int type)
{
  return type >= BCM2711_RPIVID_HEVC_NAL_BLA_W_LP &&
         type <= BCM2711_RPIVID_HEVC_NAL_CRA;
}

static bool rpivid_dpb_reference_nal(unsigned int type)
{
  return (type & ~0x0eu) != 0u;
}

static int rpivid_dpb_find_poc(
  const struct bcm2711_rpivid_hevc_dpb_s *dpb, int32_t poc,
  uint8_t *slot)
{
  int found = -ENODATA;

  for (uint32_t index = 0; index < dpb->surface_count; index++)
    {
      if (!dpb->slot[index].present || !dpb->slot[index].reference ||
          dpb->slot[index].pic_order_cnt != poc)
        {
          continue;
        }
      if (found == 0)
        {
          return -EUCLEAN;
        }
      *slot = (uint8_t)index;
      found = 0;
    }
  return found;
}

int bcm2711_rpivid_hevc_dpb_initialize(
  struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_dpb_config_s *config)
{
  struct bcm2711_rpivid_hevc_dpb_s local;

  if (dpb == NULL || config == NULL || config->surface_count == 0 ||
      config->surface_count > BCM2711_RPIVID_HEVC_DPB_MAX_PICTURES)
    {
      return -EINVAL;
    }
  if (dpb->identity != NULL)
    {
      return -EBUSY;
    }
  for (uint32_t index = 0; index < config->surface_count; index++)
    {
      const struct bcm2711_rpivid_hevc_dpb_surface_s *surface =
        &config->surface[index];

      if (!rpivid_dpb_range(surface->address, surface->size) ||
          ((surface->aux_address == 0) != (surface->aux_size == 0)) ||
          (surface->aux_size != 0 &&
           (!rpivid_dpb_range(surface->aux_address, surface->aux_size) ||
            rpivid_dpb_overlap(surface->address, surface->size,
                               surface->aux_address, surface->aux_size))))
        {
          return -EINVAL;
        }
      for (uint32_t other = 0; other < index; other++)
        {
          const struct bcm2711_rpivid_hevc_dpb_surface_s *previous =
            &config->surface[other];

          if (rpivid_dpb_overlap(surface->address, surface->size,
                                 previous->address, previous->size) ||
              (surface->aux_size != 0 &&
               (rpivid_dpb_overlap(surface->aux_address, surface->aux_size,
                                   previous->address, previous->size) ||
                (previous->aux_size != 0 &&
                 rpivid_dpb_overlap(surface->aux_address,
                                    surface->aux_size,
                                    previous->aux_address,
                                    previous->aux_size)))) ||
              (previous->aux_size != 0 &&
               rpivid_dpb_overlap(surface->address, surface->size,
                                  previous->aux_address,
                                  previous->aux_size)))
            {
              return -EINVAL;
            }
        }
    }

  memset(&local, 0, sizeof(local));
  local.identity = dpb;
  local.surface_count = config->surface_count;
  local.ready = true;
  for (uint32_t index = 0; index < config->surface_count; index++)
    {
      local.slot[index].surface = config->surface[index];
    }
  *dpb = local;
  return 0;
}

static int rpivid_dpb_poc(
  const struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  int32_t *poc)
{
  uint32_t maximum_lsb;
  int64_t msb;
  int64_t value;

  if (rpivid_dpb_idr(slice->nal_unit_type))
    {
      *poc = 0;
      return 0;
    }
  if (sps->log2_max_pic_order_cnt_lsb < 4u ||
      sps->log2_max_pic_order_cnt_lsb > 16u)
    {
      return -EINVAL;
    }
  if (!dpb->have_tid0)
    {
      if (rpivid_dpb_irap(slice->nal_unit_type))
        {
          *poc = slice->pic_order_cnt_lsb;
          return 0;
        }
      return -ENODATA;
    }
  maximum_lsb = 1u << sps->log2_max_pic_order_cnt_lsb;
  msb = dpb->previous_tid0_msb;
  if (slice->pic_order_cnt_lsb < dpb->previous_tid0_lsb &&
      (uint32_t)(dpb->previous_tid0_lsb - slice->pic_order_cnt_lsb) >=
        maximum_lsb / 2u)
    {
      msb += maximum_lsb;
    }
  else if (slice->pic_order_cnt_lsb > dpb->previous_tid0_lsb &&
           (uint32_t)(slice->pic_order_cnt_lsb - dpb->previous_tid0_lsb) >
             maximum_lsb / 2u)
    {
      msb -= maximum_lsb;
    }
  if (msb < INT32_MIN || msb > INT32_MAX)
    {
      return -EOVERFLOW;
    }
  value = msb + slice->pic_order_cnt_lsb;
  if (value < INT32_MIN || value > INT32_MAX)
    {
      return -EOVERFLOW;
    }
  *poc = (int32_t)value;
  return 0;
}

static int rpivid_dpb_select_slot(
  const struct bcm2711_rpivid_hevc_dpb_s *dpb,
  uint16_t protected_mask, bool drop_prior, uint8_t *slot)
{
  for (uint32_t index = 0; index < dpb->surface_count; index++)
    {
      if (!dpb->slot[index].present)
        {
          *slot = (uint8_t)index;
          return 0;
        }
    }
  for (uint32_t index = 0; index < dpb->surface_count; index++)
    {
      if ((protected_mask & (UINT16_C(1) << index)) == 0 &&
          (drop_prior || !dpb->slot[index].output_pending))
        {
          *slot = (uint8_t)index;
          return 0;
        }
    }
  return -ENOSPC;
}

static int rpivid_dpb_populate_rps(
  const struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  int32_t current_poc, uint16_t *mask,
  struct bcm2711_rpivid_hevc_dpb_plan_s *plan)
{
  const struct bcm2711_rpivid_hevc_st_rps_s *rps =
    &slice->short_term_ref_pic_set;
  uint32_t count = 0;

  for (uint32_t index = 0; index < rps->num_negative_pics; index++)
    {
      int64_t target = (int64_t)current_poc + rps->delta_poc_s0[index];
      uint8_t slot;
      uint16_t bit;
      int ret;

      if (target < INT32_MIN || target > INT32_MAX)
        {
          return -EOVERFLOW;
        }
      ret = rpivid_dpb_find_poc(dpb, (int32_t)target, &slot);
      if (ret < 0)
        {
          return ret;
        }
      bit = (uint16_t)(UINT16_C(1) << slot);
      if ((*mask & bit) != 0)
        {
          return -EINVAL;
        }
      *mask |= bit;
      plan->rps[count].slot = slot;
      plan->rps[count].delta_poc = rps->delta_poc_s0[index];
      plan->rps[count].used_by_current =
        rps->used_by_curr_pic_s0[index];
      count++;
    }
  for (uint32_t index = 0; index < rps->num_positive_pics; index++)
    {
      int64_t target = (int64_t)current_poc + rps->delta_poc_s1[index];
      uint8_t slot;
      uint16_t bit;
      int ret;

      if (target < INT32_MIN || target > INT32_MAX)
        {
          return -EOVERFLOW;
        }
      ret = rpivid_dpb_find_poc(dpb, (int32_t)target, &slot);
      if (ret < 0)
        {
          return ret;
        }
      bit = (uint16_t)(UINT16_C(1) << slot);
      if ((*mask & bit) != 0)
        {
          return -EINVAL;
        }
      *mask |= bit;
      plan->rps[count].slot = slot;
      plan->rps[count].delta_poc = rps->delta_poc_s1[index];
      plan->rps[count].used_by_current =
        rps->used_by_curr_pic_s1[index];
      count++;
    }
  plan->rps_count = (uint8_t)count;
  return 0;
}

static int rpivid_dpb_populate_long_term(
  const struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const struct bcm2711_rpivid_hevc_sps_s *sps, int32_t current_poc,
  uint16_t *mask, struct bcm2711_rpivid_hevc_dpb_plan_s *plan)
{
  uint32_t maximum_lsb = 1u << sps->log2_max_pic_order_cnt_lsb;
  int64_t current_msb = (int64_t)current_poc - slice->pic_order_cnt_lsb;

  if (slice->num_long_term_total > BCM2711_RPIVID_HEVC_MAX_LT_CURRENT ||
      sps->log2_max_pic_order_cnt_lsb < 4u ||
      sps->log2_max_pic_order_cnt_lsb > 16u)
    {
      return -EINVAL;
    }
  for (uint32_t index = 0; index < slice->num_long_term_total; index++)
    {
      const struct bcm2711_rpivid_hevc_lt_ref_s *entry =
        &slice->long_term_ref[index];
      int64_t target = entry->poc_lsb;
      uint8_t slot;
      uint16_t bit;
      int ret;

      if (entry->delta_poc_msb_present)
        {
          target = current_msb -
            (int64_t)entry->delta_poc_msb_cycle * maximum_lsb +
            entry->poc_lsb;
        }
      if (target < INT32_MIN || target > INT32_MAX)
        {
          return -EOVERFLOW;
        }
      ret = rpivid_dpb_find_poc(dpb, (int32_t)target, &slot);
      if (ret < 0)
        {
          return ret;
        }
      bit = (uint16_t)(UINT16_C(1) << slot);
      if ((*mask & bit) != 0)
        {
          return -EINVAL;
        }
      *mask |= bit;
      plan->lt[index].slot = slot;
      plan->lt[index].pic_order_cnt = (int32_t)target;
      plan->lt[index].pic_order_cnt_lsb = entry->poc_lsb;
      plan->lt[index].used_by_current = entry->used_by_current;
    }
  plan->lt_count = slice->num_long_term_total;
  return 0;
}

static int rpivid_dpb_select_reference_list(
  const struct bcm2711_rpivid_hevc_slice_s *slice, bool list1,
  const uint8_t *temporary, uint32_t temporary_count, uint32_t active,
  uint8_t *output)
{
  const uint8_t *entries = list1 ? slice->list_entry_l1 : slice->list_entry_l0;
  bool modified = list1 ? slice->ref_pic_list_modification_l1_flag :
                          slice->ref_pic_list_modification_l0_flag;

  if (active > temporary_count)
    {
      return -EINVAL;
    }
  for (uint32_t index = 0; index < active; index++)
    {
      uint32_t entry = modified ? entries[index] : index;

      if (entry >= temporary_count)
        {
          return -EINVAL;
        }
      output[index] = temporary[entry];
    }
  return 0;
}

static int rpivid_dpb_prepare_internal(
  const struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  struct bcm2711_rpivid_hevc_dpb_plan_s *plan, bool require_first)
{
  struct bcm2711_rpivid_hevc_dpb_plan_s local;
  uint16_t rps_mask = 0;
  int32_t current_poc;
  bool idr;
  int ret;

  if (!rpivid_dpb_valid(dpb) || sps == NULL || pps == NULL ||
      slice == NULL || plan == NULL || pps->sps_id != sps->sps_id ||
      slice->pps_id != pps->pps_id)
    {
      return -EINVAL;
    }
  if ((require_first && !slice->first_slice_segment_in_pic) ||
      slice->dependent_slice_segment)
    {
      return -EINVAL;
    }
  idr = rpivid_dpb_idr(slice->nal_unit_type);
  if (!rpivid_dpb_irap(slice->nal_unit_type) &&
      slice->nal_unit_type != BCM2711_RPIVID_HEVC_NAL_RASL_N &&
      slice->nal_unit_type != BCM2711_RPIVID_HEVC_NAL_RASL_R &&
      slice->nal_unit_type != BCM2711_RPIVID_HEVC_NAL_TRAIL_N &&
      slice->nal_unit_type != BCM2711_RPIVID_HEVC_NAL_TRAIL_R)
    {
      return -ENOTSUP;
    }
  if (slice->slice_type != 2u && slice->slice_type != 1u &&
      slice->slice_type != 0u)
    {
      return -ENOTSUP;
    }
  if (idr && slice->slice_type != 2u)
    {
      return -EINVAL;
    }
  ret = rpivid_dpb_poc(dpb, sps, slice, &current_poc);
  if (ret < 0)
    {
      return ret;
    }

  memset(&local, 0, sizeof(local));
  local.generation = dpb->generation;
  local.current_poc = current_poc;
  local.current_poc_lsb = slice->pic_order_cnt_lsb;
  local.current_nal_type = slice->nal_unit_type;
  local.current_slice_type = slice->slice_type;
  local.current_temporal_id_plus1 = slice->temporal_id_plus1;
  if (slice->temporal_id_plus1 == 0u ||
      slice->temporal_id_plus1 > BCM2711_RPIVID_HEVC_MAX_SUB_LAYERS)
    {
      return -EINVAL;
    }
  local.max_reorder_pics =
    sps->max_num_reorder_pics[slice->temporal_id_plus1 - 1u];
  local.current_reference = rpivid_dpb_reference_nal(slice->nal_unit_type);
  local.reset_dpb = rpivid_dpb_idr(slice->nal_unit_type) ||
    (slice->nal_unit_type >= BCM2711_RPIVID_HEVC_NAL_BLA_W_LP &&
     slice->nal_unit_type <= BCM2711_RPIVID_HEVC_NAL_BLA_N_LP) ||
    (slice->nal_unit_type == BCM2711_RPIVID_HEVC_NAL_CRA &&
     slice->no_output_of_prior_pics);
  local.suppress_output =
    (slice->nal_unit_type == BCM2711_RPIVID_HEVC_NAL_RASL_N ||
     slice->nal_unit_type == BCM2711_RPIVID_HEVC_NAL_RASL_R) &&
    dpb->suppress_rasl_output;
  if (local.reset_dpb &&
      ((slice->nal_unit_type >= BCM2711_RPIVID_HEVC_NAL_BLA_W_LP &&
        slice->nal_unit_type <= BCM2711_RPIVID_HEVC_NAL_BLA_N_LP) ||
       slice->nal_unit_type == BCM2711_RPIVID_HEVC_NAL_CRA))
    local.suppress_rasl_output = true;
  else if (slice->nal_unit_type == BCM2711_RPIVID_HEVC_NAL_RASL_N ||
           slice->nal_unit_type == BCM2711_RPIVID_HEVC_NAL_RASL_R)
    local.suppress_rasl_output = dpb->suppress_rasl_output;
  else
    local.suppress_rasl_output = false;
  if (!local.reset_dpb)
    {
      ret = rpivid_dpb_populate_rps(dpb, slice, current_poc, &rps_mask,
                                    &local);
      if (ret < 0)
        {
          return ret;
        }
      ret = rpivid_dpb_populate_long_term(
        dpb, slice, sps, current_poc, &rps_mask, &local);
      if (ret < 0)
        {
          return ret;
        }
    }
  local.rps_mask = rps_mask;

  if (slice->slice_type == 1u || slice->slice_type == 0u)
    {
      uint8_t before[BCM2711_RPIVID_HEVC_MAX_REFS];
      uint8_t after[BCM2711_RPIVID_HEVC_MAX_REFS];
      uint8_t temporary_l0[BCM2711_RPIVID_HEVC_MAX_REFS];
      uint8_t temporary_l1[BCM2711_RPIVID_HEVC_MAX_REFS];
      uint32_t active_l0 = (uint32_t)slice->num_ref_idx_l0_active_minus1 + 1u;
      uint32_t active_l1 = slice->slice_type == 0u ?
        (uint32_t)slice->num_ref_idx_l1_active_minus1 + 1u : 0u;
      uint32_t before_count = 0;
      uint32_t after_count = 0;
      uint32_t temporary_count;

      for (uint32_t index = 0; index < local.rps_count; index++)
        {
          if (local.rps[index].delta_poc < 0 &&
              local.rps[index].used_by_current)
            {
              before[before_count++] = local.rps[index].slot;
            }
          else if (local.rps[index].delta_poc > 0 &&
              local.rps[index].used_by_current)
            {
              after[after_count++] = local.rps[index].slot;
            }
        }
      for (uint32_t index = 0; index < before_count; index++)
        {
          temporary_l0[index] = before[index];
          temporary_l1[after_count + index] = before[index];
        }
      for (uint32_t index = 0; index < after_count; index++)
        {
          temporary_l0[before_count + index] = after[index];
          temporary_l1[index] = after[index];
        }
      temporary_count = before_count + after_count;
      for (uint32_t index = 0; index < local.lt_count; index++)
        {
          if (local.lt[index].used_by_current)
            {
              if (temporary_count >=
                  BCM2711_RPIVID_HEVC_MAX_REFS)
                {
                  return -ENOTSUP;
                }
              temporary_l0[temporary_count] = local.lt[index].slot;
              temporary_l1[temporary_count] = local.lt[index].slot;
              temporary_count++;
            }
        }
      ret = rpivid_dpb_select_reference_list(
        slice, false, temporary_l0, temporary_count,
        active_l0, local.l0);
      if (ret == 0 && active_l1 != 0u)
        {
          ret = rpivid_dpb_select_reference_list(
            slice, true, temporary_l1, temporary_count,
            active_l1, local.l1);
        }
      if (ret < 0)
        {
          return ret;
        }
      local.l0_count = (uint8_t)active_l0;
      local.l1_count = (uint8_t)active_l1;
      local.no_backward_prediction = true;
      for (uint32_t index = 0; index < active_l0; index++)
        {
          if (dpb->slot[local.l0[index]].pic_order_cnt > current_poc)
            {
              local.no_backward_prediction = false;
            }
        }
      for (uint32_t index = 0; index < active_l1; index++)
        {
          if (dpb->slot[local.l1[index]].pic_order_cnt > current_poc)
            {
              local.no_backward_prediction = false;
            }
        }
      if (slice->slice_temporal_mvp_enabled)
        {
          const uint8_t *list = slice->collocated_from_l0_flag ?
                                local.l0 : local.l1;
          uint32_t list_count = slice->collocated_from_l0_flag ?
                                active_l0 : active_l1;

          if (slice->collocated_ref_idx >= list_count)
            {
              return -EINVAL;
            }
          local.collocated_slot =
            list[slice->collocated_ref_idx];
          if (dpb->slot[local.collocated_slot].surface.aux_address == 0 ||
              dpb->slot[local.collocated_slot].surface.aux_size == 0)
            {
              return -ENODATA;
            }
          local.collocated_valid = true;
        }
    }
  else if (slice->slice_temporal_mvp_enabled)
    {
      return -ENOTSUP;
    }

  if (local.reset_dpb)
    {
      for (uint32_t index = 0; index < dpb->surface_count; index++)
        {
          if (dpb->slot[index].present)
            {
              local.drop_mask |= (uint16_t)(UINT16_C(1) << index);
              local.remove_mask |= (uint16_t)(UINT16_C(1) << index);
            }
        }
    }
  else
    {
      for (uint32_t index = 0; index < dpb->surface_count; index++)
        {
          if (dpb->slot[index].present &&
              (rps_mask & (UINT16_C(1) << index)) == 0)
            {
              local.remove_mask |= (uint16_t)(UINT16_C(1) << index);
            }
        }
    }
  ret = rpivid_dpb_select_slot(
    dpb, rps_mask, local.reset_dpb,
    &local.current_slot);
  if (ret < 0)
    {
      return ret;
    }

  for (uint32_t index = 0; index < dpb->surface_count; index++)
    {
      local.references[index].surface = dpb->slot[index].surface;
      local.references[index].pic_order_cnt = dpb->slot[index].pic_order_cnt;
      local.references[index].present = dpb->slot[index].present;
    }
  *plan = local;
  return 0;
}

int bcm2711_rpivid_hevc_dpb_prepare(
  const struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  struct bcm2711_rpivid_hevc_dpb_plan_s *plan)
{
  return rpivid_dpb_prepare_internal(dpb, sps, pps, slice, plan, true);
}

int bcm2711_rpivid_hevc_dpb_prepare_slice(
  const struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  struct bcm2711_rpivid_hevc_dpb_plan_s *plan)
{
  return rpivid_dpb_prepare_internal(dpb, sps, pps, slice, plan, false);
}

int bcm2711_rpivid_hevc_dpb_commit(
  struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_dpb_plan_s *plan)
{
  struct bcm2711_rpivid_hevc_dpb_s local;
  uint16_t surface_mask;

  if (!rpivid_dpb_valid(dpb) || plan == NULL)
    {
      return -EINVAL;
    }
  if (plan->generation != dpb->generation)
    {
      return -ECANCELED;
    }
  if (plan->current_slot >= dpb->surface_count ||
      plan->rps_count > BCM2711_RPIVID_HEVC_DPB_MAX_PICTURES ||
      plan->lt_count > BCM2711_RPIVID_HEVC_DPB_MAX_PICTURES ||
      plan->l0_count > BCM2711_RPIVID_HEVC_MAX_REFS ||
      plan->l1_count > BCM2711_RPIVID_HEVC_MAX_REFS ||
      (plan->current_slice_type == 1u &&
       (plan->l0_count == 0 || plan->l1_count != 0)) ||
      (plan->current_slice_type == 0u &&
       (plan->l0_count == 0 || plan->l1_count == 0)) ||
      (plan->rps_mask & (UINT16_C(1) << plan->current_slot)) != 0)
    {
      return -EINVAL;
    }
  surface_mask = (uint16_t)((UINT32_C(1) << dpb->surface_count) - 1u);
  if (((plan->rps_mask | plan->remove_mask | plan->drop_mask) &
       (uint16_t)~surface_mask) != 0 ||
      (plan->drop_mask & (uint16_t)~plan->remove_mask) != 0)
    {
      return -EINVAL;
    }
  for (uint32_t index = 0; index < plan->rps_count; index++)
    {
      uint16_t bit = (uint16_t)(UINT16_C(1) << plan->rps[index].slot);

      if (plan->rps[index].slot >= dpb->surface_count ||
          (plan->rps_mask & bit) == 0 ||
          !dpb->slot[plan->rps[index].slot].present ||
          !dpb->slot[plan->rps[index].slot].reference)
        {
          return -EINVAL;
        }
    }
  for (uint32_t index = 0; index < plan->lt_count; index++)
    {
      uint16_t bit = (uint16_t)(UINT16_C(1) << plan->lt[index].slot);

      if (plan->lt[index].slot >= dpb->surface_count ||
          (plan->rps_mask & bit) == 0 ||
          !dpb->slot[plan->lt[index].slot].present ||
          !dpb->slot[plan->lt[index].slot].reference)
        {
          return -EINVAL;
        }
    }
  for (uint32_t index = 0; index < plan->l0_count; index++)
    {
      if (plan->l0[index] >= dpb->surface_count ||
          (plan->rps_mask & (UINT16_C(1) << plan->l0[index])) == 0)
        {
          return -EINVAL;
        }
    }
  for (uint32_t index = 0; index < plan->l1_count; index++)
    {
      if (plan->l1[index] >= dpb->surface_count ||
          (plan->rps_mask & (UINT16_C(1) << plan->l1[index])) == 0)
        {
          return -EINVAL;
        }
    }
  if (dpb->generation == UINT32_MAX)
    {
      return -EOVERFLOW;
    }
  if (plan->reset_dpb && dpb->display_epoch == UINT32_MAX)
    {
      return -EOVERFLOW;
    }

  local = *dpb;
  if (plan->reset_dpb)
    {
      local.display_epoch++;
    }
  local.reorder_delay = plan->max_reorder_pics;
  local.suppress_rasl_output = plan->suppress_rasl_output;
  for (uint32_t index = 0; index < local.surface_count; index++)
    {
      uint16_t bit = (uint16_t)(UINT16_C(1) << index);

      if ((plan->drop_mask & bit) != 0)
        {
          local.slot[index].present = false;
          local.slot[index].reference = false;
          local.slot[index].long_term = false;
          local.slot[index].output_pending = false;
          local.slot[index].pic_order_cnt = 0;
          local.slot[index].pic_order_cnt_lsb = 0;
          local.slot[index].epoch = 0;
        }
      else if ((plan->remove_mask & bit) != 0)
        {
          local.slot[index].reference = false;
          local.slot[index].long_term = false;
          if (!local.slot[index].output_pending)
            {
              local.slot[index].present = false;
              local.slot[index].pic_order_cnt = 0;
              local.slot[index].pic_order_cnt_lsb = 0;
              local.slot[index].epoch = 0;
            }
        }
    }
  if (local.slot[plan->current_slot].present)
    {
      return -EINVAL;
    }
  for (uint32_t index = 0; index < plan->rps_count; index++)
    {
      local.slot[plan->rps[index].slot].reference = true;
      local.slot[plan->rps[index].slot].long_term = false;
    }
  for (uint32_t index = 0; index < plan->lt_count; index++)
    {
      local.slot[plan->lt[index].slot].reference = true;
      local.slot[plan->lt[index].slot].long_term = true;
    }
  local.slot[plan->current_slot].pic_order_cnt = plan->current_poc;
  local.slot[plan->current_slot].pic_order_cnt_lsb = plan->current_poc_lsb;
  local.slot[plan->current_slot].epoch = local.display_epoch;
  local.slot[plan->current_slot].present = true;
  local.slot[plan->current_slot].reference = plan->current_reference;
  local.slot[plan->current_slot].long_term = false;
  local.slot[plan->current_slot].output_pending = !plan->suppress_output;
  if (plan->current_temporal_id_plus1 == 1u)
    {
      local.previous_tid0_msb = plan->reset_dpb ? 0 :
        plan->current_poc - plan->current_poc_lsb;
      local.previous_tid0_lsb = plan->current_poc_lsb;
      local.have_tid0 = true;
    }
  local.generation++;
  *dpb = local;
  return 0;
}

int bcm2711_rpivid_hevc_dpb_release_output(
  struct bcm2711_rpivid_hevc_dpb_s *dpb, uint8_t slot)
{
  struct bcm2711_rpivid_hevc_dpb_s local;

  if (!rpivid_dpb_valid(dpb) || slot >= dpb->surface_count)
    {
      return -EINVAL;
    }
  if (!dpb->slot[slot].present || !dpb->slot[slot].output_pending)
    {
      return -ENODATA;
    }
  if (dpb->generation == UINT32_MAX)
    {
      return -EOVERFLOW;
    }
  local = *dpb;
  local.slot[slot].output_pending = false;
  if (!local.slot[slot].reference)
    {
      local.slot[slot].present = false;
      local.slot[slot].pic_order_cnt = 0;
      local.slot[slot].pic_order_cnt_lsb = 0;
      local.slot[slot].epoch = 0;
      local.slot[slot].long_term = false;
    }
  local.generation++;
  *dpb = local;
  return 0;
}

int bcm2711_rpivid_hevc_dpb_peek_output(
  const struct bcm2711_rpivid_hevc_dpb_s *dpb, bool flush, uint8_t *slot)
{
  uint32_t pending = 0;
  int selected = -1;

  if (!rpivid_dpb_valid(dpb) || slot == NULL) return -EINVAL;
  for (uint32_t index = 0; index < dpb->surface_count; index++)
    {
      const struct bcm2711_rpivid_hevc_dpb_slot_s *candidate =
        &dpb->slot[index];
      if (!candidate->present || !candidate->output_pending) continue;
      pending++;
      if (selected < 0 || candidate->epoch < dpb->slot[selected].epoch ||
          (candidate->epoch == dpb->slot[selected].epoch &&
           candidate->pic_order_cnt < dpb->slot[selected].pic_order_cnt))
        selected = (int)index;
    }
  if (selected < 0) return -ENODATA;
  if (!flush && pending <= dpb->reorder_delay) return -EAGAIN;
  *slot = (uint8_t)selected;
  return 0;
}

int bcm2711_rpivid_hevc_dpb_take_output(
  struct bcm2711_rpivid_hevc_dpb_s *dpb, uint8_t *slot)
{
  uint8_t selected;
  int ret = bcm2711_rpivid_hevc_dpb_peek_output(dpb, false, &selected);
  if (ret < 0) return ret;
  ret = bcm2711_rpivid_hevc_dpb_release_output(dpb, selected);
  if (ret == 0) *slot = selected;
  return ret;
}

int bcm2711_rpivid_hevc_dpb_flush_output(
  struct bcm2711_rpivid_hevc_dpb_s *dpb, uint8_t *slot)
{
  uint8_t selected;
  int ret = bcm2711_rpivid_hevc_dpb_peek_output(dpb, true, &selected);
  if (ret < 0) return ret;
  ret = bcm2711_rpivid_hevc_dpb_release_output(dpb, selected);
  if (ret == 0) *slot = selected;
  return ret;
}

void bcm2711_rpivid_hevc_dpb_close(
  struct bcm2711_rpivid_hevc_dpb_s *dpb)
{
  if (dpb != NULL && dpb->identity == dpb)
    {
      memset(dpb, 0, sizeof(*dpb));
    }
}
