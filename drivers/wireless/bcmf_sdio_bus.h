/****************************************************************************
 * drivers/wireless/bcmf_sdio_bus.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/mmc/sdhci_sdio.h"

/* The caller owns Function 1, enables its ALP clock and serializes all host
 * access. No firmware, Function 2 or function interrupt is enabled here.
 * Zero-initialize the bus before its first begin. begin/end save and restore
 * the three CMD52 backplane selectors and read the current FBR block size.
 * Keep that FBR unchanged until end. A failed
 * transfer invalidates the cache; bytes_done reports only completed chunks.
 */

struct bcmf_sdio_bus_s
{
  struct sdhci_sdio_host_s *host;
  uint32_t window;
  uint8_t saved_window[3];
  uint8_t last_flags;
  size_t bytes_done;
  unsigned int block_size;
  bool active;
  bool window_valid;
};

struct bcmf43455_chip_s
{
  uint32_t id;
  uint32_t ram_base;
  uint32_t ram_size;
  uint32_t ioctl_before;
  uint32_t reset_before;
  bool identified;
  bool touched;
  bool passive;
};

int bcmf_sdio_bus_begin(struct bcmf_sdio_bus_s *bus,
                        struct sdhci_sdio_host_s *host);
int bcmf_sdio_bus_end(struct bcmf_sdio_bus_s *bus);
int bcmf_sdio_read_memory(struct bcmf_sdio_bus_s *bus, uint32_t address,
                          void *buffer, size_t length);
int bcmf_sdio_write_memory(struct bcmf_sdio_bus_s *bus, uint32_t address,
                           const void *buffer, size_t length);
int bcmf_sdio_read32(struct bcmf_sdio_bus_s *bus, uint32_t address,
                     uint32_t *value);
int bcmf_sdio_write32(struct bcmf_sdio_bus_s *bus, uint32_t address,
                      uint32_t value);

/* Only BCM4345 revision 6 (the BCM43455 in Pi 4B) is accepted. Probe is
 * read-only. prepare halts/resets the CR4 and validates TCM bank geometry;
 * this destroys a running firmware session and requires exclusive chip
 * ownership, with no Wi-Fi/BT clients. It deliberately leaves the CR4 halted.
 * On any prepare failure after touched is set, keep the reset guard and
 * reset/power-cycle the chip before handing it to another owner.
 */

int bcmf43455_probe(struct bcmf_sdio_bus_s *bus,
                    struct bcmf43455_chip_s *chip);
int bcmf43455_prepare(struct bcmf_sdio_bus_s *bus,
                      struct bcmf43455_chip_s *chip);
int bcmf43455_hold_reset(struct bcmf_sdio_bus_s *bus,
                         struct bcmf43455_chip_s *chip);
/* Restore only a core that was originally halted or in reset. */
int bcmf43455_restore(struct bcmf_sdio_bus_s *bus,
                      struct bcmf43455_chip_s *chip);
/* Activate a prepared core after verified image/NVRAM upload. reset_vector
 * contains the first four firmware bytes, not an assumed ARM entry address.
 * Any failure requires a guarded core reset by the caller.
 */
int bcmf43455_start(struct bcmf_sdio_bus_s *bus,
                    struct bcmf43455_chip_s *chip,
                    const uint8_t reset_vector[4]);
