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

int bcm2711_rpivid_hevc_job_initialize(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  struct bcm2711_rpivid_buffers_s *buffers,
  struct bcm2711_rpivid_phase1_s *phase1,
  struct bcm2711_rpivid_phase2_s *phase2)
{
  struct bcm2711_rpivid_hevc_job_runner_s local;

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
      buffers->output.cpu == NULL)
    {
      return -EINVAL;
    }
  memset(&local, 0, sizeof(local));
  local.buffers = buffers;
  local.phase1 = phase1;
  local.phase2 = phase2;
  local.identity = runner;
  local.state = BCM2711_RPIVID_JOB_READY;
  *runner = local;
  return 0;
}

static int rpivid_job_begin_build(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  uint32_t column_bytes, uint32_t needed)
{
  struct bcm2711_rpivid_hevc_job_runner_s local;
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

  local = *runner;
  local.irq = NULL;
  local.last_error = 0;
  local.sps = *sps;
  local.pps = *pps;
  local.slice = *slice;
  local.scratch.pu_address = runner->buffers->pu.device_address;
  local.scratch.coeff_address = runner->buffers->coeff.device_address;
  local.scratch.pu_size = runner->buffers->pu.size;
  local.scratch.coeff_size = runner->buffers->coeff.size;
  ctb_size = 1u << sps->log2_ctb_size;
  local.scratch.pic_height_in_ctbs_y =
    (sps->height + ctb_size - 1u) >> sps->log2_ctb_size;
  local.output.address = runner->buffers->output.device_address;
  local.output.size = runner->buffers->output.size;
  local.output.column_bytes = column_bytes;
  local.aux.address = runner->buffers->aux.device_address;
  local.aux.size = runner->buffers->aux.size;
  local.command_ops.flush = rpivid_job_flush;
  *runner = local;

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
  needed = bcm2711_rpivid_hevc_idr_command_count(sps, pps);
  ret = rpivid_job_begin_build(runner, sps, pps, slice, column_bytes,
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
  needed = bcm2711_rpivid_hevc_picture_command_count(sps, pps, packets,
                                                   slice_count);
  ret = rpivid_job_begin_build(runner, sps, pps, packets[0].slice,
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
      ret = bcm2711_rpivid_phase2_start(
              runner->phase2, &runner->sps, &runner->pps,
              &runner->slice, &runner->phase1_plan, &runner->output,
              &runner->aux, runner->irq);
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
  ret = bcm2711_rpivid_buffers_invalidate_output(runner->buffers);
  if (ret == 0)
    {
      ret = bcm2711_rpivid_buffers_invalidate_aux(runner->buffers);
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
