/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_bitstream.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcm2711_rpivid_command.h"

#define BCM2711_RPIVID_BITSTREAM_ALIGNMENT 64u
#define BCM2711_RPIVID_BITSTREAM_MAX_BYTES  (16u * 1024u * 1024u)
#define BCM2711_RPIVID_BITSTREAM_COMMANDS  4u
#define BCM2711_RPIVID_BITSTREAM_STOP      (UINT32_C(1) << 7)
#define BCM2711_RPIVID_BITSTREAM_USE_EMU   (UINT32_C(1) << 6)

struct bcm2711_rpivid_bitstream_bounce_s
{
  struct bcm2711_rpivid_bitstream_bounce_s *identity;
  uint8_t *buffer;
  uint64_t device_address;
  size_t capacity;
  size_t used;
  int last_error;
  bool ready;
  bool fault;
};

struct bcm2711_rpivid_bitstream_request_s
{
  const uint8_t *data;
  size_t data_size;
  size_t byte_offset;
  uint64_t bit_size;
  uint64_t dma_address;
  bool use_emulation_prevention;
};

struct bcm2711_rpivid_bitstream_snapshot_s
{
  uint64_t address;
  uint32_t bytes;
  uint32_t offset;
  uint32_t bfbase;
  uint32_t bfnum;
  uint32_t bfcontrol_stop;
  uint32_t bfcontrol_start;
  uint32_t commands;
  bool copied;
};

int bcm2711_rpivid_bitstream_bounce_initialize(
  struct bcm2711_rpivid_bitstream_bounce_s *session, uint8_t *buffer,
  uint64_t device_address, size_t capacity);
int bcm2711_rpivid_bitstream_bounce_reset(
  struct bcm2711_rpivid_bitstream_bounce_s *session);
int bcm2711_rpivid_bitstream_bounce_close(
  struct bcm2711_rpivid_bitstream_bounce_s *session);

/* Translate one slice-visible byte range into the four RPiVid commands:
 * BFBASE, BFNUM, BFCONTROL|STOP, BFCONTROL|USE_EMU. A nonzero request
 * DMA address is used directly; zero selects and advances the caller bounce
 * region, zero-padding its cache-line tail and cleaning through command ops. */
int bcm2711_rpivid_bitstream_append(
  struct bcm2711_rpivid_command_s *command,
  struct bcm2711_rpivid_bitstream_bounce_s *bounce,
  const struct bcm2711_rpivid_bitstream_request_s *request,
  struct bcm2711_rpivid_bitstream_snapshot_s *snapshot);
