/****************************************************************************
 * drivers/media/bcm2711_rpivid_phase2.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcm2711_rpivid_hevc_job.h"
#include "bcm2711_rpivid_irq.h"
#include "bcm2711_rpivid_phase1.h"

#define BCM2711_RPIVID_PHASE2_WRITES 80u
#define BCM2711_RPIVID_PHASE2_REFERENCES 16u

struct bcm2711_rpivid_phase2_ops_s
{
  int (*write32)(void *context, uintptr_t address, uint32_t value);
};

struct bcm2711_rpivid_phase2_output_s
{
  uint64_t address;
  size_t size;
  uint32_t column_bytes;
};

struct bcm2711_rpivid_phase2_aux_s
{
  uint64_t address;
  size_t size;
};

struct bcm2711_rpivid_phase2_reference_s
{
  uint64_t address;
  size_t size;
  uint64_t aux_address;
  size_t aux_size;
};

struct bcm2711_rpivid_phase2_references_s
{
  int32_t current_poc;
  uint16_t valid_mask;
  uint8_t collocated_index;
  struct bcm2711_rpivid_phase2_reference_s
    reference[BCM2711_RPIVID_PHASE2_REFERENCES];
};

struct bcm2711_rpivid_phase2_entry_s
{
  uint32_t offset;
  uint32_t value;
};

struct bcm2711_rpivid_phase2_plan_s
{
  struct bcm2711_rpivid_phase2_entry_s writes[BCM2711_RPIVID_PHASE2_WRITES];
  uint32_t count;
  uint32_t num_rows;
  uint32_t config2;
  uint32_t frame_stride_encoded;
  uint32_t colmv_stride_encoded;
};

struct bcm2711_rpivid_phase2_s
{
  struct bcm2711_rpivid_phase2_s *identity;
  const struct bcm2711_rpivid_phase2_ops_s *ops;
  const struct bcm2711_rpivid_irq_s *irq;
  void *context;
  uintptr_t hevc_base;
  uint32_t active2_base;
  int last_error;
  bool ready;
  bool busy;
  bool completed;
  bool fault;
};

int bcm2711_rpivid_phase2_prepare(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const struct bcm2711_rpivid_phase1_plan_s *phase1,
  const struct bcm2711_rpivid_phase2_output_s *output,
  const struct bcm2711_rpivid_phase2_aux_s *aux,
  struct bcm2711_rpivid_phase2_plan_s *plan);

/* Prepare the same 80-write phase-2 sequence for a DPB-backed IDR/TRAIL
 * picture. Valid reference slots contribute Y/C base addresses to REFBASE;
 * unused register slots retain the safe current-output alias. CURRPOC uses the
 * full signed POC, and temporal MVP requires a valid collocated auxiliary
 * surface in addition to the current output's auxiliary write surface. */
int bcm2711_rpivid_phase2_prepare_references(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const struct bcm2711_rpivid_phase1_plan_s *phase1,
  const struct bcm2711_rpivid_phase2_output_s *output,
  const struct bcm2711_rpivid_phase2_aux_s *aux,
  const struct bcm2711_rpivid_phase2_references_s *references,
  struct bcm2711_rpivid_phase2_plan_s *plan);

int bcm2711_rpivid_phase2_initialize(
  struct bcm2711_rpivid_phase2_s *session,
  const struct bcm2711_rpivid_phase2_ops_s *ops, void *context,
  uintptr_t hevc_base);

int bcm2711_rpivid_phase2_start(
  struct bcm2711_rpivid_phase2_s *session,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const struct bcm2711_rpivid_phase1_plan_s *phase1,
  const struct bcm2711_rpivid_phase2_output_s *output,
  const struct bcm2711_rpivid_phase2_aux_s *aux,
  const struct bcm2711_rpivid_irq_s *irq);
int bcm2711_rpivid_phase2_start_references(
  struct bcm2711_rpivid_phase2_s *session,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const struct bcm2711_rpivid_phase1_plan_s *phase1,
  const struct bcm2711_rpivid_phase2_output_s *output,
  const struct bcm2711_rpivid_phase2_aux_s *aux,
  const struct bcm2711_rpivid_phase2_references_s *references,
  const struct bcm2711_rpivid_irq_s *irq);
int bcm2711_rpivid_phase2_poll(struct bcm2711_rpivid_phase2_s *session);
int bcm2711_rpivid_phase2_timeout(struct bcm2711_rpivid_phase2_s *session);
int bcm2711_rpivid_phase2_finish(struct bcm2711_rpivid_phase2_s *session);
int bcm2711_rpivid_phase2_close(struct bcm2711_rpivid_phase2_s *session);
int bcm2711_rpivid_phase2_recover_close(
  struct bcm2711_rpivid_phase2_s *session);
