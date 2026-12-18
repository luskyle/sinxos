/****************************************************************************
 * drivers/usb/usb_msc.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "usb_bot.h"
#include "drivers/storage/scsi.h"

/* One selected LUN of an already bound BOT interface. Same serialized owner
 * as BOT/xHCI; no automatic registration, reset, mount or media retry.
 * Caller retains exact objects, transport and independent CPU staging.
 */
struct usb_msc_s
{
  struct usb_msc_s *self;
  struct usb_bot_s *bot;
  unsigned int lun;
  struct scsi_device_s scsi;
};

int usb_msc_initialize(struct usb_msc_s *msc, struct usb_bot_s *bot,
                         unsigned int lun, void *staging, size_t staging_size);
