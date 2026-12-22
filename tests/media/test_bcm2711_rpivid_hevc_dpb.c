/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_hevc_dpb.h"

#define MAX_FILE 4096u
#define MAX_NALS 8u

struct nal_s
{
  uint8_t data[128];
  size_t size;
};

static size_t split_annexb(const uint8_t *file, size_t size,
                           struct nal_s *nals, size_t capacity)
{
  size_t starts[MAX_NALS];
  size_t prefix[MAX_NALS];
  size_t count = 0;
  size_t position = 0;

  while (position + 3u <= size)
    {
      if (file[position] == 0 && file[position + 1u] == 0 &&
          file[position + 2u] == 1)
        {
          assert(count < capacity);
          starts[count] = position + 3u;
          prefix[count++] = 3u;
          position += 3u;
        }
      else if (position + 4u <= size && file[position] == 0 &&
               file[position + 1u] == 0 && file[position + 2u] == 0 &&
               file[position + 3u] == 1)
        {
          assert(count < capacity);
          starts[count] = position + 4u;
          prefix[count++] = 4u;
          position += 4u;
        }
      else
        {
          position++;
        }
    }
  for (size_t index = 0; index < count; index++)
    {
      size_t end = index + 1u < count ?
                   starts[index + 1u] - prefix[index + 1u] : size;

      assert(end > starts[index] && end - starts[index] <=
             sizeof(nals[index].data));
      nals[index].size = end - starts[index];
      memcpy(nals[index].data, file + starts[index], nals[index].size);
    }
  return count;
}

static void defaults(struct bcm2711_rpivid_hevc_dpb_config_s *config,
                     uint32_t count)
{
  memset(config, 0, sizeof(*config));
  config->surface_count = count;
  for (uint32_t index = 0; index < count; index++)
    {
      config->surface[index].address =
        UINT64_C(0x01000000) + (uint64_t)index * UINT64_C(0x00010000);
      config->surface[index].size = 12288;
      config->surface[index].aux_address =
        UINT64_C(0x01800000) + (uint64_t)index * UINT64_C(0x00001000);
      config->surface[index].aux_size = 256;
    }
}

static void expect_plan_reject(
  const struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice, int error)
{
  struct bcm2711_rpivid_hevc_dpb_plan_s plan;
  struct bcm2711_rpivid_hevc_dpb_plan_s sentinel;

  memset(&sentinel, 0xa5, sizeof(sentinel));
  plan = sentinel;
  assert(bcm2711_rpivid_hevc_dpb_prepare(dpb, sps, pps, slice, &plan) ==
         error);
  assert(memcmp(&plan, &sentinel, sizeof(plan)) == 0);
}

static int load_fixture(const char *path,
                        struct bcm2711_rpivid_hevc_sps_s *sps,
                        struct bcm2711_rpivid_hevc_pps_s *pps,
                        struct bcm2711_rpivid_hevc_slice_s *idr,
                        struct bcm2711_rpivid_hevc_slice_s *p)
{
  struct nal_s nals[MAX_NALS];
  uint8_t file[MAX_FILE];
  size_t count;
  size_t size;
  struct nal_s *sps_nal = NULL;
  struct nal_s *pps_nal = NULL;
  struct nal_s *idr_nal = NULL;
  struct nal_s *p_nal = NULL;
  FILE *input = fopen(path, "rb");

  if (input == NULL)
    {
      return -ENOENT;
    }
  size = fread(file, 1, sizeof(file), input);
  assert(ferror(input) == 0 && feof(input) && size < sizeof(file));
  fclose(input);
  count = split_annexb(file, size, nals, MAX_NALS);
  for (size_t index = 0; index < count; index++)
    {
      unsigned int type = (nals[index].data[0] >> 1) & 0x3fu;

      if (type == 33)
        sps_nal = &nals[index];
      else if (type == 34)
        pps_nal = &nals[index];
      else if (type == 20)
        idr_nal = &nals[index];
      else if (type == 1)
        p_nal = &nals[index];
    }
  if (sps_nal == NULL || pps_nal == NULL || idr_nal == NULL || p_nal == NULL)
    {
      return -ENODATA;
    }
  if (bcm2711_rpivid_hevc_sps_parse(sps_nal->data, sps_nal->size, sps) < 0 ||
      bcm2711_rpivid_hevc_pps_parse(pps_nal->data, pps_nal->size, sps, pps) < 0 ||
      bcm2711_rpivid_hevc_slice_parse(idr_nal->data, idr_nal->size,
                                      sps, pps, idr) < 0 ||
      bcm2711_rpivid_hevc_slice_parse(p_nal->data, p_nal->size,
                                      sps, pps, p) < 0)
    {
      return -EUCLEAN;
    }
  return 0;
}

int main(int argc, char **argv)
{
  struct bcm2711_rpivid_hevc_dpb_config_s config;
  struct bcm2711_rpivid_hevc_dpb_s dpb;
  struct bcm2711_rpivid_hevc_dpb_plan_s plan;
  struct bcm2711_rpivid_hevc_dpb_plan_s stale;
  struct bcm2711_rpivid_hevc_sps_s sps;
  uint8_t output_slot;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_slice_s idr;
  struct bcm2711_rpivid_hevc_slice_s p;
  struct bcm2711_rpivid_hevc_slice_s next;

  assert(argc == 2);
  assert(load_fixture(argv[1], &sps, &pps, &idr, &p) == 0);
  memset(&dpb, 0, sizeof(dpb));
  defaults(&config, 3);
  assert(bcm2711_rpivid_hevc_dpb_initialize(NULL, &config) == -EINVAL);
  assert(bcm2711_rpivid_hevc_dpb_initialize(&dpb, NULL) == -EINVAL);
  assert(bcm2711_rpivid_hevc_dpb_initialize(&dpb, &config) == 0 &&
         dpb.identity == &dpb && dpb.surface_count == 3 &&
         bcm2711_rpivid_hevc_dpb_initialize(&dpb, &config) == -EBUSY);

  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &idr, &plan) == 0);
  assert(plan.generation == 0 && plan.current_slot == 0 &&
         plan.current_poc == 0 && plan.reset_dpb &&
         !plan.suppress_output && !plan.suppress_rasl_output &&
         plan.current_reference && plan.rps_count == 0 &&
         plan.l0_count == 0 && !plan.collocated_valid &&
         plan.remove_mask == 0 && plan.references[0].surface.address ==
           UINT64_C(0x01000000));
  assert(bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0 &&
         dpb.generation == 1 && dpb.slot[0].present &&
         dpb.slot[0].reference && dpb.slot[0].output_pending &&
         dpb.previous_tid0_msb == 0 && dpb.previous_tid0_lsb == 0);
  assert(bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == -ECANCELED);

  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &p, &plan) == 0);
  assert(plan.current_slot == 1 && plan.current_poc == 1 &&
         !plan.reset_dpb && plan.current_reference &&
         plan.rps_count == 1 && plan.rps[0].slot == 0 &&
         plan.rps[0].delta_poc == -1 && plan.rps[0].used_by_current &&
         plan.l0_count == 1 && plan.l0[0] == 0 &&
         plan.no_backward_prediction && plan.collocated_valid &&
         plan.collocated_slot == 0 && plan.remove_mask == 0);
  assert(bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0 &&
         dpb.generation == 2 && dpb.slot[1].present &&
         dpb.slot[1].reference && dpb.slot[1].pic_order_cnt == 1);

  next = p;
  next.pic_order_cnt_lsb = 2;
  next.num_ref_idx_active_override = true;
  next.num_ref_idx_l0_active_minus1 = 1;
  next.collocated_ref_idx = 1;
  next.short_term_ref_pic_set.num_negative_pics = 2;
  next.short_term_ref_pic_set.delta_poc_s0[0] = -1;
  next.short_term_ref_pic_set.delta_poc_s0[1] = -2;
  next.short_term_ref_pic_set.used_by_curr_pic_s0[0] = true;
  next.short_term_ref_pic_set.used_by_curr_pic_s0[1] = true;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &next,
                                         &plan) == 0);
  assert(plan.current_slot == 2 && plan.current_poc == 2 &&
         plan.rps_count == 2 && plan.rps[0].slot == 1 &&
         plan.rps[1].slot == 0 && plan.l0_count == 2 &&
         plan.l0[0] == 1 && plan.l0[1] == 0 &&
         plan.collocated_valid && plan.collocated_slot == 0 &&
         plan.no_backward_prediction);
  assert(bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0);

  assert(bcm2711_rpivid_hevc_dpb_release_output(&dpb, 0) == 0 &&
         dpb.slot[0].present && dpb.slot[0].reference &&
         !dpb.slot[0].output_pending);
  assert(bcm2711_rpivid_hevc_dpb_release_output(&dpb, 1) == 0 &&
         bcm2711_rpivid_hevc_dpb_release_output(&dpb, 1) == -ENODATA);

  next.pic_order_cnt_lsb = 3;
  next.num_ref_idx_l0_active_minus1 = 0;
  next.collocated_ref_idx = 0;
  next.short_term_ref_pic_set.num_negative_pics = 1;
  next.short_term_ref_pic_set.used_by_curr_pic_s0[1] = false;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &next,
                                         &plan) == 0);
  assert(plan.current_slot == 0 && plan.current_poc == 3 &&
         plan.rps_count == 1 && plan.rps[0].slot == 2 &&
         plan.rps[0].delta_poc == -1 && plan.l0_count == 1 &&
         plan.l0[0] == 2 && plan.remove_mask ==
           (UINT16_C(1) << 0 | UINT16_C(1) << 1));
  stale = plan;
  assert(bcm2711_rpivid_hevc_dpb_release_output(&dpb, 2) == 0);
  assert(bcm2711_rpivid_hevc_dpb_commit(&dpb, &stale) == -ECANCELED);
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &next,
                                         &plan) == 0 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0 &&
         dpb.slot[0].present && dpb.slot[0].pic_order_cnt == 3 &&
         dpb.slot[2].present && dpb.slot[2].reference &&
         dpb.slot[1].present == false);

  next.pic_order_cnt_lsb = 4;
  next.short_term_ref_pic_set.delta_poc_s0[0] = -3;
  expect_plan_reject(&dpb, &sps, &pps, &next, -ENODATA);
  next = p;
  next.pic_order_cnt_lsb = 4;
  next.num_ref_idx_l0_active_minus1 = 2;
  expect_plan_reject(&dpb, &sps, &pps, &next, -EINVAL);
  next = p;
  next.nal_unit_type = 0;
  next.slice_type = 3;
  expect_plan_reject(&dpb, &sps, &pps, &next, -ENOTSUP);
  next = p;
  next.nal_unit_type = 22;
  expect_plan_reject(&dpb, &sps, &pps, &next, -ENOTSUP);
  next = p;
  next.first_slice_segment_in_pic = false;
  expect_plan_reject(&dpb, &sps, &pps, &next, -EINVAL);
  next = p;
  next.dependent_slice_segment = true;
  expect_plan_reject(&dpb, &sps, &pps, &next, -EINVAL);

  assert(bcm2711_rpivid_hevc_dpb_release_output(&dpb, 0) == 0);
  next = idr;
  next.no_output_of_prior_pics = true;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &next,
                                         &plan) == 0);
  assert(plan.reset_dpb && plan.drop_mask != 0 &&
         plan.remove_mask == plan.drop_mask);
  assert(bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0 &&
         plan.current_slot == 1 && dpb.slot[1].present &&
         dpb.slot[1].pic_order_cnt == 0 &&
         !dpb.slot[0].present && !dpb.slot[2].present);

  bcm2711_rpivid_hevc_dpb_close(&dpb);
  defaults(&config, 1);
  assert(bcm2711_rpivid_hevc_dpb_initialize(&dpb, &config) == 0);
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &idr, &plan) == 0 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0);
  expect_plan_reject(&dpb, &sps, &pps, &p, -ENOSPC);

  bcm2711_rpivid_hevc_dpb_close(&dpb);
  defaults(&config, 2);
  config.surface[1].address = config.surface[0].address + 64u;
  assert(bcm2711_rpivid_hevc_dpb_initialize(&dpb, &config) == -EINVAL);
  defaults(&config, 2);
  config.surface[0].aux_address = config.surface[0].address;
  assert(bcm2711_rpivid_hevc_dpb_initialize(&dpb, &config) == -EINVAL);
  defaults(&config, 2);
  config.surface[0].aux_address = 0;
  config.surface[0].aux_size = 0;
  assert(bcm2711_rpivid_hevc_dpb_initialize(&dpb, &config) == 0 &&
         bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &idr, &plan) == 0 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0);
  expect_plan_reject(&dpb, &sps, &pps, &p, -ENODATA);

  bcm2711_rpivid_hevc_dpb_close(&dpb);
  defaults(&config, 4);
  assert(bcm2711_rpivid_hevc_dpb_initialize(&dpb, &config) == 0);
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &idr, &plan) == 0 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0 &&
         bcm2711_rpivid_hevc_dpb_release_output(&dpb, 0) == 0);
  next = idr;
  next.nal_unit_type = BCM2711_RPIVID_HEVC_NAL_TRAIL_R;
  next.slice_type = 2;
  next.pic_order_cnt_lsb = 250;
  next.short_term_ref_pic_set.num_negative_pics = 0;
  next.slice_temporal_mvp_enabled = false;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &next,
                                         &plan) == 0 &&
         plan.current_poc == -6 && plan.current_slot == 1 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0);
  next.pic_order_cnt_lsb = 10;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &next,
                                         &plan) == 0 &&
         plan.current_poc == 10 && plan.current_slot == 0 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0);

  next = idr;
  next.nal_unit_type = BCM2711_RPIVID_HEVC_NAL_TRAIL_N;
  next.slice_type = 2;
  next.pic_order_cnt_lsb = 11;
  next.short_term_ref_pic_set.num_negative_pics = 0;
  next.slice_temporal_mvp_enabled = false;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &next,
                                         &plan) == 0 &&
         !plan.current_reference &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0 &&
         bcm2711_rpivid_hevc_dpb_release_output(&dpb, plan.current_slot) == 0 &&
         !dpb.slot[plan.current_slot].present);
  next = idr;
  next.nal_unit_type = BCM2711_RPIVID_HEVC_NAL_CRA;
  next.no_output_of_prior_pics = false;
  next.slice_temporal_mvp_enabled = false;
  next.pic_order_cnt_lsb = 11;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &next,
                                         &plan) == 0 &&
         !plan.reset_dpb && !plan.suppress_output &&
         !plan.suppress_rasl_output);
  next = idr;
  next.nal_unit_type = BCM2711_RPIVID_HEVC_NAL_CRA;
  next.no_output_of_prior_pics = true;
  next.pic_order_cnt_lsb = 0;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &next,
                                         &plan) == 0 &&
         plan.reset_dpb && plan.rps_count == 0 && plan.rps_mask == 0 &&
         plan.current_reference &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0 &&
         dpb.slot[plan.current_slot].reference &&
         !dpb.slot[plan.current_slot].long_term);
  next = p;
  next.nal_unit_type = BCM2711_RPIVID_HEVC_NAL_RASL_N;
  next.pic_order_cnt_lsb = 1;
  next.short_term_ref_pic_set.num_negative_pics = 1;
  next.short_term_ref_pic_set.delta_poc_s0[0] = -1;
  next.short_term_ref_pic_set.used_by_curr_pic_s0[0] = true;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &next,
                                         &plan) == 0 &&
         plan.suppress_output && plan.suppress_rasl_output &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0 &&
         !dpb.slot[plan.current_slot].output_pending &&
         bcm2711_rpivid_hevc_dpb_take_output(&dpb, &output_slot) == 0 &&
         output_slot != plan.current_slot);
  next = idr;
  next.nal_unit_type = BCM2711_RPIVID_HEVC_NAL_TRAIL_N;
  next.slice_type = 2u;
  next.slice_temporal_mvp_enabled = false;
  next.pic_order_cnt_lsb = 2;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &next,
                                         &plan) == 0 &&
         !plan.suppress_output && !plan.suppress_rasl_output &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0 &&
         dpb.slot[plan.current_slot].output_pending);
  bcm2711_rpivid_hevc_dpb_close(&dpb);
  return 0;
}
