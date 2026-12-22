/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_prob.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#include "bcm2711_rpivid_command.h"

#define BCM2711_RPIVID_HEVC_PROB_VALUES        154u
#define BCM2711_RPIVID_HEVC_PROB_BYTES         156u
#define BCM2711_RPIVID_HEVC_PROB_WORDS         39u
#define BCM2711_RPIVID_HEVC_PROB_COMMANDS      40u
#define BCM2711_RPIVID_HEVC_PROB_BACKUP        UINT32_C(0x00014500)
#define BCM2711_RPIVID_HEVC_PROB_RELOAD        UINT32_C(0x00014014)

enum bcm2711_rpivid_hevc_slice_type_e
{
  BCM2711_RPIVID_HEVC_SLICE_B = 0u,
  BCM2711_RPIVID_HEVC_SLICE_P = 1u,
  BCM2711_RPIVID_HEVC_SLICE_I = 2u
};

struct bcm2711_rpivid_hevc_prob_request_s
{
  uint8_t slice_type;
  bool cabac_init_flag;
  uint8_t slice_qp;
};

struct bcm2711_rpivid_hevc_prob_snapshot_s
{
  uint8_t init_type;
  uint8_t probabilities[BCM2711_RPIVID_HEVC_PROB_BYTES];
  uint32_t words[BCM2711_RPIVID_HEVC_PROB_WORDS];
};

/* Compute the 154 CABAC context-init probabilities from ITU-T H.265
 * 9.3.2.2 Tables 9-4..9-42, pad to 156 bytes and pack 39 little-endian words.
 * Invalid slice types and QP values above 51 are rejected without publishing. */
int bcm2711_rpivid_hevc_probability_compute(
  const struct bcm2711_rpivid_hevc_prob_request_s *request,
  struct bcm2711_rpivid_hevc_prob_snapshot_s *snapshot);

/* Atomically append the 39 probability words followed by TRANSFER/PROB_BACKUP.
 * Snapshot output is published only after every command was accepted. */
int bcm2711_rpivid_hevc_probability_append(
  struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_hevc_prob_request_s *request,
  struct bcm2711_rpivid_hevc_prob_snapshot_s *snapshot);
