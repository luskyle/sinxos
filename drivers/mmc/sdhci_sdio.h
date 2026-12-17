/****************************************************************************
 * drivers/mmc/sdhci_sdio.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

struct sdhci_sdio_ops_s
{
  uint32_t (*read)(void *context, unsigned int offset);
  void (*write)(void *context, unsigned int offset, uint32_t value);
  void (*delay_us)(void *context, unsigned int microseconds);
  void *context;
};

struct sdhci_sdio_config_s
{
  uint32_t capabilities;
  uint32_t base_clock_hz;
};

struct sdhci_sdio_host_s
{
  struct sdhci_sdio_ops_s ops;
  uint32_t version;
  uint32_t capabilities;
  uint32_t base_clock_hz;
  uint32_t last_status;
  uint32_t last_response;
};

struct sdhci_sdio_info_s
{
  uint32_t ocr;
  uint32_t rca;
  unsigned int function_count;
  uint8_t cccr[16];
  uint32_t cis_pointer;
  uint8_t cis[8];
  uint8_t fbr[8];
  unsigned int stage;
};

int sdhci_sdio_initialize(struct sdhci_sdio_host_s *host,
                          const struct sdhci_sdio_ops_s *ops,
                          const struct sdhci_sdio_config_s *config,
                          struct sdhci_sdio_info_s *info);
int sdhci_sdio_read_byte(struct sdhci_sdio_host_s *host,
                         unsigned int function, uint32_t address,
                         uint8_t *value, uint8_t *flags);
int sdhci_sdio_write_byte(struct sdhci_sdio_host_s *host,
                          unsigned int function, uint32_t address,
                          uint8_t value, uint8_t *flags);
