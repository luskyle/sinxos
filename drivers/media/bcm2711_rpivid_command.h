/****************************************************************************
 * drivers/media/bcm2711_rpivid_command.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

/* RPiVid phase-1 consumes a packed array of (offset, value) command words
 * from DMA memory. Cross-checked against Linux rpi-6.6.y rpivid_h265.c. */
#define BCM2711_RPIVID_COMMAND_ALIGNMENT 64u
#define BCM2711_RPIVID_COMMAND_ENTRY_SIZE 8u
#define BCM2711_RPIVID_COMMAND_MAX_COUNT 65536u
#define BCM2711_RPIVID_COMMAND_DEVICE_LIMIT (UINT64_C(1) << 38)

#define BCM2711_RPIVID_CMD_REG_SPS0           UINT32_C(0x0000)
#define BCM2711_RPIVID_CMD_REG_SPS1           UINT32_C(0x0004)
#define BCM2711_RPIVID_CMD_REG_PPS            UINT32_C(0x0008)
#define BCM2711_RPIVID_CMD_REG_SLICE          UINT32_C(0x000c)
#define BCM2711_RPIVID_CMD_REG_TILESTART      UINT32_C(0x0010)
#define BCM2711_RPIVID_CMD_REG_TILEEND        UINT32_C(0x0014)
#define BCM2711_RPIVID_CMD_REG_SLICESTART     UINT32_C(0x0018)
#define BCM2711_RPIVID_CMD_REG_MODE           UINT32_C(0x001c)
#define BCM2711_RPIVID_CMD_REG_QP             UINT32_C(0x0030)
#define BCM2711_RPIVID_CMD_REG_CONTROL        UINT32_C(0x0034)
#define BCM2711_RPIVID_CMD_REG_STATUS         UINT32_C(0x0038)
#define BCM2711_RPIVID_CMD_REG_BFBASE         UINT32_C(0x0040)
#define BCM2711_RPIVID_CMD_REG_BFNUM          UINT32_C(0x0044)
#define BCM2711_RPIVID_CMD_REG_BFCONTROL      UINT32_C(0x0048)
#define BCM2711_RPIVID_CMD_REG_SLICECMDS      UINT32_C(0x0060)
#define BCM2711_RPIVID_CMD_REG_BEGINTILEEND   UINT32_C(0x0064)
#define BCM2711_RPIVID_CMD_REG_TRANSFER       UINT32_C(0x0068)

#define BCM2711_RPIVID_CMD_PROB_FIRST         UINT32_C(0x1000)
#define BCM2711_RPIVID_CMD_PROB_LAST          UINT32_C(0x1264)
#define BCM2711_RPIVID_CMD_SCALING_FIRST      UINT32_C(0x2000)
#define BCM2711_RPIVID_CMD_SCALING_LAST       UINT32_C(0x2fdc)
#define BCM2711_RPIVID_CMD_SLICE_MSG_FIRST    UINT32_C(0x4000)
#define BCM2711_RPIVID_CMD_SLICE_MSG_LAST     UINT32_C(0x4408)

struct bcm2711_rpivid_command_ops_s
{
  /* Clean the command bytes from CPU caches before a device may fetch them. */
  int (*flush)(void *context, const uint8_t *buffer, size_t bytes);
};

struct bcm2711_rpivid_command_entry_s
{
  uint32_t offset;
  uint32_t value;
};

struct bcm2711_rpivid_command_s
{
  struct bcm2711_rpivid_command_s *identity;
  const struct bcm2711_rpivid_command_ops_s *ops;
  void *context;
  uint8_t *buffer;
  uint64_t device_address;
  size_t capacity;
  uint32_t count;
  uint32_t padded_bytes;
  int last_error;
  bool ready;
  bool sealed;
  bool fault;
};

/* Validate a 64-byte aligned, caller-owned command region and publish a
 * read-only session snapshot. The device address is the identity-mapped
 * address encoded into the RPiVid command FIFO registers. */
int bcm2711_rpivid_command_initialize(
  struct bcm2711_rpivid_command_s *session,
  const struct bcm2711_rpivid_command_ops_s *ops, void *context,
  uint8_t *buffer, uint64_t device_address, size_t capacity);

/* Append one little-endian (offset,value) hardware command. Unsupported or
 * unaligned offsets and capacity exhaustion leave the session unchanged. */
int bcm2711_rpivid_command_append(
  struct bcm2711_rpivid_command_s *session, uint32_t offset, uint32_t value);

/* Validate every entry and capacity before writing any command. This is used
 * by multiword encoders such as CABAC probability initialization. */
int bcm2711_rpivid_command_append_batch(
  struct bcm2711_rpivid_command_s *session,
  const struct bcm2711_rpivid_command_entry_s *entries, uint32_t count);

/* Zero the cache-line tail, clean the used region and prevent further writes.
 * Cache maintenance is not permitted in interrupt context. */
int bcm2711_rpivid_command_seal(
  struct bcm2711_rpivid_command_s *session);

/* Reuse the caller-owned backing memory. No hardware state is touched here;
 * the caller may reset only after any device fetch using it has completed. */
int bcm2711_rpivid_command_reset(
  struct bcm2711_rpivid_command_s *session);

/* Close an unsealed, unused builder and clear the session. */
int bcm2711_rpivid_command_close(
  struct bcm2711_rpivid_command_s *session);
