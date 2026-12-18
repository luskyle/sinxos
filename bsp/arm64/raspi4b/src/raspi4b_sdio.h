/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_sdio.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

struct raspi4b_sdio_resources_s
{
  unsigned long long address;
  unsigned long long size;
  unsigned int irq;
  unsigned int irq_flags;
  unsigned int clock_id;
  unsigned int dma_channel;
};

struct raspi4b_sdio_test_result_s
{
  uint32_t clock_ctl_before;
  uint32_t clock_div_before;
  uint32_t clock_rate_after;
  uint32_t version;
  uint32_t capabilities;
  uint32_t ocr;
  uint32_t rca;
  uint32_t cis_pointer;
  uint32_t last_status;
  uint32_t last_response;
  unsigned int stage;
  uint8_t cccr[8];
  uint8_t cis[4];
  uint8_t fbr[4];
  unsigned int function_count;
  bool clock_was_enabled;
  bool clock_enabled;
  bool wl_before;
  bool wl_during;
  bool wl_restored;
  bool cmd53_attempted;
  bool cmd53_verified;
  bool function1_was_enabled;
  unsigned int cmd53_stage;
  unsigned int cmd53_data_stage;
  uint32_t cmd53_host_status;
  uint32_t cmd53_host_response;
  uint8_t cmd53_flags;
  uint8_t chipclock_before;
  uint8_t chipclock_after;
  uint32_t cmd53_value;
  uint8_t cmd53_fixed_value;
  bool cmd53_block_verified;
  bool cmd53_write_rejected;
  bool cmd53_recovery_verified;
  bool cmd53_wide_verified;
  bool bus_width_restored;
  unsigned int irq_count;
  unsigned int irq_waits;
  unsigned int irq_reads;
  bool irq_detached;
  unsigned int shared_sd_reads;
  bool shared_sd_after;
};

int raspi4b_sdio_discover(const void *fdt, unsigned int fdt_size,
                          struct raspi4b_sdio_resources_s *resources);
int raspi4b_sdio_selftest(struct raspi4b_sdio_test_result_s *result);
int raspi4b_sdio_cmd53_selftest(struct raspi4b_sdio_test_result_s *result);
int raspi4b_sdio_data_selftest(struct raspi4b_sdio_test_result_s *result);
int raspi4b_sdio_irq_selftest(struct raspi4b_sdio_test_result_s *result);
