/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_otp.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/nvmem/rpi_otp.h"
#include "raspi4b_otp_resources.h"

struct raspi4b_otp_s
{
  struct rpi_otp_s region[RASPI4B_OTP_COUNT];
  struct raspi4b_otp_resources_s resources;
  bool ready;
};

/* Resolve the current runtime DTB and owned firmware mailbox, then create
 * read-only descriptors for the three Pi 4B OTP blocks.  This does not issue
 * a mailbox property, read OTP, register a node or run during boot. */
int raspi4b_otp_initialize(struct raspi4b_otp_s *otp);
int raspi4b_otp_uninitialize(struct raspi4b_otp_s *otp);

/* Read raw OTP bytes; atomic staging and alignment rules are those of
 * rpi_otp_read.  No write path exists. */
int raspi4b_otp_read(struct raspi4b_otp_s *otp,
                     enum raspi4b_otp_region_e region,
                     unsigned int offset, void *buffer, size_t length);
