/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pwm_bus.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/pinctrl/bcm2711_pinctrl.h"
#include "drivers/pwm/bcm2711_pwm.h"
#include "raspi4b_pwm_resources.h"

struct raspi4b_pwm_io_s
{
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  void *context;
};

struct raspi4b_pwm_platform_s
{
  /* Acquire exclusive/quiesced PWM controller and mapping ownership, enable
   * and own CPRMAN PWM clock30, and guarantee a continuously fixed parent
   * clock (or an explicit glitch-free continuous upper bound through
   * initialize_ceiling) for the entire output session and every retained
   * failure/recovery. The output waveform's frequency/duty follow that actual
   * parent and must be verified for the peripheral. No assigned-clock DTB
   * hint, firmware maximum or one sample is this guarantee. Acquire may
   * partially succeed; release follows every attempt and failed release must
   * retain guarantees. Callbacks are bounded, nonreentrant, return 0 or
   * negative errno.
   */
  int (*acquire)(void *context,
                  const struct raspi4b_pwm_resources_s *resources,
                  uint32_t *parent_hz);
  int (*release)(void *context);
  void *context;
};

struct raspi4b_pwm_bus_config_s
{
  const void *fdt; /* Immutable through initialize; not retained. */
  unsigned int fdt_size;
  unsigned int instance;
  uintptr_t mmio_base;
  size_t mmio_size;
  struct raspi4b_pwm_io_s io; /* Bound to the concrete PWM mapping. */
  struct bcm2711_pinctrl_s *pinctrl; /* Unique shared GPIO/pin provider. */
  /* Indexed by hardware channel; only resources.channel_mask entries used.
   * Exact original mux/pull and known output latch where applicable.
   */
  struct bcm2711_pin_config_s original[RASPI4B_PWM_CHANNELS];
  struct raspi4b_pwm_platform_s platform;
};

struct raspi4b_pwm_bus_s
{
  struct raspi4b_pwm_bus_s *identity;
  struct bcm2711_pwm_s core; /* Private: clients use only this lifecycle. */
  struct bcm2711_pin_lease_s pins;
  struct raspi4b_pwm_resources_s resources;
  struct raspi4b_pwm_io_s io;
  struct raspi4b_pwm_platform_s platform;
  uint32_t parent_hz;
  int error;
  int cleanup_error;
  bool platform_started;
  bool ready;
  bool fault;
  bool parent_is_ceiling;
};

/* Resident zero-initialized bus; BSP owner serializes calls. Initialization
 * order: pure DTB/mapping/original-pin checks -> platform controller/clock
 * acquire -> read-only stopped PWM snapshot -> whole routed pin claim and
 * mux/pull apply -> publish. No PWM output edge occurs during initialization.
 * apply enforces the routed-channel mask before the core validates/verifies/
 * programs both channels. Pins remain routed while the session is open even
 * after apply disables both outputs; stop output with apply-disabled or
 * restore. No OS device/node is registered.
 */
int raspi4b_pwm_bus_initialize(struct raspi4b_pwm_bus_s *bus,
                               const struct raspi4b_pwm_bus_config_s *config);
int raspi4b_pwm_bus_initialize_ceiling(
                               struct raspi4b_pwm_bus_s *bus,
                               const struct raspi4b_pwm_bus_config_s *config);
int raspi4b_pwm_bus_apply(struct raspi4b_pwm_bus_s *bus,
                          const struct bcm2711_pwm_config_s *config);
/* Stop both output channels, restore original PWM registers and verify them.
 * Pins/parent guarantee remain owned for another apply or explicit close.
 */
int raspi4b_pwm_bus_restore(struct raspi4b_pwm_bus_s *bus);

/* Disable/restore/verify PWM, uninitialize it before pin restoration, then
 * check/restore/release pins, and finally release the clock/controller
 * platform. Uncertain state retains all necessary resources.
 */
int raspi4b_pwm_bus_close(struct raspi4b_pwm_bus_s *bus);
/* Owner-only after repairing cause and proving continued exclusive ownership.
 * Restore/recover only to close; never re-enables outputs or replays apply.
 */
int raspi4b_pwm_bus_recover_close(struct raspi4b_pwm_bus_s *bus);
