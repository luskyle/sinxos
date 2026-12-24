/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_job_runner.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid_hevc_job.h"
#include "bcm2711_rpivid_hevc_job_runner.h"

static bool rpivid_job_valid(
  const struct bcm2711_rpivid_hevc_job_runner_s *runner)
{
  return runner != NULL && runner->identity == runner &&
         runner->buffers != NULL &&
         runner->buffers->identity == runner->buffers &&
         runner->phase1 != NULL && runner->phase1->identity == runner->phase1 &&
         runner->phase2 != NULL && runner->phase2->identity == runner->phase2;
}

static bool rpivid_job_dpb_matches(
  const struct bcm2711_rpivid_buffers_s *buffers,
  const struct bcm2711_rpivid_hevc_dpb_s *dpb)
{
  if (dpb == NULL || dpb->identity != dpb || !dpb->ready ||
      buffers == NULL || dpb->surface_count == 0 ||
      dpb->surface_count != buffers->output_count)
    {
      return false;
    }
  for (uint32_t slot = 0; slot < dpb->surface_count; slot++)
    {
      const struct bcm2711_rpivid_buffer_s *output =
        bcm2711_rpivid_buffers_output(buffers, slot);
      const struct bcm2711_rpivid_buffer_s *aux =
        bcm2711_rpivid_buffers_aux(buffers, slot);

      if (output == NULL || aux == NULL ||
          output->device_address != dpb->slot[slot].surface.address ||
          output->size != dpb->slot[slot].surface.size ||
          (aux->cpu == NULL ? 0u : aux->device_address) !=
            dpb->slot[slot].surface.aux_address ||
          aux->size != dpb->slot[slot].surface.aux_size)
        {
          return false;
        }
    }
  return true;
}

static void rpivid_job_dpb_references(
  const struct bcm2711_rpivid_hevc_job_runner_s *runner,
  struct bcm2711_rpivid_phase2_references_s *references)
{
  memset(references, 0, sizeof(*references));
  references->current_poc = runner->dpb_plan.current_poc;
  references->valid_mask = runner->dpb_plan.rps_mask;
  references->collocated_index = runner->dpb_plan.collocated_slot;
  for (uint32_t slot = 0; slot < BCM2711_RPIVID_HEVC_DPB_MAX_PICTURES;
       slot++)
    {
      const struct bcm2711_rpivid_hevc_dpb_surface_s *surface =
        &runner->dpb_plan.references[slot].surface;

      references->reference[slot].address = surface->address;
      references->reference[slot].size = surface->size;
      references->reference[slot].aux_address = surface->aux_address;
      references->reference[slot].aux_size = surface->aux_size;
    }
}

static int rpivid_job_flush(void *context, const uint8_t *buffer, size_t bytes)
{
  struct bcm2711_rpivid_hevc_job_runner_s *runner = context;

  if (runner == NULL || runner->buffers == NULL ||
      runner->buffers->ops == NULL ||
      runner->buffers->ops->cache_discard == NULL)
    {
      return -EINVAL;
    }
  return runner->buffers->ops->cache_discard(runner->buffers->context,
                                             buffer, bytes);
}

static void rpivid_job_cleanup_builders(
  struct bcm2711_rpivid_hevc_job_runner_s *runner)
{
  if (runner->command.identity != NULL)
    {
      (void)bcm2711_rpivid_command_reset(&runner->command);
      (void)bcm2711_rpivid_command_close(&runner->command);
    }
  if (runner->bounce.identity != NULL)
    {
      (void)bcm2711_rpivid_bitstream_bounce_reset(&runner->bounce);
      (void)bcm2711_rpivid_bitstream_bounce_close(&runner->bounce);
    }
}

static int rpivid_job_fault(
  struct bcm2711_rpivid_hevc_job_runner_s *runner, int error)
{
  runner->state = BCM2711_RPIVID_JOB_FAULT;
  runner->last_error = error;
  return error;
}

static int rpivid_job_initialize_internal(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  struct bcm2711_rpivid_buffers_s *buffers,
  struct bcm2711_rpivid_phase1_s *phase1,
  struct bcm2711_rpivid_phase2_s *phase2,
  struct bcm2711_rpivid_hevc_dpb_s *dpb)
{
  if (runner == NULL || buffers == NULL || phase1 == NULL || phase2 == NULL)
    {
      return -EINVAL;
    }
  if (runner->identity != NULL)
    {
      return -EBUSY;
    }
  if (buffers->identity != buffers || phase1->identity != phase1 ||
      !phase1->ready || phase2->identity != phase2 || !phase2->ready ||
      phase1->hevc_base != phase2->hevc_base ||
      buffers->command.cpu == NULL || buffers->pu.cpu == NULL ||
      buffers->coeff.cpu == NULL || buffers->bitstream.cpu == NULL ||
      buffers->output.cpu == NULL ||
      (dpb != NULL && !rpivid_job_dpb_matches(buffers, dpb)))
    {
      return -EINVAL;
    }
  /* Clear in place: a 6848-byte runner copy on the stack would overflow
   * the 8192-byte init task stack on Pi 4B.
   */
  memset(runner, 0, sizeof(*runner));
  runner->buffers = buffers;
  runner->phase1 = phase1;
  runner->phase2 = phase2;
  runner->dpb = dpb;
  runner->identity = runner;
  runner->state = BCM2711_RPIVID_JOB_READY;
  return 0;
}

int bcm2711_rpivid_hevc_job_initialize(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  struct bcm2711_rpivid_buffers_s *buffers,
  struct bcm2711_rpivid_phase1_s *phase1,
  struct bcm2711_rpivid_phase2_s *phase2)
{
  return rpivid_job_initialize_internal(runner, buffers, phase1, phase2, NULL);
}

int bcm2711_rpivid_hevc_job_initialize_dpb(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  struct bcm2711_rpivid_buffers_s *buffers,
  struct bcm2711_rpivid_phase1_s *phase1,
  struct bcm2711_rpivid_phase2_s *phase2,
  struct bcm2711_rpivid_hevc_dpb_s *dpb)
{
  if (dpb == NULL)
    {
      return -EINVAL;
    }
  return rpivid_job_initialize_internal(runner, buffers, phase1, phase2, dpb);
}

static int rpivid_job_begin_build(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  uint32_t output_slot, uint32_t column_bytes, uint32_t needed)
{
  const struct bcm2711_rpivid_buffer_s *output;
  const struct bcm2711_rpivid_buffer_s *aux;
  uint32_t ctb_size;
  int ret;

  if (!rpivid_job_valid(runner) || sps == NULL || pps == NULL ||
      slice == NULL)
    {
      return -EINVAL;
    }
  if (runner->state != BCM2711_RPIVID_JOB_READY)
    {
      return runner->state == BCM2711_RPIVID_JOB_FAULT ? -EUCLEAN : -EBUSY;
    }
  if (needed == 0 || runner->buffers->command.size <
      (size_t)needed * BCM2711_RPIVID_COMMAND_ENTRY_SIZE ||
      runner->buffers->bitstream.size < BCM2711_RPIVID_BITSTREAM_ALIGNMENT ||
      sps->log2_ctb_size < 3 || sps->log2_ctb_size > 6)
    {
      return -EINVAL;
    }
  output = bcm2711_rpivid_buffers_output(runner->buffers, output_slot);
  aux = bcm2711_rpivid_buffers_aux(runner->buffers, output_slot);
  if (output == NULL || aux == NULL || output->cpu == NULL ||
      output->size == 0)
    {
      return -EINVAL;
    }

  /* Update the runner in place; a full 6848-byte stack copy would overflow
   * the 8192-byte init task stack on Pi 4B.
   */
  runner->irq = NULL;
  runner->last_error = 0;
  runner->dpb_pending = false;
  runner->sps = *sps;
  runner->pps = *pps;
  runner->slice = *slice;
  runner->scratch.pu_address = runner->buffers->pu.device_address;
  runner->scratch.coeff_address = runner->buffers->coeff.device_address;
  runner->scratch.pu_size = runner->buffers->pu.size;
  runner->scratch.coeff_size = runner->buffers->coeff.size;
  ctb_size = 1u << sps->log2_ctb_size;
  runner->scratch.pic_height_in_ctbs_y =
    (sps->height + ctb_size - 1u) >> sps->log2_ctb_size;
  runner->output.address = output->device_address;
  runner->output.size = output->size;
  runner->output.column_bytes = column_bytes;
  runner->aux.address = aux->cpu == NULL ? 0 : aux->device_address;
  runner->aux.size = aux->size;
  runner->command_ops.flush = rpivid_job_flush;

  ret = bcm2711_rpivid_command_initialize(
          &runner->command, &runner->command_ops, runner,
          runner->buffers->command.cpu,
          runner->buffers->command.device_address,
          runner->buffers->command.size);
  if (ret == 0)
    {
      ret = bcm2711_rpivid_bitstream_bounce_initialize(
              &runner->bounce, runner->buffers->bitstream.cpu,
              runner->buffers->bitstream.device_address,
              runner->buffers->bitstream.size);
    }
  if (ret < 0)
    {
      rpivid_job_cleanup_builders(runner);
      runner->last_error = ret;
      runner->state = BCM2711_RPIVID_JOB_READY;
    }
  return ret;
}

int bcm2711_rpivid_hevc_job_prepare(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const uint8_t *nal, uint64_t dma_address, uint32_t column_bytes)
{
  uint32_t needed;
  int ret;

  if (!rpivid_job_valid(runner) || sps == NULL || pps == NULL ||
      slice == NULL || nal == NULL)
    {
      return -EINVAL;
    }
  if (runner->dpb != NULL)
    {
      return -EINVAL;
    }
  needed = bcm2711_rpivid_hevc_idr_command_count(sps, pps);
  ret = rpivid_job_begin_build(runner, sps, pps, slice, 0u, column_bytes,
                               needed);
  if (ret < 0)
    {
      return ret;
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_hevc_idr_job_append(
              &runner->command, &runner->bounce, &runner->sps, &runner->pps,
              &runner->slice, nal, dma_address, NULL);
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_command_seal(&runner->command);
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_phase1_prepare(
              &runner->command, &runner->scratch, &runner->phase1_plan);
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_phase2_prepare(
              &runner->sps, &runner->pps, &runner->slice,
              &runner->phase1_plan, &runner->output, &runner->aux,
              &runner->phase2_plan);
    }
  if (ret < 0)
    {
      rpivid_job_cleanup_builders(runner);
      runner->last_error = ret;
      runner->state = BCM2711_RPIVID_JOB_READY;
      return ret;
    }
  runner->state = BCM2711_RPIVID_JOB_PREPARED;
  return 0;
}

int bcm2711_rpivid_hevc_job_prepare_picture(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packets,
  uint32_t slice_count, uint32_t column_bytes)
{
  uint32_t needed;
  int ret;

  if (!rpivid_job_valid(runner) || packets == NULL || slice_count == 0 ||
      packets[0].slice == NULL)
    {
      return -EINVAL;
    }
  if (runner->dpb != NULL)
    {
      return -EINVAL;
    }
  needed = bcm2711_rpivid_hevc_picture_command_count(sps, pps, packets,
                                                   slice_count);
  ret = rpivid_job_begin_build(runner, sps, pps, packets[0].slice, 0u,
                               column_bytes, needed);
  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2711_rpivid_hevc_picture_append(
          &runner->command, &runner->bounce, &runner->sps, &runner->pps,
          packets, slice_count, NULL);
  if (ret == 0)
    {
      ret = bcm2711_rpivid_command_seal(&runner->command);
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_phase1_prepare(
              &runner->command, &runner->scratch, &runner->phase1_plan);
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_phase2_prepare(
              &runner->sps, &runner->pps, &runner->slice,
              &runner->phase1_plan, &runner->output, &runner->aux,
              &runner->phase2_plan);
    }
  if (ret < 0)
    {
      rpivid_job_cleanup_builders(runner);
      runner->last_error = ret;
      runner->state = BCM2711_RPIVID_JOB_READY;
      return ret;
    }
  runner->state = BCM2711_RPIVID_JOB_PREPARED;
  return 0;
}

int bcm2711_rpivid_hevc_job_prepare_prediction_frame(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packets,
  uint32_t slice_count, uint8_t slice_type, uint32_t column_bytes)
{
  struct bcm2711_rpivid_hevc_dpb_plan_s selection;
  struct bcm2711_rpivid_hevc_pred_picture_plan_s picture_plan;
  struct bcm2711_rpivid_phase2_references_s references;
  uint32_t needed;
  int ret;

  if (!rpivid_job_valid(runner) || runner->dpb == NULL || sps == NULL ||
      pps == NULL || packets == NULL || slice_count == 0u ||
      packets[0].slice == NULL)
    {
      return -EINVAL;
    }
  if (runner->state != BCM2711_RPIVID_JOB_READY)
    {
      return runner->state == BCM2711_RPIVID_JOB_FAULT ? -EUCLEAN : -EBUSY;
    }
  ret = bcm2711_rpivid_hevc_dpb_prepare(
    runner->dpb, sps, pps, packets[0].slice, &selection);
  if (ret < 0)
    {
      return ret;
    }
  needed = bcm2711_rpivid_hevc_pred_picture_command_count(
    sps, pps, packets, slice_count, slice_type);
  if (needed == 0u)
    {
      return -ENOTSUP;
    }
  ret = rpivid_job_begin_build(runner, sps, pps, packets[0].slice,
                               selection.current_slot, column_bytes, needed);
  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2711_rpivid_hevc_pred_picture_append(
    &runner->command, &runner->bounce, runner->dpb,
    &runner->sps, &runner->pps, packets, slice_count, slice_type,
    &runner->dpb_plan, &picture_plan);
  if (ret == 0 &&
      (picture_plan.commands != needed ||
       runner->dpb_plan.generation != selection.generation ||
       runner->dpb_plan.current_slot != selection.current_slot ||
       runner->dpb_plan.current_poc != selection.current_poc))
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_command_seal(&runner->command);
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_phase1_prepare(
              &runner->command, &runner->scratch, &runner->phase1_plan);
    }
  if (ret == 0)
    {
      rpivid_job_dpb_references(runner, &references);
      ret = bcm2711_rpivid_phase2_prepare_references(
              &runner->sps, &runner->pps, &runner->slice,
              &runner->phase1_plan, &runner->output, &runner->aux,
              &references, &runner->phase2_plan);
    }
  if (ret < 0)
    {
      rpivid_job_cleanup_builders(runner);
      runner->last_error = ret;
      runner->dpb_pending = false;
      runner->state = BCM2711_RPIVID_JOB_READY;
      return ret;
    }
  runner->dpb_pending = true;
  runner->state = BCM2711_RPIVID_JOB_PREPARED;
  return 0;
}

int bcm2711_rpivid_hevc_job_prepare_frame(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const uint8_t *nal, uint64_t dma_address, uint32_t column_bytes)
{
  struct bcm2711_rpivid_hevc_dpb_plan_s selection;
  struct bcm2711_rpivid_hevc_p_plan_s p_plan;
  struct bcm2711_rpivid_phase2_references_s references;
  uint32_t needed;
  bool idr;
  int ret;

  if (!rpivid_job_valid(runner) || runner->dpb == NULL || sps == NULL ||
      pps == NULL || slice == NULL || nal == NULL)
    {
      return -EINVAL;
    }
  if (runner->state != BCM2711_RPIVID_JOB_READY)
    {
      return runner->state == BCM2711_RPIVID_JOB_FAULT ? -EUCLEAN : -EBUSY;
    }
  ret = bcm2711_rpivid_hevc_dpb_prepare(runner->dpb, sps, pps, slice,
                                        &selection);
  if (ret < 0)
    {
      return ret;
    }
  idr = slice->slice_type == 2u;
  needed = idr ? bcm2711_rpivid_hevc_idr_command_count(sps, pps) :
           slice->slice_type == 0u ?
             bcm2711_rpivid_hevc_b_command_count(sps, pps, slice) :
             bcm2711_rpivid_hevc_p_command_count(sps, pps, slice);
  if (needed == 0)
    {
      return -ENOTSUP;
    }
  ret = rpivid_job_begin_build(runner, sps, pps, slice,
                               selection.current_slot, column_bytes, needed);
  if (ret < 0)
    {
      return ret;
    }
  if (idr)
    {
      ret = bcm2711_rpivid_hevc_idr_job_append(
              &runner->command, &runner->bounce, &runner->sps, &runner->pps,
              &runner->slice, nal, dma_address, NULL);
      runner->dpb_plan = selection;
    }
  else if (slice->slice_type == 0u)
    {
      ret = bcm2711_rpivid_hevc_b_job_append(
              &runner->command, &runner->bounce, runner->dpb,
              &runner->sps, &runner->pps, &runner->slice, nal, dma_address,
              &runner->dpb_plan, &p_plan);
      if (ret == 0 &&
          (runner->dpb_plan.generation != selection.generation ||
           runner->dpb_plan.current_slot != selection.current_slot ||
           runner->dpb_plan.current_poc != selection.current_poc))
        {
          ret = -EUCLEAN;
        }
    }
  else
    {
      ret = bcm2711_rpivid_hevc_p_job_append(
              &runner->command, &runner->bounce, runner->dpb,
              &runner->sps, &runner->pps, &runner->slice, nal, dma_address,
              &runner->dpb_plan, &p_plan);
      if (ret == 0 &&
          (runner->dpb_plan.generation != selection.generation ||
           runner->dpb_plan.current_slot != selection.current_slot ||
           runner->dpb_plan.current_poc != selection.current_poc))
        {
          ret = -EUCLEAN;
        }
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_command_seal(&runner->command);
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_phase1_prepare(
              &runner->command, &runner->scratch, &runner->phase1_plan);
    }
  if (ret == 0)
    {
      rpivid_job_dpb_references(runner, &references);
      ret = bcm2711_rpivid_phase2_prepare_references(
              &runner->sps, &runner->pps, &runner->slice,
              &runner->phase1_plan, &runner->output, &runner->aux,
              &references, &runner->phase2_plan);
    }
  if (ret < 0)
    {
      rpivid_job_cleanup_builders(runner);
      runner->last_error = ret;
      runner->dpb_pending = false;
      runner->state = BCM2711_RPIVID_JOB_READY;
      return ret;
    }
  runner->dpb_pending = true;
  runner->state = BCM2711_RPIVID_JOB_PREPARED;
  return 0;
}

int bcm2711_rpivid_hevc_job_submit(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  const struct bcm2711_rpivid_irq_s *irq)
{
  int ret;

  if (!rpivid_job_valid(runner))
    {
      return -ENODEV;
    }
  if (runner->state == BCM2711_RPIVID_JOB_FAULT)
    {
      return -EUCLEAN;
    }
  if (runner->state != BCM2711_RPIVID_JOB_PREPARED)
    {
      return -ENODATA;
    }
  ret = bcm2711_rpivid_phase1_start(runner->phase1,
                                    &runner->command, irq,
                                    &runner->scratch);
  if (ret < 0)
    {
      return rpivid_job_fault(runner, ret);
    }
  runner->irq = irq;
  runner->state = BCM2711_RPIVID_JOB_PHASE1;
  return 0;
}

int bcm2711_rpivid_hevc_job_poll(
  struct bcm2711_rpivid_hevc_job_runner_s *runner)
{
  struct bcm2711_rpivid_phase2_references_s references;
  int ret;

  if (!rpivid_job_valid(runner))
    {
      return -ENODEV;
    }
  if (runner->state == BCM2711_RPIVID_JOB_FAULT)
    {
      return -EUCLEAN;
    }
  if (runner->state == BCM2711_RPIVID_JOB_DONE)
    {
      return 1;
    }
  if (runner->state != BCM2711_RPIVID_JOB_PHASE1 &&
      runner->state != BCM2711_RPIVID_JOB_PHASE2)
    {
      return -ENODATA;
    }

  if (runner->state == BCM2711_RPIVID_JOB_PHASE1)
    {
      ret = bcm2711_rpivid_phase1_poll(runner->phase1);
      if (ret < 0)
        {
          return ret == -EAGAIN ? ret : rpivid_job_fault(runner, ret);
        }
      ret = bcm2711_rpivid_phase1_finish(runner->phase1);
      if (ret < 0)
        {
          return rpivid_job_fault(runner, ret);
        }
      if (runner->dpb_pending)
        {
          rpivid_job_dpb_references(runner, &references);
          ret = bcm2711_rpivid_phase2_start_references(
                  runner->phase2, &runner->sps, &runner->pps,
                  &runner->slice, &runner->phase1_plan, &runner->output,
                  &runner->aux, &references, runner->irq);
        }
      else
        {
          ret = bcm2711_rpivid_phase2_start(
                  runner->phase2, &runner->sps, &runner->pps,
                  &runner->slice, &runner->phase1_plan, &runner->output,
                  &runner->aux, runner->irq);
        }
      if (ret < 0)
        {
          return rpivid_job_fault(runner, ret);
        }
      runner->state = BCM2711_RPIVID_JOB_PHASE2;
    }

  ret = bcm2711_rpivid_phase2_poll(runner->phase2);
  if (ret < 0)
    {
      return ret == -EAGAIN ? ret : rpivid_job_fault(runner, ret);
    }
  if (runner->dpb_pending)
    {
      ret = bcm2711_rpivid_buffers_invalidate_surface(
        runner->buffers, runner->dpb_plan.current_slot);
      if (ret == 0)
        {
          ret = bcm2711_rpivid_hevc_dpb_commit(
            runner->dpb, &runner->dpb_plan);
        }
      if (ret == 0)
        {
          runner->dpb_pending = false;
        }
    }
  else
    {
      ret = bcm2711_rpivid_buffers_invalidate_output(runner->buffers);
      if (ret == 0)
        {
          ret = bcm2711_rpivid_buffers_invalidate_aux(runner->buffers);
        }
    }
  if (ret < 0)
    {
      return rpivid_job_fault(runner, ret);
    }
  ret = bcm2711_rpivid_phase2_finish(runner->phase2);
  if (ret < 0)
    {
      return rpivid_job_fault(runner, ret);
    }
  runner->state = BCM2711_RPIVID_JOB_DONE;
  runner->irq = NULL;
  return 1;
}

int bcm2711_rpivid_hevc_job_copy_output(
  const struct bcm2711_rpivid_hevc_job_runner_s *runner, uint32_t slot,
  void *output, size_t capacity, size_t *copied)
{
  const struct bcm2711_rpivid_buffer_s *buffer;

  if (runner == NULL || runner->identity != runner || runner->buffers == NULL ||
      runner->dpb == NULL || runner->state != BCM2711_RPIVID_JOB_DONE ||
      output == NULL)
    return -EINVAL;
  if (slot >= runner->dpb->surface_count || !runner->dpb->slot[slot].present)
    return -ENODATA;
  buffer = bcm2711_rpivid_buffers_output(runner->buffers, slot);
  if (buffer == NULL || buffer->cpu == NULL || buffer->size == 0)
    return -ENODATA;
  if (capacity < buffer->size) return -ENOSPC;
  memcpy(output, buffer->cpu, buffer->size);
  if (copied != NULL) *copied = buffer->size;
  return 0;
}

int bcm2711_rpivid_hevc_job_copy_next_output(
  struct bcm2711_rpivid_hevc_job_runner_s *runner, bool flush,
  uint32_t *slot, void *output, size_t capacity, size_t *copied)
{
  const struct bcm2711_rpivid_buffer_s *buffer;
  uint8_t selected;
  int ret;

  if (runner == NULL || runner->identity != runner || runner->dpb == NULL ||
      runner->buffers == NULL || slot == NULL || output == NULL ||
      runner->state != BCM2711_RPIVID_JOB_DONE)
    return -EINVAL;
  ret = bcm2711_rpivid_hevc_dpb_peek_output(runner->dpb, flush, &selected);
  if (ret < 0) return ret;
  buffer = bcm2711_rpivid_buffers_output(runner->buffers, selected);
  if (buffer == NULL || buffer->cpu == NULL || buffer->size == 0)
    return -ENODATA;
  if (capacity < buffer->size) return -ENOSPC;
  memcpy(output, buffer->cpu, buffer->size);
  ret = bcm2711_rpivid_hevc_dpb_release_output(runner->dpb, selected);
  if (ret < 0) return ret;
  *slot = selected;
  if (copied != NULL) *copied = buffer->size;
  return 0;
}

int bcm2711_rpivid_hevc_job_timeout(
  struct bcm2711_rpivid_hevc_job_runner_s *runner)
{
  int ret;

  if (!rpivid_job_valid(runner))
    {
      return -ENODEV;
    }
  if (runner->state == BCM2711_RPIVID_JOB_DONE)
    {
      return 1;
    }
  if (runner->state == BCM2711_RPIVID_JOB_PHASE1)
    {
      ret = bcm2711_rpivid_phase1_timeout(runner->phase1);
    }
  else if (runner->state == BCM2711_RPIVID_JOB_PHASE2)
    {
      ret = bcm2711_rpivid_phase2_timeout(runner->phase2);
    }
  else
    {
      return runner->state == BCM2711_RPIVID_JOB_FAULT ? -EUCLEAN : -ENODATA;
    }
  return ret < 0 ? rpivid_job_fault(runner, ret) : ret;
}

int bcm2711_rpivid_hevc_job_close(
  struct bcm2711_rpivid_hevc_job_runner_s *runner)
{
  if (!rpivid_job_valid(runner))
    {
      return -ENODEV;
    }
  if (runner->state == BCM2711_RPIVID_JOB_PHASE1 ||
      runner->state == BCM2711_RPIVID_JOB_PHASE2)
    {
      return -EBUSY;
    }
  if (runner->state == BCM2711_RPIVID_JOB_FAULT)
    {
      return -EUCLEAN;
    }
  rpivid_job_cleanup_builders(runner);
  memset(runner, 0, sizeof(*runner));
  return 0;
}

int bcm2711_rpivid_hevc_job_recover_close(
  struct bcm2711_rpivid_hevc_job_runner_s *runner)
{
  int ret;

  if (!rpivid_job_valid(runner))
    {
      return -ENODEV;
    }
  if (runner->phase1->busy || runner->phase2->busy)
    {
      return -EBUSY;
    }
  if (runner->phase1->completed)
    {
      ret = bcm2711_rpivid_phase1_finish(runner->phase1);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (runner->phase1->identity != NULL)
    {
      ret = bcm2711_rpivid_phase1_recover_close(runner->phase1);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (runner->phase2->completed)
    {
      ret = bcm2711_rpivid_phase2_finish(runner->phase2);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (runner->phase2->identity != NULL)
    {
      ret = bcm2711_rpivid_phase2_recover_close(runner->phase2);
      if (ret < 0)
        {
          return ret;
        }
    }
  rpivid_job_cleanup_builders(runner);
  memset(runner, 0, sizeof(*runner));
  return 0;
}
