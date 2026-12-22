/****************************************************************************
 * drivers/media/bcm2711_rpivid_phase1.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcm2711_rpivid_command.h"
#include "bcm2711_rpivid_irq.h"

#define BCM2711_RPIVID_PHASE1_STATUS           UINT32_C(0x0038)
#define BCM2711_RPIVID_PHASE1_PUWBASE          UINT32_C(0x0050)
#define BCM2711_RPIVID_PHASE1_PUWSTRIDE        UINT32_C(0x0054)
#define BCM2711_RPIVID_PHASE1_COEFFWBASE       UINT32_C(0x0058)
#define BCM2711_RPIVID_PHASE1_COEFFWSTRIDE     UINT32_C(0x005c)
#define BCM2711_RPIVID_PHASE1_CFBASE           UINT32_C(0x006c)
#define BCM2711_RPIVID_PHASE1_CFNUM            UINT32_C(0x0070)
#define BCM2711_RPIVID_PHASE1_CFSTATUS         UINT32_C(0x0074)

#define BCM2711_RPIVID_PHASE1_COEFF_EXHAUSTED  (UINT32_C(1) << 3)
#define BCM2711_RPIVID_PHASE1_PU_EXHAUSTED     (UINT32_C(1) << 4)
#define BCM2711_RPIVID_PHASE1_MAX_HEIGHT       4096u

struct bcm2711_rpivid_phase1_ops_s
{
  int (*write32)(void *context, uintptr_t address, uint32_t value);
  int (*read32)(void *context, uintptr_t address, uint32_t *value);
};

struct bcm2711_rpivid_phase1_scratch_s
{
  uint64_t pu_address;
  uint64_t coeff_address;
  size_t pu_size;
  size_t coeff_size;
  uint32_t pic_height_in_ctbs_y;
};

struct bcm2711_rpivid_phase1_plan_s
{
  uint32_t pu_base;
  uint32_t pu_stride;
  uint32_t coeff_base;
  uint32_t coeff_stride;
  uint32_t cmd_base;
  uint32_t cmd_count;
};

struct bcm2711_rpivid_phase1_s
{
  struct bcm2711_rpivid_phase1_s *identity;
  const struct bcm2711_rpivid_phase1_ops_s *ops;
  const struct bcm2711_rpivid_irq_s *irq;
  void *context;
  uintptr_t hevc_base;
  uint32_t expected_count;
  uint32_t active1_base;
  uint32_t final_cfnum;
  uint32_t final_cfstatus;
  uint32_t final_status;
  int last_error;
  bool ready;
  bool busy;
  bool completed;
  bool fault;
};

/* Pure preflight for one sealed command buffer and two disjoint scratch
 * regions. No register is accessed; all output is published only on success. */
int bcm2711_rpivid_phase1_prepare(
  const struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_phase1_scratch_s *scratch,
  struct bcm2711_rpivid_phase1_plan_s *plan);

int bcm2711_rpivid_phase1_initialize(
  struct bcm2711_rpivid_phase1_s *session,
  const struct bcm2711_rpivid_phase1_ops_s *ops, void *context,
  uintptr_t hevc_base);

/* Write PU/coefficient bases and strides, CFNUM, then CFBASE last. The active
 * exclusive IRQ130 owner is snapshotted before the final launch write. */
int bcm2711_rpivid_phase1_start(
  struct bcm2711_rpivid_phase1_s *session,
  const struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_irq_s *irq,
  const struct bcm2711_rpivid_phase1_scratch_s *scratch);

/* Poll without blocking. Return 1 for completion, -EAGAIN while no matching
 * active1 dispatch is visible, or a negative fault. The caller owns timeout. */
int bcm2711_rpivid_phase1_poll(struct bcm2711_rpivid_phase1_s *session);

/* Latch a caller-observed timeout. A launched command is retained as busy
 * because this driver cannot prove that the decoder stopped. */
int bcm2711_rpivid_phase1_timeout(struct bcm2711_rpivid_phase1_s *session);

/* Consume a completed result before the session can be reused or closed. */
int bcm2711_rpivid_phase1_finish(struct bcm2711_rpivid_phase1_s *session);

int bcm2711_rpivid_phase1_close(struct bcm2711_rpivid_phase1_s *session);

/* Clear an idle or pre-launch fault without replaying any register write.
 * Once CFBASE was attempted, recovery refuses until an external owner can
 * prove that the decoder stopped. */
int bcm2711_rpivid_phase1_recover_close(
  struct bcm2711_rpivid_phase1_s *session);
