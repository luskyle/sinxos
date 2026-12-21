/****************************************************************************
 * drivers/pwm/bcm2711_pwm.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2711_PWM_SIZE 0x28u
#define BCM2711_PWM_CHANNELS 2u

struct bcm2711_pwm_ops_s
{
  /* Bounded, nonreentrant MMIO callbacks. Barrier orders even a failed write
   * that may have landed before later verification/restore. The board owns
   * exclusive mapping, reset/clock, pins and continuous parent-rate contract.
   */
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  void *context;
};

struct bcm2711_pwm_channel_s
{
  uint32_t range; /* PWM period in parent-clock cycles, 2..UINT32_MAX. */
  uint32_t duty; /* High-cycle count within range, 0..range. */
  bool enabled;
  bool inverted; /* Hardware POLA: invert final output polarity. */
  bool idle_high; /* Hardware SBIT, used when disabled/silent. */
};

struct bcm2711_pwm_config_s
{
  struct bcm2711_pwm_channel_s channel[BCM2711_PWM_CHANNELS];
};

struct bcm2711_pwm_s
{
  struct bcm2711_pwm_s *identity;
  struct bcm2711_pwm_ops_s ops;
  uint32_t parent_hz;
  uint32_t original_control;
  uint32_t original_dmac;
  uint32_t original_range[BCM2711_PWM_CHANNELS];
  uint32_t original_data[BCM2711_PWM_CHANNELS];
  uint32_t current_control;
  uint32_t current_range[BCM2711_PWM_CHANNELS];
  uint32_t current_data[BCM2711_PWM_CHANNELS];
  bool active;
  bool fault;
  bool parent_is_ceiling;
};

/* Resident, zero-initialized, noncopyable controller. Owner serializes all
 * calls. Initialization is read-only and accepts only both channels disabled,
 * direct-data state machines stopped, DMA disabled, FIFO empty/full=false, no
 * error/gap flags, reserved bits zero, and range values representable (>=2).
 * Original control/DMAC/range/data are preserved for explicit restore.
 *
 * Fixed mode requires a continuously fixed parent_hz. initialize_ceiling
 * interprets parent_hz as an explicit glitch-free upper bound throughout the
 * output session, failure and recovery; the peripheral/setup must tolerate
 * variable output frequency/duty timing. Neither firmware advertised maxima
 * nor a single observation is a clock lease. Core issues no MMIO or pins in
 * these APIs, does not enable clocks or register a PWM/OS device.
 */
int bcm2711_pwm_initialize(struct bcm2711_pwm_s *controller,
                           const struct bcm2711_pwm_ops_s *ops,
                           uint32_t parent_hz);
int bcm2711_pwm_initialize_ceiling(struct bcm2711_pwm_s *controller,
                                   const struct bcm2711_pwm_ops_s *ops,
                                   uint32_t parent_ceiling_hz);

/* Program both direct-data channels as one bounded operation. Range is
 * 2..UINT32_MAX and duty 0..range. Serialiser, FIFO/DMA, repeat-last and M/S
 * modes are not exposed. Preflight validates the whole request and verifies
 * the complete last-programmed/initial snapshot before any write. Existing
 * active channels are disabled and verified before range/data changes; the
 * final polarity/idle/enable word is written and verified last. STA error/gap
 * flags must remain clear. Any failure attempts one restored idle original
 * snapshot. A failed restore retains FAULT and resources; the caller may only
 * repair the cause then call recover, never replay a partial update.
 */
int bcm2711_pwm_apply(struct bcm2711_pwm_s *controller,
                      const struct bcm2711_pwm_config_s *config);
/* Stop both channels, restore original DMAC/range/data/control and verify the
 * complete quiescent snapshot. This is the explicit recovery/idle operation
 * after a successful apply as well as after FAULT has been repaired.
 */
int bcm2711_pwm_restore(struct bcm2711_pwm_s *controller);
/* Owner-only after fixing cause and revalidating continued ownership. Restore
 * and verify originals only; never resume a channel or replay apply.
 */
int bcm2711_pwm_recover(struct bcm2711_pwm_s *controller);
/* Read-only identity/state check; requires no active call, no FAULT and the
 * hardware still matching the original quiescent snapshot. Clears the object
 * on success and otherwise retains identity/fault information.
 */
int bcm2711_pwm_uninitialize(struct bcm2711_pwm_s *controller);
