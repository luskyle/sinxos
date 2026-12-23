/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_timing.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

struct bcm2711_hdmi_timing_s
{
  uint32_t hdisplay;
  uint32_t hsync_start;
  uint32_t hsync_end;
  uint32_t htotal;
  uint32_t vdisplay;
  uint32_t vsync_start;
  uint32_t vsync_end;
  uint32_t vtotal;
  bool hsync_positive;
  bool vsync_positive;
  bool interlaced;
  bool double_clock;
};

struct bcm2711_hdmi_timing_plan_s
{
  uint32_t horza;
  uint32_t horzb;
  uint32_t verta;
  uint32_t vertb_even;
  uint32_t vertb_odd;
  uint32_t misc_control;
  uint32_t vid_control;
  uint32_t scheduler_prepare;
  uint32_t scheduler_mode;
};

/* Derive the exact BCM2711 VC5 HDMI0/HDMI1 HORZ/VERT/MISC/VID_CTL/scheduler
 * values from one mode. No hardware access or clock operation is performed.
 * htotal >> (2 - pixel_repeat) and VERTB0/1 interlaced handling follow Linux
 * v6.6 vc5_hdmi_set_timings. Every field is checked against its actual bit
 * width before the output is published. */
int bcm2711_hdmi_timing_plan(unsigned int port,
                             const struct bcm2711_hdmi_timing_s *timing,
                             struct bcm2711_hdmi_timing_plan_s *plan);

/* BCM2711 VC5 HDMI0/HDMI1 timing register offsets. */
#define BCM2711_HDMI_TIMING_SCHEDULER   0x0e0u
#define BCM2711_HDMI_TIMING_HORZA       0x0e4u
#define BCM2711_HDMI_TIMING_HORZB       0x0e8u
#define BCM2711_HDMI_TIMING_VERTA0      0x0ecu
#define BCM2711_HDMI_TIMING_VERTB0      0x0f0u
#define BCM2711_HDMI_TIMING_VERTA1      0x0f4u
#define BCM2711_HDMI_TIMING_VERTB1      0x0f8u
#define BCM2711_HDMI_TIMING_MISC        0x100u

struct bcm2711_hdmi_timing_regs_s
{
  uint32_t scheduler;
  uint32_t horza;
  uint32_t horzb;
  uint32_t verta0;
  uint32_t vertb0;
  uint32_t verta1;
  uint32_t vertb1;
  uint32_t misc;
};

struct bcm2711_hdmi_timing_ops_s
{
  int (*read)(void *context, uint32_t offset, uint32_t *value);
  int (*write)(void *context, uint32_t offset, uint32_t value);
  void (*barrier)(void *context);
  void *context;
};

struct bcm2711_hdmi_timing_regs_s;

struct bcm2711_hdmi_timing_session_s
{
  struct bcm2711_hdmi_timing_session_s *identity;
  struct bcm2711_hdmi_timing_ops_s ops;
  struct bcm2711_hdmi_timing_regs_s saved;
  struct bcm2711_hdmi_timing_regs_s target;
  unsigned int port;
  int last_error;
  bool ready;
  bool applied;
  bool fault;
  bool snapshot_valid;
};

/* No MMIO occurs here. */
int bcm2711_hdmi_timing_session_initialize(
  struct bcm2711_hdmi_timing_session_s *session,
  const struct bcm2711_hdmi_timing_ops_s *ops, unsigned int port);
/* Snapshot the current scheduler/HORZ/VERT/MISC values, program the
 * scheduler format preparation bits and complete timing sequence, and verify
 * every persistent write by readback. The HDMI mode bit is intentionally left
 * clear for bcm2711_hdmi_scheduler_start(). Any failure retains the session
 * and FAULT for recovery. */
int bcm2711_hdmi_timing_session_apply(
  struct bcm2711_hdmi_timing_session_s *session,
  const struct bcm2711_hdmi_timing_s *timing);
/* Restore the exact captured register set; failure retains FAULT. */
int bcm2711_hdmi_timing_session_stop(
  struct bcm2711_hdmi_timing_session_s *session);
int bcm2711_hdmi_timing_session_recover_close(
  struct bcm2711_hdmi_timing_session_s *session);
int bcm2711_hdmi_timing_session_uninitialize(
  struct bcm2711_hdmi_timing_session_s *session);

#define BCM2711_HDMI_TIMING_VID_CTL_HDMI0 0x044u
#define BCM2711_HDMI_TIMING_VID_CTL_HDMI1 0x048u
#define BCM2711_HDMI_VID_CTL_ENABLE       (UINT32_C(1) << 31)
#define BCM2711_HDMI_VID_CTL_UNDERFLOW_ENABLE (UINT32_C(1) << 30)
#define BCM2711_HDMI_VID_CTL_FRAME_RESET  (UINT32_C(1) << 29)
#define BCM2711_HDMI_VID_CTL_VSYNC_LOW    (UINT32_C(1) << 28)
#define BCM2711_HDMI_VID_CTL_HSYNC_LOW    (UINT32_C(1) << 27)
#define BCM2711_HDMI_VID_CTL_CLRRGB       (UINT32_C(1) << 23)
#define BCM2711_HDMI_VID_CTL_BLANKPIX     (UINT32_C(1) << 18)
#define BCM2711_HDMI_SCHEDULER_MANUAL_FORMAT (UINT32_C(1) << 15)
#define BCM2711_HDMI_SCHEDULER_IGNORE_VSYNC (UINT32_C(1) << 5)
#define BCM2711_HDMI_SCHEDULER_HDMI_ACTIVE (UINT32_C(1) << 1)
#define BCM2711_HDMI_SCHEDULER_MODE_HDMI   UINT32_C(1)

struct bcm2711_hdmi_scheduler_s
{
  struct bcm2711_hdmi_scheduler_s *identity;
  struct bcm2711_hdmi_timing_ops_s ops;
  uint32_t saved_scheduler;
  uint32_t saved_vid_ctl;
  unsigned int port;
  int last_error;
  bool ready;
  bool snapshot_valid;
  bool vid_ctl_owned;
  bool mode_owned;
  bool enabled;
  bool fault;
};

/* Bind a caller-owned HDMI timing window. No MMIO occurs here. */
int bcm2711_hdmi_scheduler_initialize(
  struct bcm2711_hdmi_scheduler_s *scheduler,
  const struct bcm2711_hdmi_timing_ops_s *ops, unsigned int port);
/* Enter HDMI mode as the final timing step and wait for HDMI_ACTIVE. The
 * caller must already have prepared timing and PHY. A pre-existing HDMI mode
 * or active scheduler is rejected without a write. On a failure, writes are
 * limited to the resources actually touched and FAULT is retained for
 * recover_close. */
int bcm2711_hdmi_scheduler_start(
  struct bcm2711_hdmi_scheduler_s *scheduler,
  bool hsync_positive, bool vsync_positive);
/* Disable HDMI mode, wait for inactivity and restore saved control state. */
int bcm2711_hdmi_scheduler_stop(struct bcm2711_hdmi_scheduler_s *scheduler);
int bcm2711_hdmi_scheduler_recover_close(
  struct bcm2711_hdmi_scheduler_s *scheduler);
int bcm2711_hdmi_scheduler_uninitialize(
  struct bcm2711_hdmi_scheduler_s *scheduler);
