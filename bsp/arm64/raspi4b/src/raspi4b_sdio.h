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
};

int raspi4b_sdio_discover(const void *fdt, unsigned int fdt_size,
                          struct raspi4b_sdio_resources_s *resources);
int raspi4b_sdio_selftest(struct raspi4b_sdio_test_result_s *result);
