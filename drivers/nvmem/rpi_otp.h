/****************************************************************************
 * drivers/nvmem/rpi_otp.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define RPI_OTP_MAX_WORDS 192u
#define RPI_OTP_CHUNK_WORDS 23u

struct rpi_otp_s
{
  uintptr_t mailbox_base;
  uint32_t mailbox_bus_address;
  uint32_t block;
  uint32_t words;
  struct rpi_otp_s *identity;
};

/* Zero-initialize a resident descriptor.  The firmware mailbox remains
 * owned by the caller; this driver only reads, never writes OTP. */
int rpi_otp_initialize(struct rpi_otp_s *otp, uintptr_t mailbox_base,
                       uint32_t mailbox_bus_address, uint32_t block,
                       uint32_t words);
int rpi_otp_uninitialize(struct rpi_otp_s *otp);

/* Read word-aligned raw OTP bytes.  Offset and length are byte-based and
 * must be multiples of four; length may span mailbox chunks.  All bytes are
 * staged before publication, so a timeout or short response leaves buffer
 * unchanged.  A zero-length read succeeds without touching mailbox. */
int rpi_otp_read(struct rpi_otp_s *otp, unsigned int offset,
                 void *buffer, size_t length);
