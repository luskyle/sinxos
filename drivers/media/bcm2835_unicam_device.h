/****************************************************************************
 * drivers/media/bcm2835_unicam_device.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcm2835_unicam.h"

/* Platform ownership around the Unicam core. prepare must make power,
 * clocks and the MMIO window accessible before core initialization. A failed
 * prepare may have acquired resources and therefore always requires
 * release(recover=true). release(false) is a healthy restore and must reject
 * externally changed state; release(true) is the explicit recovery exit.
 * before_dma / after_dma bracket the hardware transfer around the CPU/DMA
 * mapping so a board can perform cache maintenance.
 */
struct bcm2835_unicam_device_ops_s
{
  int (*prepare)(void *context);
  int (*release)(void *context, bool recover);
  int (*before_dma)(void *context, uintptr_t cpu, uint32_t dma,
                    size_t size);
  int (*after_dma)(void *context, uintptr_t cpu, uint32_t dma,
                   size_t size);
};

struct bcm2835_unicam_device_s
{
  struct bcm2835_unicam_device_s *identity;
  const struct bcm2835_unicam_ops_s *core_ops;
  void *core_context;
  const struct bcm2835_unicam_device_ops_s *platform_ops;
  void *platform_context;
  uintptr_t base;
  size_t size;
  uintptr_t control_base;
  size_t control_size;
  unsigned int maximum_lanes;
  struct bcm2835_unicam_s core;
  struct bcm2835_unicam_capture_config_s active_config;
  struct bcm2835_unicam_capture_config_s pending_config;
  uint32_t active_bytes;
  uint32_t pending_bytes;
  bool ready;
  bool prepared;
  bool core_initialized;
  bool active;
  bool pending_rearm;
  bool fault;
};

/* Initialize only copies validated coordinates and callbacks. No platform,
 * clock, power, cache or MMIO operation is performed until start_capture. */
int bcm2835_unicam_device_initialize(
  struct bcm2835_unicam_device_s *device,
  const struct bcm2835_unicam_ops_s *core_ops, void *core_context,
  uintptr_t base, size_t size, uintptr_t control_base, size_t control_size,
  unsigned int maximum_lanes,
  const struct bcm2835_unicam_device_ops_s *platform_ops,
  void *platform_context);

/* Validate the full capture before prepare. Then acquire the platform,
 * perform before_dma, initialize and start the core. Any failure attempts a
 * safe reverse cleanup; cleanup uncertainty latches FAULT for recover_close. */
int bcm2835_unicam_device_start_capture(
  struct bcm2835_unicam_device_s *device,
  const struct bcm2835_unicam_capture_config_s *config);

/* Poll through the active core. A successful frame receives after_dma before
 * output is published; cache/platform failure latches FAULT and retains the
 * active transaction for recover_close. */
int bcm2835_unicam_device_wait_frame(
  struct bcm2835_unicam_device_s *device, unsigned int poll_limit,
  struct bcm2835_unicam_frame_s *frame);

/* Validate one interrupt-signalled frame without polling. A not-ready
 * controller returns -EAGAIN. Successful status validation receives after_dma
 * before the frame is published; cache/platform failure latches FAULT. */
int bcm2835_unicam_device_complete_frame(
  struct bcm2835_unicam_device_s *device,
  struct bcm2835_unicam_frame_s *frame);

int bcm2835_unicam_device_program_next(
  struct bcm2835_unicam_device_s *device,
  const struct bcm2835_unicam_capture_config_s *config);
int bcm2835_unicam_device_promote_next(
  struct bcm2835_unicam_device_s *device);

/* Stop the core, release platform resources in healthy mode, then clear the
 * core resident state. Any failure retains the transaction for recover_close. */
int bcm2835_unicam_device_stop_capture(
  struct bcm2835_unicam_device_s *device);

int bcm2835_unicam_device_close(struct bcm2835_unicam_device_s *device);

/* Explicit recovery: core first, then platform, never replaying capture. */
int bcm2835_unicam_device_recover_close(
  struct bcm2835_unicam_device_s *device);
