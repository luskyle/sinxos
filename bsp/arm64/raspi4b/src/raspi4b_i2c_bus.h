/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2c_bus.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/i2c/bcm2711_bsc_master.h"
#include "drivers/pinctrl/bcm2711_pinctrl.h"
#include "raspi4b_i2c_resources.h"

struct raspi4b_i2c_clock_range_s
{
  uint32_t minimum_hz;
  uint32_t maximum_hz;
};

struct raspi4b_i2c_platform_s
{
  /* The platform admits exclusive/quiesced controller ownership, verified
   * wiring/firmware ownership and a continuous 0 < minimum <= parent <= maximum
   * clock guarantee, including electrical/DEL timing over that clock range.
   * A snapshot of advertised limits is NOT this guarantee.
   * acquire may partially succeed on error: release is called after every
   * attempted acquire, including failures. Failed release MUST retain the
   * ownership/clock guarantee; returning an error cannot revoke a live lease.
   * Callbacks return zero or negative errno, are bounded, and are serialized
   * by the registering BSP owner.
   */
  int (*acquire)(void *context,
                  const struct raspi4b_i2c_resources_s *resources,
                  struct raspi4b_i2c_clock_range_s *range);
  int (*release)(void *context);
  void *context;
};

struct raspi4b_i2c_bus_config_s
{
  const void *fdt; /* Immutable throughout initialize; not retained. */
  unsigned int fdt_size;
  unsigned int bus;
  uintptr_t mmio_base;
  size_t mmio_size;
  struct bcm2711_bsc_ops_s io; /* Bound to the mapping above by the platform. */
  struct bcm2711_pinctrl_s *pinctrl; /* Unique shared GPIO/pinctrl provider. */
  struct bcm2711_pin_config_s original[2]; /* Exact, explicitly known state. */
  struct raspi4b_i2c_platform_s platform;
  unsigned int poll_limit;
  unsigned int timeout_us;
  unsigned int mutex_timeout_ms;
};

struct raspi4b_i2c_bus_s
{
  struct i2c_master_s device; /* Only this facade is published to clients. */
  struct raspi4b_i2c_bus_s *identity;
  struct bcm2711_bsc_master_s master; /* Private: never publish separately. */
  struct bcm2711_pin_lease_s pins;
  struct raspi4b_i2c_resources_s resources;
  struct raspi4b_i2c_platform_s platform;
  struct raspi4b_i2c_clock_range_s range;
  int error;
  int cleanup_error;
  bool platform_started;
  bool ready;
  bool fault;
};

/* Zero-initialize a resident, noncopyable object. The registering BSP owner
 * serializes initialization/close/recovery with ALL clients quiesced. This
 * builds a master facade; it neither registers /dev/i2c* nor enables DTB nodes.
 * The platform and the shared pinctrl provider stay resident until close
 * succeeds, including initialization failure if identity remains non-NULL.
 *
 * Order: pure validation -> platform lease -> read-only stopped BSC snapshot
 * -> whole pin-group claim -> DTB mux/pull apply -> publish. Pin writes require
 * an explicitly writable provider; the default Pi read-only provider still
 * rejects them. No clock changes, GPIO bus-clear or external transfer on init.
 * Clients may request at most the DTB bus frequency. I2C_SHUTDOWN is rejected:
 * the BSP must close the entire resource group after quiescing its clients.
 */
int raspi4b_i2c_bus_initialize(struct raspi4b_i2c_bus_s *bus,
                               const struct raspi4b_i2c_bus_config_s *config);
int raspi4b_i2c_bus_close(struct raspi4b_i2c_bus_s *bus);
/* Only after confirming exclusive controller/pin/clock ownership and fixing
 * the fault cause. Recover stopped BSC first, then restore/release pins, then
 * release the platform lease. This closes the session; it never retries a bus
 * transfer or resumes clients. Mutex unlock faults require external OS reset.
 */
int raspi4b_i2c_bus_recover_close(struct raspi4b_i2c_bus_s *bus);
