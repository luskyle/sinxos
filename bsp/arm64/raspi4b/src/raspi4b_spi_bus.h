/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_spi_bus.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/spi/bcm2711_spi_master.h"
#include "drivers/pinctrl/bcm2711_pinctrl.h"
#include "raspi4b_spi_resources.h"

struct raspi4b_spi_platform_s
{
  /* Admit exclusive/quiesced normal SPI ownership, verified wiring/firmware
   * ownership, the bound MMIO callbacks and a continuously fixed parent clock
   * through the entire session AND every retained failure/recovery. Neither
   * firmware limits nor momentary clock observations provide this guarantee.
   * acquire may partially succeed on failure: release follows EVERY attempt.
   * Failed release MUST keep the remaining controller/clock guarantees alive.
   * Bounded, nonreentrant callbacks return zero or negative errno.
   *
   * With the explicit bus initialize_ceiling entry ONLY, parent_hz instead
   * supplies a continuously guaranteed glitch-free upper bound, with verified
   * peripheral tolerance and timing over the actual range, as required by
   * bcm2711_spi_initialize_ceiling. No fixed-rate claim is made in that mode.
   */
  int (*acquire)(void *context,
                  const struct raspi4b_spi_resources_s *resources,
                  uint32_t *parent_hz);
  int (*release)(void *context);
  void *context;
};

struct raspi4b_spi_bus_config_s
{
  const void *fdt; /* Immutable through initialize; not retained. */
  unsigned int fdt_size;
  unsigned int bus;
  uintptr_t mmio_base;
  size_t mmio_size;
  struct bcm2711_spi_ops_s io; /* Platform binds these to that mapping. */
  struct bcm2711_pinctrl_s *pinctrl; /* Unique shared GPIO/pin provider. */
  /* Indexed by enum raspi4b_spi_signal_e. Only signal_mask entries are used.
   * Exact explicitly known originals, including hidden OUTPUT latch state.
   */
  struct bcm2711_pin_config_s original[RASPI4B_SPI_SIGNAL_COUNT];
  unsigned int device_mask; /* Must explicitly match enabled DTB children. */
  uint32_t device_id[2]; /* Exact OS IDs indexed by native CS, no defaults. */
  struct raspi4b_spi_platform_s platform;
  unsigned int poll_limit;
  unsigned int timeout_us;
  unsigned int mutex_timeout_ms;
};

struct raspi4b_spi_bus_s
{
  struct raspi4b_spi_bus_s *identity;
  struct bcm2711_spi_master_s master; /* Private: publish only bus APIs. */
  struct bcm2711_pin_lease_s pins;
  struct raspi4b_spi_resources_s resources;
  struct raspi4b_spi_platform_s platform;
  uint32_t parent_hz;
  int error;
  int cleanup_error;
  bool platform_started;
  bool ready;
  bool fault;
  bool parent_is_ceiling;
};

/* Resident, zero-initialized, noncopyable bus. Task context only. The BSP owner
 * serializes initialize/close/recover_close with ALL clients quiesced. Runtime
 * transfers serialize in the private master. Config/providers remain valid
 * through initialization; providers/mapping/leases remain resident until close
 * succeeds, including initialization failure if identity stays non-NULL.
 *
 * Pure DTB/mapping/ID/original-pin checks -> platform fixed-clock/controller
 * lease -> read-only stopped SPI snapshot and divider preflight -> complete pin
 * claim -> DTB mux/pull apply -> publish. No transaction or probing on init.
 * Unspecified DTB pulls preserve explicitly known original values. A writable
 * provider is required for changes; the default board read-only one stays so.
 * Does not enable DTB nodes, register devices or supply a platform provider.
 */
int raspi4b_spi_bus_initialize(struct raspi4b_spi_bus_s *bus,
                               const struct raspi4b_spi_bus_config_s *config);
/* Explicit alternative; platform.acquire returns the continuous upper bound,
 * not a sample or advertised maximum. All pin/controller/failure ownership
 * requirements and the core ceiling timing contract still apply.
 */
int raspi4b_spi_bus_initialize_ceiling(struct raspi4b_spi_bus_s *bus,
                               const struct raspi4b_spi_bus_config_s *config);
int raspi4b_spi_bus_transfer(struct raspi4b_spi_bus_s *bus,
                             const struct spi_sequence_s *sequence);

/* Stop/detach master first; verify/restore/release pins second; release the
 * platform last. Unknown controller stop, mutex or pins keep needed resources.
 * A failed ordinary close stops publication and cannot be bypassed by init.
 */
int raspi4b_spi_bus_close(struct raspi4b_spi_bus_s *bus);
/* Owner-only after verifying continued exclusive ownership and fixing cause.
 * Explicitly restore a retained core, detach it, then restore/release pins and
 * release the platform. This closes, never replays or resumes the session.
 * Mutex uncertainty requires external OS recovery, not retrying its unlock.
 */
int raspi4b_spi_bus_recover_close(struct raspi4b_spi_bus_s *bus);
