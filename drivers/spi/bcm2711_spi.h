/****************************************************************************
 * drivers/spi/bcm2711_spi.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2711_SPI_SIZE 0x18u

struct bcm2711_spi_ops_s
{
  /* Bounded, nonreentrant callbacks; failed writes may have taken effect.
   * The caller serializes ALL operations and retains an exclusive controller,
   * mapped registers, pins and fixed parent clock, including while FAULT.
   */
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  uint64_t (*now_us)(void *context);
  void (*relax)(void *context);
  void *context;
};

struct bcm2711_spi_transfer_s
{
  const uint8_t *tx; /* NULL sends 0xff. */
  uint8_t *rx;       /* NULL discards input, but still drains RX FIFO. */
  size_t length;    /* 1..65535 bytes, one continuous chip-select interval. */
  uint32_t frequency;
  unsigned int mode; /* 0..3, MSB first, eight-bit words. */
  unsigned int chip_select; /* Native active-low CS0 or CS1. */
};

struct bcm2711_spi_result_s
{
  size_t tx_bytes; /* Accepted by FIFO, not proof of peripheral receipt. */
  size_t rx_bytes; /* Complete FIFO bytes published, including on error. */
  uint32_t actual_frequency; /* Fixed-parent calculation, rounded down. */
  uint32_t frequency_ceiling; /* Rounded up; not a measured frequency. */
  uint32_t status; /* Last transfer CS, before cleanup. */
  int error;
  int cleanup_error;
  bool restored;
};

struct bcm2711_spi_s
{
  struct bcm2711_spi_s *identity;
  struct bcm2711_spi_ops_s ops;
  uint32_t original[5]; /* CS writable bits, CLK, DLEN, LTOH, DC. */
  uint32_t parent_hz;
  unsigned int poll_limit;
  bool active;
  bool fault;
};

/* Zero-initialize a resident, noncopyable object. The board must validate an
 * enabled normal SPI0/3/4/5/6 (not AUX/SLAVE), exclusive quiescent ownership,
 * >=0x18 mapping, wiring and pin lease, and a continuously fixed parent clock.
 * A momentary clock observation or firmware max-rate query is not a lease.
 * Initialization only reads: accept inactive, active-low normal SPI, no DMA,
 * IRQ, bidirectional/LoSSI or queued RX. Other owners' state is never cleared.
 * This does not register a bus/node, enable DTB nodes or configure pins/clocks.
 */
int bcm2711_spi_initialize(struct bcm2711_spi_s *controller,
                           const struct bcm2711_spi_ops_s *ops,
                           uint32_t parent_hz, unsigned int poll_limit);
int bcm2711_spi_uninitialize(struct bcm2711_spi_s *controller);

/* One bounded transaction, no automatic retry. Exact in-place tx==rx works;
 * partially overlapping buffers and pointer-range overflow are rejected.
 * timeout_us=1..1000000; a separate poll budget bounds a frozen time source.
 * Error may follow actual clocks/bytes/CS edges. Successful register restore
 * does not roll back peripheral state or prove electrical recovery.
 * result must not overlap controller, ops or either data buffer.
 */
int bcm2711_spi_transfer(struct bcm2711_spi_s *controller,
                         const struct bcm2711_spi_transfer_s *transfer,
                         unsigned int timeout_us,
                         struct bcm2711_spi_result_s *result);

/* Only after the board confirms exclusive clock/pin/controller ownership and
 * repairs the fault cause. Stop/clear/restore only; never replay a transfer.
 * An uncertain restore retains FAULT and all board resources.
 */
int bcm2711_spi_recover(struct bcm2711_spi_s *controller);
