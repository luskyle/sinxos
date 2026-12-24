/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_command.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "drivers/media/bcm2711_rpivid_phase1.h"
#include "drivers/media/bcm2711_rpivid_hevc_prob.h"
#include "drivers/media/bcm2711_rpivid_hevc_bitstream.h"
#include "drivers/media/bcm2711_rpivid_hevc_sps.h"
#include "drivers/media/bcm2711_rpivid_hevc_pps.h"
#include "drivers/media/bcm2711_rpivid_hevc_slice.h"
#include "drivers/media/bcm2711_rpivid_hevc_job.h"
#include "drivers/media/bcm2711_rpivid_phase2.h"
#include "drivers/media/bcm2711_rpivid_hevc_job_runner.h"

#include "raspi4b_rpivid_command.h"
#include "raspi4b_rpivid_phase1.h"
#include "raspi4b_rpivid_resources.h"
#include "raspi4b_rpivid_phase2.h"
#include "raspi4b_rpivid_buffers.h"

#define RPIVID_COMMAND_SELFTEST_BYTES 256u

#ifdef CONFIG_RASPI4B_RPIVID_COMMAND_SELFTEST
static uint8_t g_rpivid_command_selftest[RPIVID_COMMAND_SELFTEST_BYTES]
  __attribute__((aligned(BCM2711_RPIVID_COMMAND_ALIGNMENT)));
#endif

static int rpivid_command_native_flush(void *context,
                                       const uint8_t *buffer, size_t bytes)
{
  uintptr_t start;

  (void)context;
  if (buffer == NULL || bytes == 0 ||
      (bytes & (BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u)) != 0 ||
      ((uintptr_t)buffer & (BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u)) != 0)
    {
      return -EINVAL;
    }
  start = (uintptr_t)buffer;
  if (start > UINTPTR_MAX - bytes)
    {
      return -EOVERFLOW;
    }
  up_clean_dcache(start, start + bytes);
  ARM64_DSB();
  return 0;
}

static const struct bcm2711_rpivid_command_ops_s g_rpivid_command_ops =
{
  .flush = rpivid_command_native_flush
};

int raspi4b_rpivid_command_initialize(
  struct raspi4b_rpivid_command_s *session, uint8_t *buffer,
  uint64_t device_address, size_t capacity)
{
  if (session == NULL)
    {
      return -EINVAL;
    }
  if (session->command.identity != NULL)
    {
      return -EBUSY;
    }
  return bcm2711_rpivid_command_initialize(&session->command,
                                            &g_rpivid_command_ops, NULL,
                                            buffer, device_address, capacity);
}

int raspi4b_rpivid_command_reset(
  struct raspi4b_rpivid_command_s *session)
{
  return bcm2711_rpivid_command_reset(session == NULL ? NULL :
                                      &session->command);
}

int raspi4b_rpivid_command_close(
  struct raspi4b_rpivid_command_s *session)
{
  int ret = bcm2711_rpivid_command_close(session == NULL ? NULL :
                                         &session->command);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_rpivid_command_selftest(
  struct raspi4b_rpivid_command_test_result_s *result)
{
#ifdef CONFIG_RASPI4B_RPIVID_COMMAND_SELFTEST
  struct raspi4b_rpivid_command_test_result_s local;
  struct raspi4b_rpivid_command_s session;
  int cleanup = 0;
  int ret;
  unsigned int i;

  if (result == NULL)
    {
      return -EINVAL;
    }
  memset(result, 0, sizeof(*result));
  memset(&local, 0, sizeof(local));
  memset(&session, 0, sizeof(session));
  memset(g_rpivid_command_selftest, 0xa5, sizeof(g_rpivid_command_selftest));

  ret = raspi4b_rpivid_command_initialize(
          &session, g_rpivid_command_selftest,
          (uint64_t)(uintptr_t)g_rpivid_command_selftest,
          sizeof(g_rpivid_command_selftest));
  if (ret == 0)
    {
      static const uint32_t offsets[] =
      {
        BCM2711_RPIVID_CMD_REG_SPS0,
        BCM2711_RPIVID_CMD_REG_SPS1,
        BCM2711_RPIVID_CMD_REG_PPS,
        BCM2711_RPIVID_CMD_REG_SLICE,
        BCM2711_RPIVID_CMD_REG_TILESTART,
        BCM2711_RPIVID_CMD_REG_TILEEND,
        BCM2711_RPIVID_CMD_REG_SLICESTART,
        BCM2711_RPIVID_CMD_REG_MODE,
        BCM2711_RPIVID_CMD_REG_QP,
        BCM2711_RPIVID_CMD_REG_CONTROL,
        BCM2711_RPIVID_CMD_REG_STATUS,
        BCM2711_RPIVID_CMD_REG_BFBASE,
        BCM2711_RPIVID_CMD_REG_BFNUM,
        BCM2711_RPIVID_CMD_REG_BFCONTROL,
        BCM2711_RPIVID_CMD_REG_SLICECMDS,
        BCM2711_RPIVID_CMD_REG_BEGINTILEEND,
        BCM2711_RPIVID_CMD_REG_TRANSFER,
        BCM2711_RPIVID_CMD_PROB_FIRST,
        BCM2711_RPIVID_CMD_PROB_LAST,
        BCM2711_RPIVID_CMD_SCALING_FIRST,
        BCM2711_RPIVID_CMD_SCALING_LAST,
        BCM2711_RPIVID_CMD_SLICE_MSG_FIRST,
        BCM2711_RPIVID_CMD_SLICE_MSG_LAST
      };

      for (i = 0; i < sizeof(offsets) / sizeof(offsets[0]); i++)
        {
          ret = bcm2711_rpivid_command_append(&session.command, offsets[i],
                                              UINT32_C(0x10203040) + i);
          if (ret < 0)
            {
              break;
            }
        }
      if (ret == 0)
        {
          static const uint8_t packet[4] =
          {
            0x00, 0x00, 0x00, 0x01
          };
          struct bcm2711_rpivid_bitstream_request_s request;
          struct bcm2711_rpivid_bitstream_snapshot_s snapshot;

          memset(&request, 0, sizeof(request));
          request.data = packet;
          request.data_size = sizeof(packet);
          request.bit_size = 32;
          request.dma_address = (uint64_t)(uintptr_t)packet;
          request.use_emulation_prevention = true;
          ret = bcm2711_rpivid_bitstream_append(&session.command, NULL,
                                                &request, &snapshot);
          if (ret == 0)
            {
              local.bitstream_ok =
                !snapshot.copied && snapshot.bytes == sizeof(packet) &&
                snapshot.bfnum == sizeof(packet) &&
                snapshot.bfbase ==
                  (uint32_t)((uint64_t)(uintptr_t)packet >> 6) &&
                snapshot.bfcontrol_stop ==
                  (snapshot.offset | BCM2711_RPIVID_BITSTREAM_STOP) &&
                snapshot.bfcontrol_start ==
                  (snapshot.offset | BCM2711_RPIVID_BITSTREAM_USE_EMU) &&
                session.command.count == 27;
              if (!local.bitstream_ok)
                {
                  ret = -EUCLEAN;
                }
            }
        }
      if (ret == 0)
        {
          local.commands = session.command.count;
          local.used_bytes = session.command.count *
                             BCM2711_RPIVID_COMMAND_ENTRY_SIZE;
          local.rejected_start =
            bcm2711_rpivid_command_append(&session.command, UINT32_C(0x6c),
                                          UINT32_MAX) == -EINVAL;
          local.rejected_phase2 =
            bcm2711_rpivid_command_append(&session.command, UINT32_C(0x8000),
                                          UINT32_MAX) == -EINVAL;
          local.rejected_version =
            bcm2711_rpivid_command_append(&session.command, UINT32_C(0x3c),
                                          UINT32_MAX) == -EINVAL;
          ret = bcm2711_rpivid_command_seal(&session.command);
        }
      if (ret == 0)
        {
          /* These structures total ~16 KiB; the init task stack is only
           * 8 KiB, so keep them off the stack. The selftest runs once at
           * boot and is not reentrant.
           */
          static struct bcm2711_rpivid_command_s plan_command;
          static struct bcm2711_rpivid_hevc_prob_request_s prob_request;
          static struct bcm2711_rpivid_hevc_prob_snapshot_s prob_snapshot;
          static struct bcm2711_rpivid_hevc_sps_s sps;
          static struct bcm2711_rpivid_hevc_pps_s pps;
          static struct bcm2711_rpivid_hevc_slice_s slice;
          static struct bcm2711_rpivid_hevc_idr_plan_s job_plan;
          static struct bcm2711_rpivid_hevc_pps_s job_pps;
          static struct bcm2711_rpivid_hevc_slice_s job_slice;
          static struct bcm2711_rpivid_command_s job_command;
          static struct bcm2711_rpivid_phase1_plan_s phase2_phase1;
          static struct bcm2711_rpivid_phase2_output_s phase2_output;
          static struct bcm2711_rpivid_phase2_aux_s phase2_aux;
          static struct bcm2711_rpivid_phase2_plan_s phase2_plan;
          static struct raspi4b_rpivid_phase2_s native_phase2;
          static struct raspi4b_rpivid_buffers_s workspace;
          static struct bcm2711_rpivid_buffers_config_s buffers_config;
          static struct raspi4b_rpivid_phase1_s runner_phase1;
          static struct raspi4b_rpivid_phase2_s runner_phase2;
          static struct bcm2711_rpivid_hevc_job_runner_s job_runner;
          static struct bcm2711_rpivid_phase1_scratch_s scratch;
          static struct bcm2711_rpivid_phase1_plan_s plan;
          static struct raspi4b_rpivid_phase1_s native_phase1;

          local.sealed = session.command.sealed;
          local.padded_bytes = session.command.padded_bytes;
          plan_command = session.command;
          /* phase1_prepare requires command->identity == command; a plain
           * copy would still point at session.command and be rejected.
           */
          plan_command.identity = &plan_command;
          plan_command.device_address = UINT64_C(0x00100000);
          scratch.pu_address = UINT64_C(0x00200000);
          scratch.coeff_address = UINT64_C(0x00300000);
          scratch.pu_size = 4096;
          scratch.coeff_size = 4096;
          scratch.pic_height_in_ctbs_y = 4;
          ret = bcm2711_rpivid_phase1_prepare(&plan_command, &scratch,
                                               &plan);
          if (ret == 0)
            {
              local.plan_ok =
                plan.pu_base == UINT32_C(0x8000) &&
                plan.pu_stride == 16 &&
                plan.coeff_base == UINT32_C(0xc000) &&
                plan.coeff_stride == 16 &&
                plan.cmd_base == UINT32_C(0x4000) &&
                plan.cmd_count == session.command.count;
              if (!local.plan_ok)
                {
                  ret = -EUCLEAN;
                }
            }
          if (ret == 0)
            {
              memset(&native_phase1, 0, sizeof(native_phase1));
              ret = raspi4b_rpivid_phase1_initialize(&native_phase1);
              if (ret == 0)
                {
                  local.native_bound =
                    native_phase1.phase1.ready &&
                    native_phase1.phase1.hevc_base ==
                      RASPI4B_RPIVID_HEVC_ADDRESS;
                  ret = raspi4b_rpivid_phase1_close(&native_phase1);
                  if (ret == 0 && !local.native_bound)
                    {
                      ret = -EUCLEAN;
                    }
                }
            }
          if (ret == 0)
            {
              prob_request.slice_type = BCM2711_RPIVID_HEVC_SLICE_I;
              prob_request.cabac_init_flag = false;
              prob_request.slice_qp = 26;
              ret = bcm2711_rpivid_hevc_probability_compute(&prob_request,
                                                             &prob_snapshot);
              if (ret == 0)
                {
                  local.prob_ok =
                    prob_snapshot.init_type == 0 &&
                    prob_snapshot.words[0] == UINT32_C(0x1f00110e) &&
                    prob_snapshot.words[38] == UINT32_C(0x00001f00) &&
                    prob_snapshot.probabilities[154] == 0 &&
                    prob_snapshot.probabilities[155] == 0;
                  if (!local.prob_ok)
                    {
                      ret = -EUCLEAN;
                    }
                }
            }
          if (ret == 0)
            {
              static const uint8_t golden_sps[27] =
              {
                0x42, 0x01, 0x01, 0x01, 0x60, 0x00, 0x00, 0x03, 0x00,
                0xb0, 0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00, 0x5d,
                0xa0, 0x20, 0x81, 0x05, 0xe4, 0xe4, 0xb4, 0x9a, 0xc8
              };

              memset(&sps, 0, sizeof(sps));
              ret = bcm2711_rpivid_hevc_sps_parse(golden_sps,
                                                   sizeof(golden_sps), &sps);
              if (ret == 0)
                {
                  local.sps_ok =
                    sps.nal_unit_type == BCM2711_RPIVID_HEVC_NAL_SPS &&
                    sps.width == 64 && sps.height == 64 &&
                    sps.log2_ctb_size == 6 &&
                    sps.log2_max_luma_transform_block_size == 4;
                  if (!local.sps_ok)
                    {
                      ret = -EUCLEAN;
                    }
                }
            }
          if (ret == 0)
            {
              static const uint8_t golden_pps[10] =
              {
                0x44, 0x01, 0xc5, 0x92, 0x72,
                0x8a, 0x6d, 0x78, 0xa6, 0x51
              };

              memset(&pps, 0, sizeof(pps));
              ret = bcm2711_rpivid_hevc_pps_parse(golden_pps,
                                                   sizeof(golden_pps), &sps,
                                                   &pps);
              if (ret == 0)
                {
                  local.pps_ok =
                    pps.pps_id == 0 && pps.sps_id == sps.sps_id &&
                    pps.num_ref_idx_l0_default_active_minus1 == 3 &&
                    pps.init_qp_minus26 == -3 &&
                    !pps.tiles_enabled &&
                    pps.log2_parallel_merge_level_minus2 == 1;
                  if (!local.pps_ok)
                    {
                      ret = -EUCLEAN;
                    }
                }
            }
          if (ret == 0)
            {
              static const uint8_t golden_slice[11] =
              {
                0x26, 0x01, 0xb3, 0xc4, 0x32, 0x19,
                0x38, 0xde, 0xad, 0xbe, 0xef
              };

              memset(&slice, 0, sizeof(slice));
              ret = bcm2711_rpivid_hevc_slice_parse(
                      golden_slice, sizeof(golden_slice), &sps, &pps, &slice);
              if (ret == 0)
                {
                  local.slice_ok =
                    slice.nal_unit_type == 19 && slice.pps_id == pps.pps_id &&
                    slice.slice_type == 2 && slice.sao_luma &&
                    slice.sao_chroma && slice.slice_qp_delta == 4 &&
                    slice.cb_qp_offset == -1 &&
                    slice.cr_qp_offset == 2 &&
                    slice.beta_offset_div2 == -1 &&
                    slice.tc_offset_div2 == 2 &&
                    slice.data_byte_offset == 7 && slice.bit_size == 88;
                  if (!local.slice_ok)
                    {
                      ret = -EUCLEAN;
                    }
                }
            }
          if (ret == 0)
            {
              static const uint8_t pps_no_wpp[10] =
              {
                0x44, 0x01, 0xc5, 0x92, 0x72,
                0x8a, 0x6d, 0x38, 0xa6, 0x51
              };
              static const uint8_t slice_no_wpp[11] =
              {
                0x26, 0x01, 0xb3, 0xc4, 0x32, 0x19,
                0x30, 0xde, 0xad, 0xbe, 0xef
              };

              memset(&job_command, 0, sizeof(job_command));
              memset(&job_pps, 0, sizeof(job_pps));
              memset(&job_slice, 0, sizeof(job_slice));
              memset(&workspace, 0, sizeof(workspace));
              memset(&buffers_config, 0, sizeof(buffers_config));
              buffers_config.command_size = 512;
              buffers_config.pu_size = 4096;
              buffers_config.coeff_size = 4096;
              buffers_config.bitstream_size = 4096;
              buffers_config.output_size = 12288;
              buffers_config.aux_size = 256;
              ret = raspi4b_rpivid_buffers_initialize(&workspace,
                                                      &buffers_config);
              if (ret == 0)
                {
                  local.buffers_ok =
                    workspace.buffers.identity == &workspace.buffers &&
                    workspace.buffers.command.cpu != NULL &&
                    workspace.buffers.output.cpu != NULL;
                  if (!local.buffers_ok)
                    {
                      ret = -EUCLEAN;
                    }
                }
              if (ret == 0)
                {
              ret = bcm2711_rpivid_hevc_pps_parse(
                      pps_no_wpp, sizeof(pps_no_wpp), &sps, &job_pps);
                }
              if (ret == 0)
                {
                  ret = bcm2711_rpivid_hevc_slice_parse(
                          slice_no_wpp, sizeof(slice_no_wpp), &sps, &job_pps,
                          &job_slice);
                }
              if (ret == 0)
                {
                  ret = bcm2711_rpivid_command_initialize(
                          &job_command, &g_rpivid_command_ops, NULL,
                          workspace.buffers.command.cpu,
                          workspace.buffers.command.device_address,
                          workspace.buffers.command.size);
                }
              if (ret == 0)
                {
                  ret = bcm2711_rpivid_hevc_idr_job_append(
                          &job_command, NULL, &sps, &job_pps, &job_slice,
                          slice_no_wpp,
                          (uint64_t)(uintptr_t)slice_no_wpp, &job_plan);
                }
              if (ret == 0)
                {
                  local.job_ok =
                    job_command.count == BCM2711_RPIVID_HEVC_IDR_COMMANDS &&
                    job_plan.commands == 60 && job_plan.sps0 ==
                      UINT32_C(0x11884263) && job_plan.slice_qp_y == 27 &&
                    job_plan.final_status == UINT32_C(1);
                  if (!local.job_ok)
                    {
                      ret = -EUCLEAN;
                    }
                }
              if (ret == 0)
                {
                  memset(&phase2_phase1, 0, sizeof(phase2_phase1));
                  phase2_phase1.pu_base = UINT32_C(0x8000);
                  phase2_phase1.pu_stride = 1;
                  phase2_phase1.coeff_base = UINT32_C(0xc000);
                  phase2_phase1.coeff_stride = 2;
                  phase2_phase1.cmd_count = 27;
                  phase2_output.address =
                    workspace.buffers.output.device_address;
                  phase2_output.size = workspace.buffers.output.size;
                  phase2_output.column_bytes = 96;
                  phase2_aux.address = workspace.buffers.aux.device_address;
                  phase2_aux.size = workspace.buffers.aux.size;
                  ret = bcm2711_rpivid_phase2_prepare(
                          &sps, &job_pps, &job_slice, &phase2_phase1,
                          &phase2_output, &phase2_aux, &phase2_plan);
                }
              if (ret == 0)
                {
                  memset(&native_phase2, 0, sizeof(native_phase2));
                  ret = raspi4b_rpivid_phase2_initialize(&native_phase2);
                  if (ret == 0)
                    {
                      local.phase2_ok =
                        phase2_plan.count == BCM2711_RPIVID_PHASE2_WRITES &&
                        phase2_plan.config2 == UINT32_C(0x0fc3d888) &&
                        native_phase2.phase2.ready &&
                        native_phase2.phase2.hevc_base ==
                          RASPI4B_RPIVID_HEVC_ADDRESS;
                      ret = raspi4b_rpivid_phase2_close(&native_phase2);
                      if (ret == 0 && !local.phase2_ok)
                        {
                          ret = -EUCLEAN;
                        }
                    }
                }
              if (job_command.identity != NULL)
                {
                  int job_cleanup = bcm2711_rpivid_command_reset(&job_command);
                  if (job_cleanup == 0)
                    {
                      job_cleanup = bcm2711_rpivid_command_close(&job_command);
                    }
                  if (ret == 0 && job_cleanup < 0)
                    {
                      ret = job_cleanup;
                    }
                }
              if (ret == 0)
                {
                  memset(&runner_phase1, 0, sizeof(runner_phase1));
                  memset(&runner_phase2, 0, sizeof(runner_phase2));
                  memset(&job_runner, 0, sizeof(job_runner));
                  ret = raspi4b_rpivid_phase1_initialize(&runner_phase1);
                  if (ret == 0)
                    {
                      ret = raspi4b_rpivid_phase2_initialize(&runner_phase2);
                    }
                  if (ret == 0)
                    {
                      ret = bcm2711_rpivid_hevc_job_initialize(
                              &job_runner, &workspace.buffers,
                              &runner_phase1.phase1, &runner_phase2.phase2);
                    }
                  if (ret == 0)
                    {
                      ret = bcm2711_rpivid_hevc_job_prepare(
                              &job_runner, &sps, &job_pps, &job_slice,
                              slice_no_wpp, 0, 96);
                    }
                  if (ret == 0)
                    {
                      local.runner_ok =
                        job_runner.state == BCM2711_RPIVID_JOB_PREPARED &&
                        job_runner.command.sealed &&
                        job_runner.command.count == 60 &&
                        job_runner.phase1_plan.cmd_count == 60 &&
                        job_runner.phase2_plan.count == 80;
                      if (!local.runner_ok)
                        {
                          ret = -EUCLEAN;
                        }
                    }
                  if (job_runner.identity != NULL)
                    {
                      (void)bcm2711_rpivid_hevc_job_close(&job_runner);
                    }
                  if (runner_phase1.phase1.identity != NULL)
                    {
                      (void)raspi4b_rpivid_phase1_close(&runner_phase1);
                    }
                  if (runner_phase2.phase2.identity != NULL)
                    {
                      (void)raspi4b_rpivid_phase2_close(&runner_phase2);
                    }
                }
              raspi4b_rpivid_buffers_release(&workspace);
            }
        }
      if (ret == 0)
        {
          ret = raspi4b_rpivid_command_reset(&session);
        }
      if (ret == 0)
        {
          local.reset = session.command.count == 0 &&
                        !session.command.sealed &&
                        !session.command.fault;
        }
    }

  if (session.command.identity != NULL)
    {
      cleanup = raspi4b_rpivid_command_close(&session);
    }
  local.recovery_error = cleanup;
  if (ret == 0 && cleanup < 0)
    {
      ret = cleanup;
    }
  *result = local;
  return ret;
#else
  if (result != NULL)
    {
      memset(result, 0, sizeof(*result));
    }
  return -ENODEV;
#endif
}
