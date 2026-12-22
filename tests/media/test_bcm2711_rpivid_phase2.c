/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_phase2.h"

#define HEVC_BASE ((uintptr_t)0x00400000u)
#define OUTPUT_ADDRESS UINT64_C(0x01000000)
#define AUX_ADDRESS UINT64_C(0x01800000)

static const uint8_t g_sps[27] =
{
  0x42, 0x01, 0x01, 0x01, 0x60, 0x00, 0x00, 0x03, 0x00, 0xb0,
  0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00, 0x5d, 0xa0, 0x20,
  0x81, 0x05, 0xe4, 0xe4, 0xb4, 0x9a, 0xc8
};
static const uint8_t g_pps[10] =
{
  0x44, 0x01, 0xc5, 0x92, 0x72, 0x8a, 0x6d, 0x38, 0xa6, 0x51
};
static const uint8_t g_slice[11] =
{
  0x26, 0x01, 0xb3, 0xc4, 0x32, 0x19, 0x30, 0xde, 0xad, 0xbe, 0xef
};

struct fake_s
{
  unsigned int writes;
  uint32_t offsets[100];
  uint32_t values[100];
  int fail_write;
};

bool up_interrupt_context(void)
{
  return false;
}

static int fake_write(void *context, uintptr_t address, uint32_t value)
{
  struct fake_s *fake = context;
  unsigned int index = fake->writes++;

  assert(address >= HEVC_BASE && address - HEVC_BASE <= 0x93fc);
  if ((int)index == fake->fail_write)
    {
      return -EIO;
    }
  assert(index < 100);
  fake->offsets[index] = (uint32_t)(address - HEVC_BASE);
  fake->values[index] = value;
  return 0;
}

static const struct bcm2711_rpivid_phase2_ops_s g_ops =
{
  .write32 = fake_write
};

static void reset_fake(struct fake_s *fake)
{
  memset(fake, 0, sizeof(*fake));
  fake->fail_write = -1;
}

static void reset_irq(struct bcm2711_rpivid_irq_s *irq)
{
  memset(irq, 0, sizeof(*irq));
  irq->identity = irq;
  irq->ready = true;
  irq->attached = true;
  irq->active = true;
  irq->active2_dispatches = 5;
  irq->dispatches = 5;
}

static void defaults(const struct bcm2711_rpivid_hevc_sps_s *saved_sps,
                     const struct bcm2711_rpivid_hevc_pps_s *saved_pps,
                     const struct bcm2711_rpivid_hevc_slice_s *saved_slice,
                     struct bcm2711_rpivid_hevc_sps_s *sps,
                     struct bcm2711_rpivid_hevc_pps_s *pps,
                     struct bcm2711_rpivid_hevc_slice_s *slice,
                     struct bcm2711_rpivid_phase1_plan_s *phase1,
                     struct bcm2711_rpivid_phase2_output_s *output,
                     struct bcm2711_rpivid_phase2_aux_s *aux)
{
  *sps = *saved_sps;
  *pps = *saved_pps;
  *slice = *saved_slice;
  memset(phase1, 0, sizeof(*phase1));
  phase1->pu_base = UINT32_C(0x8000);
  phase1->pu_stride = 1;
  phase1->coeff_base = UINT32_C(0xc000);
  phase1->coeff_stride = 2;
  phase1->cmd_count = 27;
  output->address = OUTPUT_ADDRESS;
  output->size = 12288;
  output->column_bytes = 96;
  aux->address = AUX_ADDRESS;
  aux->size = 256;
}

int main(void)
{
  struct bcm2711_rpivid_hevc_sps_s saved_sps, sps;
  struct bcm2711_rpivid_hevc_pps_s saved_pps, pps;
  struct bcm2711_rpivid_hevc_slice_s saved_slice, slice;
  struct bcm2711_rpivid_phase1_plan_s phase1;
  struct bcm2711_rpivid_phase2_output_s output;
  struct bcm2711_rpivid_phase2_aux_s aux;
  struct bcm2711_rpivid_phase2_plan_s plan;
  struct bcm2711_rpivid_phase2_s phase2;
  struct bcm2711_rpivid_irq_s irq;
  struct fake_s fake;
  int ret;

  assert(bcm2711_rpivid_hevc_sps_parse(g_sps, sizeof(g_sps), &saved_sps) == 0);
  assert(bcm2711_rpivid_hevc_pps_parse(g_pps, sizeof(g_pps), &saved_sps,
                                        &saved_pps) == 0);
  assert(bcm2711_rpivid_hevc_slice_parse(g_slice, sizeof(g_slice), &saved_sps,
                                          &saved_pps, &saved_slice) == 0);
  defaults(&saved_sps, &saved_pps, &saved_slice, &sps, &pps, &slice,
           &phase1, &output, &aux);

  assert(bcm2711_rpivid_phase2_prepare(
           &sps, &pps, &slice, &phase1, &output, &aux, &plan) == 0);
  assert(plan.count == 80 && plan.num_rows == 1 &&
         plan.config2 == UINT32_C(0x0fc3d888) &&
         plan.frame_stride_encoded == 192 &&
         plan.colmv_stride_encoded == 1);
  assert(plan.writes[0].offset == UINT32_C(0x8000) &&
         plan.writes[0].value == UINT32_C(0x8000) &&
         plan.writes[1].value == 1 && plan.writes[2].value == UINT32_C(0xc000) &&
         plan.writes[3].value == 2);
  assert(plan.writes[4].offset == UINT32_C(0x8018) &&
         plan.writes[4].value == UINT32_C(0x40000) &&
         plan.writes[5].offset == UINT32_C(0x8020) &&
         plan.writes[5].value == UINT32_C(0x40080) &&
         plan.writes[6].value == 192 && plan.writes[7].value == 192);
  assert(plan.writes[8].offset == UINT32_C(0x9000) &&
         plan.writes[68].offset == UINT32_C(0x90f0) &&
         plan.writes[69].offset == UINT32_C(0x90f4) &&
         plan.writes[70].offset == UINT32_C(0x90f8) &&
         plan.writes[71].offset == UINT32_C(0x90fc) &&
         plan.writes[72].offset == UINT32_C(0x8014) &&
         plan.writes[72].value == plan.config2 &&
         plan.writes[73].value == UINT32_C(0x00400040) &&
         plan.writes[74].value == 0 && plan.writes[75].value == 1 &&
         plan.writes[76].value == 1 &&
         plan.writes[77].value == UINT32_C(0x60000) &&
         plan.writes[78].value == 0 &&
         plan.writes[79].offset == UINT32_C(0x8010) &&
         plan.writes[79].value == 1);

  sps.bit_depth_luma_minus8 = 2;
  sps.bit_depth_chroma_minus8 = 2;
  assert(bcm2711_rpivid_phase2_prepare(
           &sps, &pps, &slice, &phase1, &output, &aux, &plan) == 0);
  assert((plan.config2 & (UINT32_C(3) << 8)) == (UINT32_C(3) << 8) &&
         plan.config2 != UINT32_C(0x0fc3d888));

  defaults(&saved_sps, &saved_pps, &saved_slice, &sps, &pps, &slice,
           &phase1, &output, &aux);
  output.column_bytes = 95;
  assert(bcm2711_rpivid_phase2_prepare(
           &sps, &pps, &slice, &phase1, &output, &aux, &plan) == -EINVAL);
  output.column_bytes = 96;
  output.size = 12287;
  assert(bcm2711_rpivid_phase2_prepare(
           &sps, &pps, &slice, &phase1, &output, &aux, &plan) == -ERANGE);
  output.size = 12288;
  output.address = OUTPUT_ADDRESS + 1;
  assert(bcm2711_rpivid_phase2_prepare(
           &sps, &pps, &slice, &phase1, &output, &aux, &plan) == -ERANGE);
  output.address = OUTPUT_ADDRESS;
  aux.size = 64;
  assert(bcm2711_rpivid_phase2_prepare(
           &sps, &pps, &slice, &phase1, &output, &aux, &plan) == -EINVAL);
  defaults(&saved_sps, &saved_pps, &saved_slice, &sps, &pps, &slice,
           &phase1, &output, &aux);
  sps.temporal_mvp_enabled = false;
  assert(bcm2711_rpivid_phase2_prepare(
           &sps, &pps, &slice, &phase1, &output, NULL, &plan) == 0 &&
         plan.writes[75].value == 0 && plan.writes[77].value == 0);

  defaults(&saved_sps, &saved_pps, &saved_slice, &sps, &pps, &slice,
           &phase1, &output, &aux);
  reset_fake(&fake);
  memset(&phase2, 0, sizeof(phase2));
  assert(bcm2711_rpivid_phase2_initialize(&phase2, &g_ops, &fake,
                                           HEVC_BASE) == 0);
  reset_irq(&irq);
  assert(bcm2711_rpivid_phase2_start(&phase2, &sps, &pps, &slice, &phase1,
                                      &output, &aux, &irq) == 0);
  assert(fake.writes == 80 && phase2.busy && !phase2.fault &&
         fake.offsets[0] == UINT32_C(0x8000) &&
         fake.offsets[79] == UINT32_C(0x8010) && fake.values[79] == 1);
  assert(bcm2711_rpivid_phase2_poll(&phase2) == -EAGAIN);
  irq.active2_dispatches++;
  assert(bcm2711_rpivid_phase2_poll(&phase2) == 1 &&
         !phase2.busy && phase2.completed);
  assert(bcm2711_rpivid_phase2_finish(&phase2) == 0 &&
         bcm2711_rpivid_phase2_close(&phase2) == 0);

  for (unsigned int fail = 0; fail <= 79; fail += 79)
    {
      reset_fake(&fake);
      memset(&phase2, 0, sizeof(phase2));
      assert(bcm2711_rpivid_phase2_initialize(&phase2, &g_ops, &fake,
                                               HEVC_BASE) == 0);
      reset_irq(&irq);
      fake.fail_write = (int)fail;
      assert(bcm2711_rpivid_phase2_start(
               &phase2, &sps, &pps, &slice, &phase1, &output, &aux,
               &irq) == -EIO && phase2.fault);
      if (fail == 0)
        {
          assert(!phase2.busy &&
                 bcm2711_rpivid_phase2_recover_close(&phase2) == 0);
        }
      else
        {
          assert(phase2.busy &&
                 bcm2711_rpivid_phase2_recover_close(&phase2) == -EBUSY);
        }
    }

  reset_fake(&fake);
  memset(&phase2, 0, sizeof(phase2));
  assert(bcm2711_rpivid_phase2_initialize(&phase2, &g_ops, &fake,
                                           HEVC_BASE) == 0);
  reset_irq(&irq);
  assert(bcm2711_rpivid_phase2_start(&phase2, &sps, &pps, &slice, &phase1,
                                      &output, &aux, &irq) == 0);
  assert(bcm2711_rpivid_phase2_timeout(&phase2) == -ETIMEDOUT && phase2.fault &&
         phase2.busy && bcm2711_rpivid_phase2_recover_close(&phase2) ==
         -EBUSY);

  defaults(&saved_sps, &saved_pps, &saved_slice, &sps, &pps, &slice,
           &phase1, &output, &aux);
  pps.entropy_coding_sync_enabled = true;
  ret = bcm2711_rpivid_phase2_prepare(
          &sps, &pps, &slice, &phase1, &output, &aux, &plan);
  assert(ret == 0 && plan.count == BCM2711_RPIVID_PHASE2_WRITES &&
         plan.num_rows == 1);
  pps.entropy_coding_sync_enabled = false;
  pps.tiles_enabled = true;
  ret = bcm2711_rpivid_phase2_prepare(
          &sps, &pps, &slice, &phase1, &output, &aux, &plan);
  assert(ret == 0 && plan.count == BCM2711_RPIVID_PHASE2_WRITES &&
         plan.num_rows == 1);
  return 0;
}
