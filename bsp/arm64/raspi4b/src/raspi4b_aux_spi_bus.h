/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_aux_spi_bus.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/pinctrl/bcm2711_pinctrl.h"
#include "drivers/spi/bcm2711_aux_spi.h"
#include "raspi4b_aux_spi_resources.h"

struct raspi4b_aux_spi_io_s
{
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  uint64_t (*now_us)(void *context);
  void (*relax)(void *context);
  void *context;
};

struct raspi4b_aux_spi_platform_s
{
  /* Admit exclusive/quiesced AUX SPI1 ownership, verified wiring/firmware,
   * the MMIO mapping, and a continuously fixed parent clock (or an explicit
   * glitch-free upper bound through initialize_ceiling) for the whole session
   * and every retained failure/recovery. Acquire also owns and enables the
   * resource aux_enable_mask in AUX_ENABLES with atomic read-modify-write,
   * preserving mini UART/other SPI bits. No IRQ registration is required by
   * the polling core. Acquire may partially succeed: release follows every
   * attempt, and failed release MUST retain remaining guarantees.
   *
   * select_timing executes after the active-low GPIO CS output changed and
   * its level was verified. It must return zero only after satisfying this
   * peripheral's setup/hold/inactive timing and verifying external safety.
   * A failed call may leave the line changed. Callbacks are bounded,
   * nonreentrant and return zero or negative errno.
   */
  int (*acquire)(void *context,
                  const struct raspi4b_aux_spi_resources_s *resources,
                  uint32_t *parent_hz);
  int (*release)(void *context);
  int (*select_timing)(void *context, unsigned int chip_select,
                        bool asserted);
  void *context;
};

struct raspi4b_aux_spi_bus_config_s
{
  const void *fdt; /* Immutable through initialize; not retained. */
  unsigned int fdt_size;
  unsigned int bus; /* Pi 4B resource parser admits AUX SPI1 only. */
  uintptr_t mmio_base;
  size_t mmio_size;
  struct raspi4b_aux_spi_io_s io; /* Platform binds to this mapping. */
  struct bcm2711_pinctrl_s *pinctrl; /* Unique shared GPIO/pin provider. */
  /* Indexed by enum raspi4b_aux_spi_signal_e; exact original state. */
  struct bcm2711_pin_config_s original[RASPI4B_AUX_SPI_SIGNAL_COUNT];
  /* Indexed by logical CS. Every bit in cs_mask must have an exact original
   * config with known latch; all CS paths start physically inactive high.
   */
  struct bcm2711_pin_config_s original_cs[RASPI4B_AUX_SPI_MAX_CS];
  uint32_t cs_mask; /* Must explicitly match all resource cs-gpios entries. */
  struct raspi4b_aux_spi_platform_s platform;
  unsigned int poll_limit; /* 32..10000000, independent of time source. */
};

struct raspi4b_aux_spi_bus_s
{
  struct raspi4b_aux_spi_bus_s *identity;
  struct bcm2711_aux_spi_s core; /* Private to the bus lifecycle. */
  struct bcm2711_pin_lease_s pins;
  struct raspi4b_aux_spi_resources_s resources;
  struct raspi4b_aux_spi_io_s io;
  struct raspi4b_aux_spi_platform_s platform;
  uint32_t parent_hz;
  int error;
  int cleanup_error;
  bool platform_started;
  bool ready;
  bool fault;
  bool parent_is_ceiling;
};

/* Resident zero-initialized bus. BSP owner serializes initialization/close/
 * recover_close and all task-context transfers. Order: pure DTB/mapping/original
 * pin checks -> platform gate/clock/controller acquire -> read-only stopped
 * AUX core initialization -> whole pin lease -> signal ALT4 and inactive-high
 * output CS apply -> publish. No probe/CS edge occurs during initialization.
 *
 * The core receives active-low GPIO CS through the private pinctrl lease;
 * pinctrl output verifies each level before platform.select_timing. Bus
 * transfers enforce the DTB device mask, mode and maximum frequency before
 * the core validates/completes the request. No OS node is registered.
 */
int raspi4b_aux_spi_bus_initialize(struct raspi4b_aux_spi_bus_s *bus,
                               const struct raspi4b_aux_spi_bus_config_s *config);
int raspi4b_aux_spi_bus_initialize_ceiling(
                               struct raspi4b_aux_spi_bus_s *bus,
                               const struct raspi4b_aux_spi_bus_config_s *config);
int raspi4b_aux_spi_bus_transfer(
                               struct raspi4b_aux_spi_bus_s *bus,
                               const struct bcm2711_aux_spi_transfer_s *transfer,
                               unsigned int timeout_us,
                               struct bcm2711_aux_spi_result_s *result);

/* Stop/restore/detach the core before checking/restoring/releasing pins; release
 * the platform gate/clock/controller last. Uncertain state retains resources.
 */
int raspi4b_aux_spi_bus_close(struct raspi4b_aux_spi_bus_s *bus);
/* Owner-only after fixing cause/continued exclusive ownership. Recover a stopped
 * or faulted core only to close it; never replay/resume a transfer. A pinctrl
 * lease FAULT that prevents CS deassertion remains retained for explicit
 * external repair; it is never bypassed to release the platform early.
 */
int raspi4b_aux_spi_bus_recover_close(struct raspi4b_aux_spi_bus_s *bus);
