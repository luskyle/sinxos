/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2s_bus.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/i2s/bcm2835_i2s.h"
#include "drivers/pinctrl/bcm2711_pinctrl.h"
#include "raspi4b_i2s_resources.h"

struct raspi4b_i2s_io_s
{
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  uint64_t (*now_us)(void *context);
  void (*relax)(void *context);
  void *context;
};

struct raspi4b_i2s_platform_s
{
  /* Acquire exclusive/quiesced I2S controller and mapping ownership, enable
   * and own CPRMAN clock31, and retain the ability to provide an exact,
   * continuously stable bit clock until release. Acquire may partially
   * succeed; release follows every attempt and an uncertain release must
   * keep its guarantees. No one-shot clock sample or assigned-rate hint is a
   * lease. Callbacks are bounded, nonreentrant and return 0 or negative errno.
   */
  int (*acquire)(void *context,
                 const struct raspi4b_i2s_resources_s *resources);
  /* Program the exclusive PCM clock to requested_hz (BCLK) and return the
   * observed actual rate. Success requires actual_hz == requested_hz and
   * guarantees that exact continuous rate through the following core
   * apply/write/read/restore session. A later set_rate may change it only
   * while the core is restored/idle. Any error is treated as uncertain and
   * requires explicit recovery close; never treat a momentary read as a
   * guarantee.
   */
  int (*set_rate)(void *context, uint32_t requested_hz, uint32_t *actual_hz);
  int (*release)(void *context);
  void *context;
};

struct raspi4b_i2s_bus_config_s
{
  const void *fdt; /* Immutable through initialize; not retained. */
  unsigned int fdt_size;
  uintptr_t mmio_base;
  size_t mmio_size;
  struct raspi4b_i2s_io_s io; /* Bound to the concrete I2S mapping. */
  struct bcm2711_pinctrl_s *pinctrl; /* Unique shared GPIO/pin provider. */
  /* Indexed by RASPI4B_I2S_SIGNAL_* bit position (CLK, FS, DIN, DOUT). Only
   * bits present in resources.signal_mask and the original electrical
   * state are used. Output originals must have a known latch.
   */
  struct bcm2711_pin_config_s original[4];
  struct raspi4b_i2s_platform_s platform;
};

struct raspi4b_i2s_bus_s
{
  struct raspi4b_i2s_bus_s *identity;
  struct bcm2835_i2s_s core; /* Private: clients use only this lifecycle. */
  struct bcm2711_pin_lease_s pins;
  struct raspi4b_i2s_resources_s resources;
  struct raspi4b_i2s_io_s io;
  struct raspi4b_i2s_platform_s platform;
  uint32_t bit_clock_hz; /* Zero until exact rate is established. */
  int error;
  int cleanup_error;
  bool platform_started;
  bool ready;
  bool fault;
};

/* Resident zero-initialized bus; the BSP owner serializes calls. Initialization
 * order: pure DTB/mapping/original-pin checks -> exclusive platform controller
 * and PCM clock ownership -> read-only stopped core snapshot -> whole routed
 * pin claim and mux/pull apply -> publish. Pins are routed while the core is
 * stopped. No rate is programmed until apply; no OS audio node is registered.
 */
int raspi4b_i2s_bus_initialize(struct raspi4b_i2s_bus_s *bus,
                               const struct raspi4b_i2s_bus_config_s *config);
/* Read-only platform preparation: snapshot the original state of every
 * resource signal into original[0..3] (same CLK/FS/DIN/DOUT indexing).
 * No pin is claimed or written; the output is unchanged on any read error.
 */
int raspi4b_i2s_bus_snapshot_pins(struct bcm2711_pinctrl_s *pinctrl,
                                  const struct raspi4b_i2s_resources_s *resources,
                                  struct bcm2711_pin_config_s original[4]);
/* Validate direction against admitted pins, recheck the pin lease, require a
 * stopped/unprogrammed core, then establish the exact BCLK before programming
 * one direction. The clock and pins remain owned after apply until restore or
 * close. A rate/platform/pin/core failure latches FAULT and retains resources.
 */
int raspi4b_i2s_bus_apply(struct raspi4b_i2s_bus_s *bus,
                          const struct bcm2835_i2s_config_s *config);
/* Exact FIFO operations through the composed lifecycle. Each call rechecks
 * routed pins while the clock lease remains held; core errors latch FAULT.
 */
int raspi4b_i2s_bus_write(struct raspi4b_i2s_bus_s *bus,
                          const uint32_t *words, size_t count,
                          unsigned int timeout_us);
int raspi4b_i2s_bus_read(struct raspi4b_i2s_bus_s *bus, uint32_t *words,
                         size_t count, unsigned int timeout_us);
/* Stop the active direction, restore original controller registers and verify
 * them. Pins and the platform clock guarantee remain owned for another apply
 * or explicit close; the next apply may select a different exact BCLK.
 */
int raspi4b_i2s_bus_restore(struct raspi4b_i2s_bus_s *bus);

/* Stop/recover/restore controller, uninitialize it before restoring and
 * releasing pins, and finally release platform controller/clock ownership.
 * Uncertain state retains all necessary resources for recover_close.
 */
int raspi4b_i2s_bus_close(struct raspi4b_i2s_bus_s *bus);
/* Owner-only after repairing the cause and revalidating exclusive ownership.
 * Restores/releases only to close; never resumes a direction or replays data.
 */
int raspi4b_i2s_bus_recover_close(struct raspi4b_i2s_bus_s *bus);
