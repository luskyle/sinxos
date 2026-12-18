/****************************************************************************
 * drivers/usb/usb_msc.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "usb_msc.h"

static int command(void *context, const uint8_t *cdb, size_t cdb_length,
                      void *data, size_t length, struct scsi_command_result_s *out)
{
  struct usb_msc_s *msc = context;
  struct usb_bot_result_s result;
  int ret;
  if (msc == NULL || msc->self != msc) { return -ENODEV; }
  ret = usb_bot_command(msc->bot, msc->lun, cdb, cdb_length, true, data, length, &result);
  /* A valid failed command may have an unavailable data prefix. SCSI needs
   * its sense, not those bytes; retain the valid failure status for it.
   */
  if (ret == -ENODATA && result.status == 1u) { ret = 0; result.relevant = 0; }
  if (ret != 0) { return ret; }
  out->status = result.status;
  out->relevant = result.relevant;
  return 0;
}

static bool overlap(const void *a, size_t an, const void *b, size_t bn)
{
  uintptr_t ac = (uintptr_t)a, bc = (uintptr_t)b;
  return an != 0 && bn != 0 && (ac <= bc ? bc - ac < an : ac - bc < bn);
}

int usb_msc_initialize(struct usb_msc_s *msc, struct usb_bot_s *bot,
                         unsigned int lun, void *staging, size_t staging_size)
{
  struct scsi_io_s io = { command, msc, 0 };
  struct scsi_device_s scsi = { 0 };
  int ret;
  if (msc == NULL || bot == NULL || staging == NULL || staging_size == 0 ||
      staging_size - 1u > UINTPTR_MAX - (uintptr_t)staging)
    { return -EINVAL; }
  if (msc->self != NULL) { return -EBUSY; }
  if (bot->self != bot || bot->state != USB_BOT_READY) { return -ENODEV; }
  if (lun > 15u || lun > bot->max_lun) { return -EINVAL; }
  io.max_transfer = bot->workspace.data.size;
  if (io.max_transfer > staging_size) { io.max_transfer = staging_size; }
  if (overlap(msc, sizeof(*msc), bot, sizeof(*bot)) ||
      overlap(staging, staging_size, msc, sizeof(*msc)) ||
      overlap(staging, staging_size, bot, sizeof(*bot)))
    { return -EINVAL; }
  const struct xhci_dma_buffer_s spans[4] =
    { bot->workspace.cbw, bot->workspace.csw, bot->workspace.data, bot->workspace.scratch };
  for (unsigned int i = 0; i < 4u; i++)
    if (overlap(staging, staging_size, spans[i].cpu, spans[i].size) ||
        overlap(msc, sizeof(*msc), spans[i].cpu, spans[i].size))
      { return -EINVAL; }
  ret = scsi_initialize(&scsi, &io, staging, staging_size);
  if (ret < 0) { return ret; }
  memset(msc, 0, sizeof(*msc));
  msc->self = msc;
  msc->bot = bot;
  msc->lun = lun;
  msc->scsi = scsi;
  msc->scsi.self = &msc->scsi;
  return 0;
}
