/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_sd.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdint.h"

struct raspi4b_sd_test_result_s
{
  uint64_t sectors;
  uint32_t first_crc;
  uint32_t second_crc;
  uint32_t last_crc;
};

int raspi4b_sd_register(void);
int raspi4b_sd_register_data_partition(void);
int raspi4b_sd_partition_selftest(void);
const char *raspi4b_sd_stage(void);
int raspi4b_sd_fat_status(void);
int raspi4b_sd_selftest(struct raspi4b_sd_test_result_s *result);
int raspi4b_sd_write_selftest(uint64_t *sectors);
