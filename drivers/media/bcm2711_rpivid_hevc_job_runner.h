/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_job_runner.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "bcm2711_rpivid_buffers.h"
#include "bcm2711_rpivid_phase1.h"
#include "bcm2711_rpivid_phase2.h"
#include "bcm2711_rpivid_hevc_dpb.h"

enum bcm2711_rpivid_job_state_e
{
  BCM2711_RPIVID_JOB_EMPTY = 0,
  BCM2711_RPIVID_JOB_READY,
  BCM2711_RPIVID_JOB_PREPARED,
  BCM2711_RPIVID_JOB_PHASE1,
  BCM2711_RPIVID_JOB_PHASE2,
  BCM2711_RPIVID_JOB_DONE,
  BCM2711_RPIVID_JOB_FAULT
};

struct bcm2711_rpivid_hevc_job_runner_s
{
  struct bcm2711_rpivid_hevc_job_runner_s *identity;
  struct bcm2711_rpivid_buffers_s *buffers;
  struct bcm2711_rpivid_phase1_s *phase1;
  struct bcm2711_rpivid_phase2_s *phase2;
  const struct bcm2711_rpivid_irq_s *irq;
  struct bcm2711_rpivid_command_ops_s command_ops;
  struct bcm2711_rpivid_command_s command;
  struct bcm2711_rpivid_bitstream_bounce_s bounce;
  struct bcm2711_rpivid_phase1_scratch_s scratch;
  struct bcm2711_rpivid_phase1_plan_s phase1_plan;
  struct bcm2711_rpivid_phase2_plan_s phase2_plan;
  struct bcm2711_rpivid_phase2_output_s output;
  struct bcm2711_rpivid_phase2_aux_s aux;
  struct bcm2711_rpivid_hevc_dpb_s *dpb;
  struct bcm2711_rpivid_hevc_dpb_plan_s dpb_plan;
  struct bcm2711_rpivid_hevc_sps_s sps;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_slice_s slice;
  int last_error;
  bool dpb_pending;
  enum bcm2711_rpivid_job_state_e state;
};

int bcm2711_rpivid_hevc_job_initialize(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  struct bcm2711_rpivid_buffers_s *buffers,
  struct bcm2711_rpivid_phase1_s *phase1,
  struct bcm2711_rpivid_phase2_s *phase2);
int bcm2711_rpivid_hevc_job_initialize_dpb(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  struct bcm2711_rpivid_buffers_s *buffers,
  struct bcm2711_rpivid_phase1_s *phase1,
  struct bcm2711_rpivid_phase2_s *phase2,
  struct bcm2711_rpivid_hevc_dpb_s *dpb);
int bcm2711_rpivid_hevc_job_prepare(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const uint8_t *nal, uint64_t dma_address, uint32_t column_bytes);
int bcm2711_rpivid_hevc_job_prepare_picture(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packets,
  uint32_t slice_count, uint32_t column_bytes);
int bcm2711_rpivid_hevc_job_prepare_prediction_frame(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packets,
  uint32_t slice_count, uint8_t slice_type, uint32_t column_bytes);

/* Prepare one IDR or TRAIL I/P picture against the runner's bound DPB. The
 * current surface is selected by DPB slot, phase-1 receives the reference
 * messages and phase-2 maps all referenced surfaces. Completion invalidates
 * that slot and commits the stored plan; timeout/fault leaves it uncommitted. */
int bcm2711_rpivid_hevc_job_prepare_frame(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const uint8_t *nal, uint64_t dma_address, uint32_t column_bytes);
int bcm2711_rpivid_hevc_job_submit(
  struct bcm2711_rpivid_hevc_job_runner_s *runner,
  const struct bcm2711_rpivid_irq_s *irq);
int bcm2711_rpivid_hevc_job_poll(
  struct bcm2711_rpivid_hevc_job_runner_s *runner);
int bcm2711_rpivid_hevc_job_timeout(
  struct bcm2711_rpivid_hevc_job_runner_s *runner);
int bcm2711_rpivid_hevc_job_copy_output(
  const struct bcm2711_rpivid_hevc_job_runner_s *runner, uint32_t slot,
  void *output, size_t capacity, size_t *copied);
int bcm2711_rpivid_hevc_job_copy_next_output(
  struct bcm2711_rpivid_hevc_job_runner_s *runner, bool flush,
  uint32_t *slot, void *output, size_t capacity, size_t *copied);
int bcm2711_rpivid_hevc_job_close(
  struct bcm2711_rpivid_hevc_job_runner_s *runner);
int bcm2711_rpivid_hevc_job_recover_close(
  struct bcm2711_rpivid_hevc_job_runner_s *runner);
