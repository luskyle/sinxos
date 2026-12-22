/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_dpb.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcm2711_rpivid_hevc_slice.h"

#define BCM2711_RPIVID_HEVC_DPB_MAX_PICTURES 16u

struct bcm2711_rpivid_hevc_dpb_surface_s
{
  uint64_t address;
  size_t size;
  uint64_t aux_address;
  size_t aux_size;
};

struct bcm2711_rpivid_hevc_dpb_config_s
{
  uint32_t surface_count;
  struct bcm2711_rpivid_hevc_dpb_surface_s
    surface[BCM2711_RPIVID_HEVC_DPB_MAX_PICTURES];
};

struct bcm2711_rpivid_hevc_dpb_slot_s
{
  struct bcm2711_rpivid_hevc_dpb_surface_s surface;
  int32_t pic_order_cnt;
  uint16_t pic_order_cnt_lsb;
  uint32_t epoch;
  bool present;
  bool reference;
  bool long_term;
  bool output_pending;
};

struct bcm2711_rpivid_hevc_dpb_s
{
  struct bcm2711_rpivid_hevc_dpb_s *identity;
  uint32_t surface_count;
  uint32_t generation;
  int32_t previous_tid0_msb;
  uint16_t previous_tid0_lsb;
  uint32_t display_epoch;
  uint8_t reorder_delay;
  bool have_tid0;
  bool suppress_rasl_output;
  bool ready;
  struct bcm2711_rpivid_hevc_dpb_slot_s
    slot[BCM2711_RPIVID_HEVC_DPB_MAX_PICTURES];
};

struct bcm2711_rpivid_hevc_dpb_rps_entry_s
{
  uint8_t slot;
  int16_t delta_poc;
  bool used_by_current;
};

struct bcm2711_rpivid_hevc_dpb_lt_entry_s
{
  uint8_t slot;
  int32_t pic_order_cnt;
  uint16_t pic_order_cnt_lsb;
  bool used_by_current;
};

struct bcm2711_rpivid_hevc_dpb_reference_s
{
  struct bcm2711_rpivid_hevc_dpb_surface_s surface;
  int32_t pic_order_cnt;
  bool present;
};

struct bcm2711_rpivid_hevc_dpb_plan_s
{
  uint32_t generation;
  int32_t current_poc;
  uint16_t current_poc_lsb;
  uint16_t rps_mask;
  uint16_t remove_mask;
  uint16_t drop_mask;
  uint8_t current_slot;
  uint8_t current_nal_type;
  uint8_t current_slice_type;
  uint8_t current_temporal_id_plus1;
  uint8_t max_reorder_pics;
  uint8_t rps_count;
  uint8_t lt_count;
  uint8_t l0_count;
  uint8_t l1_count;
  uint8_t collocated_slot;
  bool current_reference;
  bool reset_dpb;
  bool no_backward_prediction;
  bool collocated_valid;
  bool suppress_output;
  bool suppress_rasl_output;
  struct bcm2711_rpivid_hevc_dpb_rps_entry_s rps[16];
  struct bcm2711_rpivid_hevc_dpb_lt_entry_s lt[16];
  uint8_t l0[BCM2711_RPIVID_HEVC_MAX_REFS];
  uint8_t l1[BCM2711_RPIVID_HEVC_MAX_REFS];
  struct bcm2711_rpivid_hevc_dpb_reference_s references[16];
};

/* Bind a fixed pool of 64-byte-aligned, non-overlapping output and optional
 * auxiliary surfaces. Reference pictures stay in their configured RPiVid
 * DPB slot until both reference and output use have ended. */
int bcm2711_rpivid_hevc_dpb_initialize(
  struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_dpb_config_s *config);

/* Resolve the first independent slice of an IDR, P or B TRAIL picture without
 * changing DPB state. The plan derives full POC, validates every short-term
 * and long-term RPS candidate, builds negative/positive/long-term temporary
 * lists, applies optional parsed L0/L1 list modifications, selects the
 * collocated reference and
 * reserves a reusable output slot. Other NAL types, invalid entries, missing
 * references and a full protected pool fail without publishing a plan. */
int bcm2711_rpivid_hevc_dpb_prepare(
  const struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  struct bcm2711_rpivid_hevc_dpb_plan_s *plan);

/* Resolve one additional independent slice of the same picture without
 * changing DPB state. This permits a non-first slice so multi-slice jobs can
 * derive that slice's own reference-list modification, collocated selection,
 * and prediction messages. The caller must compare the picture-level fields
 * with the first slice's plan before accepting the complete picture. */
int bcm2711_rpivid_hevc_dpb_prepare_slice(
  const struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  struct bcm2711_rpivid_hevc_dpb_plan_s *plan);

/* Atomically install the prepared current picture, retain every picture in
 * its RPS and release unreferenced leftovers when their output is no longer
 * pending. A stale generation is rejected. */
int bcm2711_rpivid_hevc_dpb_commit(
  struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_dpb_plan_s *plan);

/* Mark a completed display output as consumed. A slot that is still referenced
 * remains resident; an unreferenced one becomes free for a later plan. */
int bcm2711_rpivid_hevc_dpb_release_output(
  struct bcm2711_rpivid_hevc_dpb_s *dpb, uint8_t slot);

/* Take the next picture allowed by SPS max_num_reorder_pics in display
 * order. The smallest epoch is considered first, then the smallest POC.
 * References stay resident; only their pending-output flag is consumed. */
int bcm2711_rpivid_hevc_dpb_take_output(
  struct bcm2711_rpivid_hevc_dpb_s *dpb, uint8_t *slot);

/* Emit the smallest pending output regardless of reorder delay. This is for
 * an explicit stream end/flush, never for an ordinary mid-stream poll. */
int bcm2711_rpivid_hevc_dpb_flush_output(
  struct bcm2711_rpivid_hevc_dpb_s *dpb, uint8_t *slot);
int bcm2711_rpivid_hevc_dpb_peek_output(
  const struct bcm2711_rpivid_hevc_dpb_s *dpb, bool flush, uint8_t *slot);

void bcm2711_rpivid_hevc_dpb_close(
  struct bcm2711_rpivid_hevc_dpb_s *dpb);
