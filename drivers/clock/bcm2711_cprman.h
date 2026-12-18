/****************************************************************************
 * drivers/clock/bcm2711_cprman.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2711_CPRMAN_MIN_SIZE 0x2000u

enum bcm2711_cprman_clock_e
{
  BCM2711_CPRMAN_CLOCK_TIMER = 17,
  BCM2711_CPRMAN_CLOCK_UART = 19,
  BCM2711_CPRMAN_CLOCK_VPU = 20,
  BCM2711_CPRMAN_CLOCK_V3D = 21,
  BCM2711_CPRMAN_CLOCK_ISP = 22,
  BCM2711_CPRMAN_CLOCK_H264 = 23,
  BCM2711_CPRMAN_CLOCK_VEC = 24,
  BCM2711_CPRMAN_CLOCK_HSM = 25,
  BCM2711_CPRMAN_CLOCK_SDRAM = 26,
  BCM2711_CPRMAN_CLOCK_TSENS = 27,
  BCM2711_CPRMAN_CLOCK_EMMC = 28,
  BCM2711_CPRMAN_CLOCK_PWM = 30,
  BCM2711_CPRMAN_CLOCK_GP0 = 38,
  BCM2711_CPRMAN_CLOCK_GP1 = 39,
  BCM2711_CPRMAN_CLOCK_GP2 = 40,
  BCM2711_CPRMAN_CLOCK_SMI = 42,
  BCM2711_CPRMAN_CLOCK_DPI = 44,
  BCM2711_CPRMAN_CLOCK_CAM0 = 45,
  BCM2711_CPRMAN_CLOCK_CAM1 = 46,
  BCM2711_CPRMAN_CLOCK_EMMC2 = 51
};

struct bcm2711_cprman_gate_ops_s
{
  /* Serialized, bounded, nonreentrant callbacks returning zero or negative
   * errno. The write value includes
   * the CPRMAN password. A failed write may have taken effect.
   * relax waits one microsecond on hardware; polling is also count-bounded.
   * These callbacks cover gate CTL/DIV accesses, not PLL rate observation.
   */
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  void (*relax)(void *context);
  void *context;
};

struct bcm2711_cprman_s
{
  volatile uint32_t *base;
  size_t size;
  uint32_t oscillator_hz;
  struct bcm2711_cprman_s *identity;
  struct bcm2711_cprman_gate_ops_s gate_ops;
  unsigned int fault_clock;
  uint32_t saved_ctl;
  uint32_t saved_div;
  bool fault;
};

struct bcm2711_cprman_clock_info_s
{
  bool enabled; /* VPU is ungated; source/rate may still be invalid. */
  unsigned int source;
  uint32_t parent_hz;
  uint32_t ctl;
  uint32_t div;
  uint64_t rate_hz;
};

/* Zero-initialize a resident object; never copy it. All registration,
 * observation, enabling and recovery are serialized by the board. The
 * board owns the unique mapping, peripheral gate and a quiesced consumer.
 * Initialization cannot discard a pending failed transaction.
 */
int bcm2711_cprman_initialize(struct bcm2711_cprman_s *cprman,
                              volatile uint32_t *base, size_t size,
                              uint32_t oscillator_hz);
int bcm2711_cprman_get_clock(const struct bcm2711_cprman_s *cprman,
                             unsigned int clock_id,
                             struct bcm2711_cprman_clock_info_s *info);
/* Optional platform gate I/O, install only while no transaction is faulted.
 * PLL/source observation still uses the validated mapping above.
 */
int bcm2711_cprman_gate_ops(struct bcm2711_cprman_s *cprman,
                            const struct bcm2711_cprman_gate_ops_s *ops);
/* The observation above is not a clock lease or a promise of future rate
 * stability. VPU/core has no generic enable operation; this entry rejects
 * it without any MMIO, regardless of the value of its control bits.
 * Existing clocks are never retuned: invalid/not-running clocks fail, and
 * rates above max_rate_hz return ERANGE. A disabled idle gate is configured
 * with a representable divider, passworded writes, barriers, readback and
 * bounded BUSY waits. Failure tries to restore its original disabled state;
 * an uncertain restore retains fault and blocks further writes/reinit.
 * Success leaves the gate enabled, not leased or automatically restored.
 */
int bcm2711_cprman_enable_clock(struct bcm2711_cprman_s *cprman,
                                unsigned int clock_id,
                                uint32_t max_rate_hz);
/* Only after the board confirms exclusive gate/consumer ownership. Does
 * not force KILL or restore PLLs. Failure retains the object and mapping.
 */
int bcm2711_cprman_recover(struct bcm2711_cprman_s *cprman);
