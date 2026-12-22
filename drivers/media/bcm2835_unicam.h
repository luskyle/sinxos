/****************************************************************************
 * drivers/media/bcm2835_unicam.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2835_UNICAM_MAX_LANES 4u

enum bcm2835_unicam_unpack_e
{
  BCM2835_UNICAM_UNPACK_NONE = 0,
  BCM2835_UNICAM_UNPACK_6 = 1,
  BCM2835_UNICAM_UNPACK_7 = 2,
  BCM2835_UNICAM_UNPACK_8 = 3,
  BCM2835_UNICAM_UNPACK_10 = 4,
  BCM2835_UNICAM_UNPACK_12 = 5,
  BCM2835_UNICAM_UNPACK_14 = 6,
  BCM2835_UNICAM_UNPACK_16 = 7
};

enum bcm2835_unicam_pack_e
{
  BCM2835_UNICAM_PACK_NONE = 0,
  BCM2835_UNICAM_PACK_16 = 5
};

struct bcm2835_unicam_ops_s
{
  /* The caller serializes the resident session and supplies MMIO callbacks
   * that return zero or negative errno. A failed write may have taken effect.
   * barrier orders every write. relax permits a backend to advance its model
   * or wait one bounded quantum; it must not sleep unboundedly.
   */
  int (*read32)(void *context, uintptr_t base, uint32_t offset,
                uint32_t *value);
  int (*write32)(void *context, uintptr_t base, uint32_t offset,
                 uint32_t value);
  void (*barrier)(void *context);
  void (*relax)(void *context);
};

struct bcm2835_unicam_capture_config_s
{
  uint32_t width;
  uint32_t height;
  uint32_t stride;
  uint32_t dma_address;
  uintptr_t cpu_address;
  uint8_t data_lanes;
  uint8_t data_type;
  enum bcm2835_unicam_unpack_e unpack;
  enum bcm2835_unicam_pack_e pack;
  bool clock_continuous;
};

struct bcm2835_unicam_frame_s
{
  uint32_t status;
  uint32_t write_pointer;
  uint32_t write_pointer_offset;
  uint32_t expected_bytes;
  uint32_t polls;
  bool frame_ready;
};

/* Programmed register positions. Keep this count synchronized with the
 * private offset table in bcm2835_unicam.c. The public arrays retain exact
 * configuration for healthy drift checks and explicit recovery.
 */
#define BCM2835_UNICAM_SNAPSHOT_COUNT 21u

struct bcm2835_unicam_s
{
  struct bcm2835_unicam_s *identity;
  const struct bcm2835_unicam_ops_s *ops;
  void *context;
  uintptr_t base;
  size_t size;
  uintptr_t control_base;
  size_t control_size;
  unsigned int maximum_lanes;
  struct bcm2835_unicam_capture_config_s active_config;
  struct bcm2835_unicam_capture_config_s pending_config;
  uint32_t original[BCM2835_UNICAM_SNAPSHOT_COUNT];
  uint32_t programmed[BCM2835_UNICAM_SNAPSHOT_COUNT];
  bool ready;
  bool active;
  bool owned;
  bool pending_rearm;
  bool fault;
};

/* Validate capture geometry, format, lane, CPU address and the complete
 * aligned 32-bit DMA window without touching hardware. expected_bytes is
 * written only on success. */
int bcm2835_unicam_config_validate(
  unsigned int maximum_lanes,
  const struct bcm2835_unicam_capture_config_s *config,
  uint32_t *expected_bytes);

/* Initialize snapshots all controller configuration read by this driver and
 * accepts only a peripheral with capture and output disabled. It performs no
 * MMIO writes. */
int bcm2835_unicam_initialize(struct bcm2835_unicam_s *session,
                              const struct bcm2835_unicam_ops_s *ops,
                              void *context, uintptr_t base, size_t size,
                              uintptr_t control_base, size_t control_size,
                              unsigned int maximum_lanes);

/* Program one CSI-2 image capture into the caller's bounded 32-bit DMA
 * window. The caller must already stop and configure the attached sensor,
 * serialize the session, invalidate the destination cache before start and
 * keep that memory stable until stop/recovery. The receiver configures the
 * lane clock gate only for this transaction; it does not change CPRMAN VPU or
 * CSI clock rates, power domains, pinmux, GIC routing or sensor state. */
int bcm2835_unicam_start_capture(
  struct bcm2835_unicam_s *session,
  const struct bcm2835_unicam_capture_config_s *config);

/* Poll a bounded number of times for frame completion. A timeout or reported
 * hardware packet error leaves the capture active for a normal stop; an MMIO
 * read or status-clear failure latches FAULT for recover_close. Output is
 * published only after the frame and write pointer validate. */
int bcm2835_unicam_wait_frame(struct bcm2835_unicam_s *session,
                              unsigned int poll_limit,
                              struct bcm2835_unicam_frame_s *frame);

/* Validate and complete one already-signalled frame without polling. A
 * controller with no PI0/BUF0_RDY completion returns -EAGAIN and stays active.
 * Error status preserves the active transaction for a normal stop. MMIO or
 * write-pointer ambiguity latches FAULT for recover_close. */
int bcm2835_unicam_complete_frame(struct bcm2835_unicam_s *session,
                                  struct bcm2835_unicam_frame_s *frame);

/* At FRAME_START, program IBSA0/IBEA0 for the following frame without
 * disturbing the currently latched transfer. Format fields must match the
 * active capture; only CPU/DMA addresses may differ. */
int bcm2835_unicam_program_next(
  struct bcm2835_unicam_s *session,
  const struct bcm2835_unicam_capture_config_s *config);

/* After FRAME_END has completed the current transfer, make the previously
 * programmed next configuration the active one for completion validation. */
int bcm2835_unicam_promote_next(struct bcm2835_unicam_s *session);

/* Healthy stop verifies the programmed configuration, disables lanes and the
 * output engine, restores every snapshotted register and the clock gate, then
 * verifies the original state. Failure retains ownership and FAULT. */
int bcm2835_unicam_stop_capture(struct bcm2835_unicam_s *session);

/* Healthy close requires an idle, matching controller. A fault or active
 * transaction must use recover_close. */
int bcm2835_unicam_close(struct bcm2835_unicam_s *session);

/* Explicit owner recovery: quiesce and verify disable, then restore and verify
 * the original snapshot without replaying capture. Success releases the
 * resident object; failure retains FAULT and ownership for another attempt. */
int bcm2835_unicam_recover_close(struct bcm2835_unicam_s *session);

/* Clear a healthy idle resident object so it can be initialized again. */
int bcm2835_unicam_uninitialize(struct bcm2835_unicam_s *session);
