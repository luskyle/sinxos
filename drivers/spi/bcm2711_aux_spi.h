/****************************************************************************
 * drivers/spi/bcm2711_aux_spi.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2711_AUX_SPI_SIZE 0x40u

struct bcm2711_aux_spi_ops_s
{
  /* Bounded, nonreentrant callbacks. Failed writes/selects may have acted.
   * select returns zero only after verifying the physical state and meeting
   * this peripheral's setup/hold/inactive timing. All CS lines start inactive.
   * No AUX native CS pin may be routed to a peripheral: see README erratum.
   */
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  uint64_t (*now_us)(void *context);
  void (*relax)(void *context);
  int (*select)(void *context, unsigned int chip_select, bool asserted);
  void *context;
};

struct bcm2711_aux_spi_config_s
{
  struct bcm2711_aux_spi_ops_s ops;
  uint32_t parent_hz;
  uint32_t chip_select_mask; /* Explicit external CS indices 0..31. */
  unsigned int poll_limit; /* 32..10000000, independent of the time source. */
  bool parent_is_ceiling;
};

struct bcm2711_aux_spi_transfer_s
{
  const uint8_t *tx; /* NULL sends ff; exact tx==rx allowed. */
  uint8_t *rx; /* NULL discards but still drains every RX packet. */
  size_t length; /* 1..65535 bytes, one external CS interval. */
  uint32_t frequency;
  unsigned int chip_select;
  unsigned int mode; /* 0 or 2; CPHA=1 is not implemented. */
  unsigned int dout_hold_cycles; /* Extra hold: 0,1,4 or7 parent cycles. */
};

struct bcm2711_aux_spi_result_s
{
  size_t tx_bytes; /* Acknowledged FIFO writes, not physical receipt. */
  size_t rx_bytes; /* Complete FIFO packets, <=3 bytes each, published. */
  uint32_t actual_frequency; /* Fixed-parent calculation, or0 for ceiling. */
  uint32_t frequency_ceiling; /* Rounded UP, planned bound, not a measure. */
  uint32_t status;
  int error;
  int cleanup_error;
  bool restored;
  bool frequency_is_ceiling;
};

struct bcm2711_aux_spi_s
{
  struct bcm2711_aux_spi_s *identity;
  struct bcm2711_aux_spi_ops_s ops;
  uint32_t original[2];
  uint32_t parent_hz;
  uint32_t chip_select_mask;
  uint32_t running_control;
  unsigned int poll_limit;
  unsigned int selected;
  bool active;
  bool fault;
  bool cs_pending; /* Includes a failed select whose effect is uncertain. */
  bool parent_is_ceiling;
};

/* Resident, zero-initialized, noncopyable object; owner serializes all calls.
 * BSP validates enabled AUX SPI1/2, mapping, exclusive/quiesced ownership,
 * shared AUX gate already enabled, GPIO CS/wiring/pins, all native CS unrouted,
 * and parent-clock guarantees through ALL failures/recovery. The shared AUX
 * ENABLES/IRQ/miniUART/other SPI registers are never accessed here.
 *
 * Fixed mode needs continuously fixed parent_hz. Explicit ceiling=true needs
 * 0<glitch-free parent<=parent_hz, no short pulses, and peripheral tolerance of
 * variable SCLK/gaps and timing across the actual range. A sample/firmware max
 * is not a continuous guarantee. No minimum-throughput promise; deadlines do
 * not extend when the parent slows. No clock/pin lease or gate write supplied.
 * Initialization only reads disabled, idle, empty SPI with IRQs off; it does
 * not select/probe a device or register an OS bus/node. Unknown state rejected.
 */
int bcm2711_aux_spi_initialize(struct bcm2711_aux_spi_s *controller,
                               const struct bcm2711_aux_spi_config_s *config);
int bcm2711_aux_spi_uninitialize(struct bcm2711_aux_spi_s *controller);

/* MSB-first bytes, full duplex/dummy/discard/in-place, <=24-bit FIFO packets.
 * GPIO CS stays asserted across packets; SCLK gaps are possible. Preflight
 * rejects partial data overlap, pointer overflow and controller/result aliases.
 * Caller's descriptors/buffers stay valid and immutable except received bytes.
 * timeout_us=1..1000000, one absolute deadline including CS assertion/setup.
 * Separate 10ms cleanup budget: disable/read back, hold FIFO reset and prove
 * idle, then deselect, then restore original configuration. Unknown stop or
 * CS retains fault/resources; no automatic replay or retry. Failed writes may
 * have queued extra bytes not included in tx_bytes. RX publishes only complete
 * packets read before deadline, including an error prefix. Planned rate fields
 * do not prove actual clocks, peripheral state or electrical recovery.
 */
int bcm2711_aux_spi_transfer(struct bcm2711_aux_spi_s *controller,
                             const struct bcm2711_aux_spi_transfer_s *transfer,
                             unsigned int timeout_us,
                             struct bcm2711_aux_spi_result_s *result);
/* Owner-only after repairing cause and revalidating continued ownership.
 * Stop/deassert/restore only, never replay a request or resume a client.
 */
int bcm2711_aux_spi_recover(struct bcm2711_aux_spi_s *controller);
