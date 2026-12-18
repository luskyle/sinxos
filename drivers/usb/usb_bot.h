/****************************************************************************
 * drivers/usb/usb_bot.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "xhci.h"
#include "usb_config.h"

enum usb_bot_state_e
{
  USB_BOT_UNBOUND = 0,
  USB_BOT_READY,
  USB_BOT_BUSY,
  USB_BOT_NEEDS_RESET,
  USB_BOT_FAILED
};

struct usb_bot_workspace_s
{
  struct xhci_dma_buffer_s cbw;     /* At least 31 bytes. */
  struct xhci_dma_buffer_s csw;     /* At least 13 bytes. */
  struct xhci_dma_buffer_s data;    /* 1..65536 bytes, bounded single TD. */
  struct xhci_dma_buffer_s scratch; /* Independent EP0 span, at least 2 bytes. */
};

/* Zero-initialize and serialize with all operations on this controller.
 * Caller retains this exact object, endpoints and independent workspace
 * mappings through errors until successful pipe recovery or slot/Halt.
 * No endpoint/configuration ownership is acquired or released here.
 */
struct usb_bot_s
{
  struct usb_bot_s *self;
  struct xhci_device_s *device;
  struct xhci_bulk_endpoint_s *in;
  struct xhci_bulk_endpoint_s *out;
  struct usb_bot_workspace_s workspace;
  enum usb_bot_state_e state;
  unsigned int interface_number;
  unsigned int configuration;
  unsigned int max_lun;
  uint32_t next_tag;
};

struct usb_bot_result_s
{
  unsigned int status; /* 0 command passed, 1 command failed; inspect it. */
  uint32_t residue;
  size_t transferred;  /* Known wire data bytes, zero if data STALL. */
  size_t relevant;     /* Requested minus CSW residue. */
};

/* Parse the whole configuration for class08/subclass06/protocol50, alt0,
 * and confirm the already configured FS/HS pair matches it. Read max LUN;
 * a matching EP0 STALL is explicitly recovered before choosing LUN0.
 * Preflight rejection leaves bot untouched. Once bound, initialization
 * failure keeps FAILED and the workspace resident until slot/Halt.
 */
int usb_bot_bind(struct usb_bot_s *bot, struct xhci_device_s *device,
                   struct xhci_bulk_endpoint_s *in,
                   struct xhci_bulk_endpoint_s *out,
                   const struct usb_bot_workspace_s *workspace,
                   const void *configuration, size_t configuration_length,
                   unsigned int interface_number);

/* Exactly one CBW, optional single data TD, then CSW. data is ordinary
 * caller-owned CPU memory, independent of bot/workspace/result and never
 * submitted to DMA; IN is copied only after
 * a valid, meaningful non-phase-error CSW. Maximum data size is workspace.
 * On success inspect result.status and result.relevant (padding excluded).
 * A data-IN STALL with nonzero relevant data returns -ENODATA and publishes
 * result, leaves CPU output unchanged, and returns READY: the xHCI API
 * cannot report its partial prefix. No unknown bytes are exposed.
 * Other failures leave result/output unchanged and require explicit reset
 * or slot/Halt according to bot.state. Never retries CBW/data or sense.
 */
int usb_bot_command(struct usb_bot_s *bot, unsigned int lun,
                      const void *cdb, size_t cdb_length, bool in,
                      void *data, size_t length,
                      struct usb_bot_result_s *result);

/* Explicit recovery, with no command replay: quiesce IN and OUT, class
 * reset, reset IN, reset OUT. Failed recovery requires slot/Halt, retaining
 * objects/DMA. Tags and max LUN are preserved. No new CBW before success.
 */
int usb_bot_reset(struct usb_bot_s *bot);
