/****************************************************************************
 * drivers/wireless/bcmf_firmware.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "bcmf_sdio_bus.h"

#define BCMF_SDIO_CORE       0x18004000u
#define BCMF_SDIO_INTSTATUS  (BCMF_SDIO_CORE + 0x20u)
#define BCMF_SDIO_HOSTINTMASK (BCMF_SDIO_CORE + 0x24u)

/* SDIO-core status bits documented by the Linux/NuttX BCM43xx SDIO drivers. */
#define BCMF_SDIO_I_HMB_SW_MASK  0x000000f0u
#define BCMF_SDIO_I_RI           (1u << 16)
#define BCMF_SDIO_I_CHIPACTIVE   (1u << 29)
/* Linux v6.12 brcmfmac enables both the host-mailbox software events and the
 * chip-active transition on Function 2. Restricting the mask to mailbox bits
 * omits wake/state transitions that still need serialized worker service. */
#define BCMF_SDIO_DEFAULT_HOSTINTMASK \
  (BCMF_SDIO_I_HMB_SW_MASK | BCMF_SDIO_I_CHIPACTIVE)

struct bcmf_firmware_image_s
{
  const uint8_t *firmware;
  size_t firmware_size;
  const uint8_t *nvram;
  size_t nvram_size;
  const uint8_t *clm;
  size_t clm_size;
};

struct bcmf_firmware_ops_s
{
  int (*keepalive)(void *context);
  void *context;
};

struct bcmf_firmware_result_s
{
  unsigned int stage;
  size_t uploaded;
  size_t verified;
  uint32_t nvram_address;
  uint32_t token;
  uint32_t mailbox;
  uint8_t clock;
  uint8_t ready;
  bool loaded;
  bool running;
  bool function2_ready;
  bool protocol_ready;
};

/* The chip must already be exclusively owned, identified and prepared.
 * Images are external input; nvram is double-NUL-terminated and zero-padded
 * to a multiple of four bytes. Every uploaded chunk is read back. Failure
 * leaves the CR4 halted; caller must keep its reset guard and clean up.
 */

int bcmf_firmware_load(struct bcmf_sdio_bus_s *bus,
                       struct bcmf43455_chip_s *chip,
                       const struct bcmf_firmware_image_s *image,
                       const struct bcmf_firmware_ops_s *ops,
                       struct bcmf_firmware_result_s *result);

/* Starts the loaded CR4, requests HT and enables Function 2, negotiating
 * SDPCM version 4 via the device mailbox. Does not enable a function IRQ,
 * transmit a radio frame or apply CLM. Caller owns Function 2 teardown.
 */

int bcmf_firmware_start(struct bcmf_sdio_bus_s *bus,
                        struct bcmf43455_chip_s *chip,
                        const struct bcmf_firmware_image_s *image,
                        const struct bcmf_firmware_ops_s *ops,
                        struct bcmf_firmware_result_s *result);
