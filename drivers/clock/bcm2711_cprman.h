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
#define BCM2711_CPRMAN_GROUP_MAX 4u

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
  BCM2711_CPRMAN_CLOCK_PCM = 31,
  BCM2711_CPRMAN_CLOCK_GP0 = 38,
  BCM2711_CPRMAN_CLOCK_GP1 = 39,
  BCM2711_CPRMAN_CLOCK_GP2 = 40,
  BCM2711_CPRMAN_CLOCK_SMI = 42,
  BCM2711_CPRMAN_CLOCK_DPI = 44,
  BCM2711_CPRMAN_CLOCK_CAM0 = 45,
  BCM2711_CPRMAN_CLOCK_CAM1 = 46,
  BCM2711_CPRMAN_CLOCK_EMMC2 = 51,
  BCM2711_CPRMAN_CLOCK_PLLD_DSI0 = 34,
  BCM2711_CPRMAN_CLOCK_PLLD_DSI1 = 35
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
  void *reservation; /* Non-NULL while a multi-clock group owns this view. */
  bool fault;
  bool leased;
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
/* Observe the two Linux-admitted PCM parents (1=xosc, 6=PLLD_PER) through
 * the already validated CPRMAN mapping. This is a bounded snapshot for the
 * optional PCM transaction recheck, not a continuous PLL lease.
 */
int bcm2711_cprman_pcm_parent_hz(const struct bcm2711_cprman_s *cprman,
                                 unsigned int source, uint32_t *parent_hz);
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

/* Acquire one disabled non-VPU/PCM peripheral clock exclusively from the
 * always-present oscillator source.  The clock is configured to the fastest
 * representable rate not above max_rate_hz, its CTL/DIV writes are checked and
 * its original values remain retained.  This provides a continuous fixed
 * oscillator parent for a board consumer but grants no consumer/GPIO/power
 * ownership.  Reject an already-enabled clock, existing lease or fault.
 */
int bcm2711_cprman_acquire_fixed_clock(struct bcm2711_cprman_s *cprman,
                                       unsigned int clock_id,
                                       uint32_t max_rate_hz,
                                       uint32_t *actual_hz);
/* Healthy release or explicit recovery of an acquired lease restores and
 * verifies the complete original CTL/DIV state.  Failure retains the lease's
 * saved state and FAULT; no other clock or PLL is modified. */
int bcm2711_cprman_release_clock(struct bcm2711_cprman_s *cprman);

struct bcm2711_cprman_clock_group_config_s
{
  unsigned int clock_id;
  uint32_t maximum_hz;
};

struct bcm2711_cprman_clock_group_entry_s
{
  unsigned int clock_id;
  uint32_t maximum_hz;
  uint32_t actual_hz;
  struct bcm2711_cprman_s lease;
};

struct bcm2711_cprman_clock_group_s
{
  struct bcm2711_cprman_clock_group_s *identity;
  struct bcm2711_cprman_s *controller;
  struct bcm2711_cprman_clock_group_entry_s entries[BCM2711_CPRMAN_GROUP_MAX];
  unsigned int count;
  bool fault;
};

/* Initialize an in-memory multi-clock transaction for 1..4 distinct
 * non-VPU/PCM peripheral clocks. Validation checks descriptors and bounds but
 * performs no MMIO. acquire reserves the controller exclusively, acquires each
 * independently from the oscillator under its own rate ceiling and rolls back
 * in reverse order on failure. If rollback or release cannot verify hardware,
 * the group retains FAULT and the controller reservation for explicit retry.
 * This does not create continuous parent contracts or claim pin/power/consumer
 * ownership; the board must serialize that policy. */
int bcm2711_cprman_initialize_clock_group(
  struct bcm2711_cprman_clock_group_s *group,
  struct bcm2711_cprman_s *cprman,
  const struct bcm2711_cprman_clock_group_config_s *config,
  unsigned int count);
int bcm2711_cprman_acquire_clock_group(
  struct bcm2711_cprman_clock_group_s *group,
  uint32_t actual_hz[BCM2711_CPRMAN_GROUP_MAX]);
int bcm2711_cprman_release_clock_group(
  struct bcm2711_cprman_clock_group_s *group);

struct bcm2711_cprman_dsi_clock_s
{
  struct bcm2711_cprman_dsi_clock_s *identity;
  struct bcm2711_cprman_s *controller;
  unsigned int index;
  uint32_t saved_channel;
  uint32_t saved_cm;
  uint32_t saved_escape_ctl;
  uint32_t saved_escape_div;
  uint32_t programmed_escape_ctl;
  uint32_t programmed_escape_div;
  uint32_t saved_pixel_ctl;
  uint32_t saved_pixel_div;
  uint32_t programmed_pixel_ctl;
  uint32_t programmed_pixel_div;
  uint32_t parent_hz;
  uint32_t actual_hz;
  uint32_t escape_hz;
  uint32_t pixel_hz;
  bool ready;
  bool leased;
  bool cm_leased;
  bool escape_programmed;
  bool pixel_programmed;
  bool fault;
};

/* Bind one PLLD-DSI0/DSI1 integer channel without changing the shared PLLD
 * parent rate. initialize performs no MMIO. acquire requires the channel
 * initially disabled, chooses the smallest 1..256 divider producing a rate
 * inside [minimum_hz, maximum_hz], saves CM/channel state, pulses LOAD and
 * verifies output enabled and rate. The parent PLLD rate must remain stable for
 * the full lease; release verifies it did not drift, disables the channel,
 * restores divider/CM and clears the reservation. Any uncertain write retains
 * fault/lease for explicit retry. */
int bcm2711_cprman_initialize_dsi_clock(
  struct bcm2711_cprman_dsi_clock_s *clock,
  struct bcm2711_cprman_s *controller, unsigned int index);
int bcm2711_cprman_acquire_dsi_clock(
  struct bcm2711_cprman_dsi_clock_s *clock,
  uint32_t minimum_hz, uint32_t maximum_hz, uint32_t *actual_hz);
int bcm2711_cprman_release_dsi_clock(
  struct bcm2711_cprman_dsi_clock_s *clock);

/* Extend a lease to the DSI escape and pixel CM clocks. Both CM clocks must
 * initially be disabled. Escape uses the current stable PLLD_PER source and
 * chooses a fractional divider in [escape_minimum_hz, escape_maximum_hz];
 * pixel selects the DSI-byte mux and therefore reports exactly phy_actual/8.
 * acquire reserves and enables all three clocks transactionally; failures
 * restore reverse order. release_dsi_clock detects cm_leased and restores
 * pixel/escape before the PLLD DSI channel. */
int bcm2711_cprman_acquire_dsi_clocks(
  struct bcm2711_cprman_dsi_clock_s *clock,
  uint32_t phy_minimum_hz, uint32_t phy_maximum_hz,
  uint32_t escape_minimum_hz, uint32_t escape_maximum_hz,
  uint32_t *phy_actual_hz, uint32_t *escape_actual_hz,
  uint32_t *pixel_actual_hz);

struct bcm2711_pcm_clock_ops_s
{
  /* Serialized CTL(0x98)/DIV(0x9c) access through the verified CPRMAN
   * mapping. Writes include the CPRMAN password and may have taken effect
   * when returning an error. Barrier is issued after every write. relax is
   * bounded by the driver and normally waits one microsecond on hardware.
   */
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  void (*relax)(void *context);
  void *context;
  /* Optional bounded, side-effect-free parent-rate observation. When set,
   * the driver checks it before and after every mutating transaction and
   * retains FAULT on a mismatch. It does not provide a continuous lease by
   * itself; the caller still owns PLL/source stability. NULL preserves the
   * explicit caller-contract mode used by existing models.
   */
  uint32_t (*parent_hz)(void *context);
  void *parent_context; /* NULL means use context above. */
};

struct bcm2711_pcm_clock_s
{
  struct bcm2711_pcm_clock_s *identity;
  struct bcm2711_pcm_clock_ops_s ops;
  uint32_t parent_hz;
  uint32_t original_ctl;
  uint32_t original_div;
  uint32_t current_ctl;
  uint32_t current_div;
  uint32_t requested_hz;
  unsigned int source;
  bool ready;
  bool active;
  bool fault;
};

/* Pure 12.12 fixed-point divider solver for CPRMAN PCM MASH order one.
 * The exact rational equation parent_hz*4096/requested_hz must produce an
 * integer divider in the representable MASH range 8192..0xfff000. The
 * adapter may dither individual cycles; actual_hz is the exact average
 * returned by the hardware equation. No register access occurs.
 */
int bcm2711_pcm_clock_divider(uint32_t parent_hz, uint32_t requested_hz,
                              uint32_t *divider, uint32_t *actual_hz);

/* PCM-only transactional clock31. The caller must exclusively own the
 * controller/GPIO mapping and clock31, guarantee that parent_hz is continuous
 * and stable for the entire session, and keep the consumer stopped. Source
 * must be 1 (oscillator) or 6 (PLLD_PER), matching Linux's PCM parent set;
 * no PLL is changed here. initialize reads CTL/DIV and accepts only a clock
 * with ENABLE=0, BUSY=0 and KILL=0. It preserves GATE/source/divider for
 * restore and grants no parent or consumer ownership.
 */
int bcm2711_pcm_clock_initialize(struct bcm2711_pcm_clock_s *clock,
                                 const struct bcm2711_pcm_clock_ops_s *ops,
                                 uint32_t parent_hz, unsigned int source);
/* Program an exact representable rate from an inactive clock. CTL is first
 * written without ENABLE, BUSY is bounded and verified clear, DIV is written
 * and verified, then MASH/ENABLE is written and BUSY is verified set. A
 * mismatch or MMIO failure attempts one original-configuration restore;
 * failure to restore retains FAULT. set_rate refuses an active clock.
 */
int bcm2711_pcm_clock_set_rate(struct bcm2711_pcm_clock_s *clock,
                               uint32_t requested_hz, uint32_t *actual_hz);
/* Disable ENABLE and verify BUSY clears without changing the programmed
 * divider/source. Failure attempts original restore and retains FAULT when
 * uncertain. restore additionally verifies no external CTL/DIV drift before
 * returning all original fields. recover is owner-only after fault repair.
 */
int bcm2711_pcm_clock_stop(struct bcm2711_pcm_clock_s *clock);
int bcm2711_pcm_clock_restore(struct bcm2711_pcm_clock_s *clock);
int bcm2711_pcm_clock_recover(struct bcm2711_pcm_clock_s *clock);
int bcm2711_pcm_clock_uninitialize(struct bcm2711_pcm_clock_s *clock);
