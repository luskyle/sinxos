/****************************************************************************
 * drivers/wireless/bcmf_clm.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "bcmf_sdpcm.h"

struct bcmf_clm_result_s
{
  size_t acknowledged;
  unsigned int chunks;
  uint32_t status;
  unsigned int stage;
  bool complete;
};

/* Download an external CLM blob in acknowledged chunks, with begin/end
 * flags and downloader version 1, then require clmload_status == 0.
 * Does not set a country, start a scan, bring up a radio or send RF frames.
 * Any failure requires a fresh firmware session before retrying the blob.
 */
int bcmf_clm_load(struct bcmf_sdpcm_s *session, const uint8_t *blob,
                  size_t length, struct bcmf_clm_result_s *result);
