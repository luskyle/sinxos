/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_usb_storage.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/usb/xhci.h"
#include "drivers/storage/scsi.h"
#include "raspi4b_pcie.h"

struct raspi4b_usb_storage_selector_s
{
  unsigned int root_port;   /* Explicit 1..5. */
  unsigned int hub_port;    /* 0=root device; 1..4=direct child of root Hub. */
  unsigned int vendor;      /* Explicit nonzero VID, 1..65535. */
  unsigned int product;     /* Explicit PID, 0..65535. */
  unsigned int configuration_index; /* Descriptor index, never config value. */
  unsigned int interface_number;    /* Explicit 0..255; no ANY selection. */
  unsigned int lun;                 /* Explicit 0..15. */
  unsigned int power_budget_ma; /* 0..500, caller's upstream power grant. */
  bool verify_crc;          /* Independent expected media contents supplied. */
  uint32_t first_crc;
  uint32_t last_crc;
};

struct raspi4b_usb_storage_result_s
{
  int error;
  unsigned int stage;
  unsigned int configuration_value;
  unsigned int max_lun;
  unsigned int reads_completed; /* 0..4, exact full logical blocks. */
  struct scsi_info_s info;
  struct scsi_error_s scsi_error;
  uint32_t first_crc;
  uint32_t last_crc;
  bool repeat_equal;       /* Full byte comparison, not just CRC equality. */
  bool expected_crc_match; /* Only set when explicitly requested and matched. */
};

/* Same resident BSP owner must already be held. Accept one addressed,
 * unconfigured FS/HS target with its final EP0 packet size. Re-read identity,
 * select one class08/subclass06/protocol50 alternate0, prepare both endpoints
 * before SET_CONFIGURATION, then bind BOT/MSC and probe/read SCSI.
 * Read LBA0 twice, then the final LBA twice, into private resident CPU buffers.
 * No registration, mount, writes, media retry, class reset or command replay.
 * After the first USB request, ALL state/DMA stays retained even on success.
 * Caller must close the original slot or Halt before explicit retire().
 * Caller must establish the upstream power budget; descriptor demand is
 * checked against that grant and is never treated as permission itself.
 * No watchdog or controller/port lifecycle is acquired by this helper.
 */
int raspi4b_usb_storage_test(
  struct xhci_device_s *device,
  const struct raspi4b_pcie_resources_s *resources,
  const struct raspi4b_usb_storage_selector_s *selector,
  struct raspi4b_usb_storage_result_s *result);

/* Explicit recovery for a retained session after a BOT failure. The shared
 * BSP owner must already be held. Stop both IN and OUT pipes, send one BOT
 * Bulk-Only Mass Storage Reset, recover IN then OUT with CLEAR_FEATURE and
 * GET_STATUS, and rebuild only their rings. No failed command is replayed,
 * no probe or medium access is performed, and Slot/port/watchdog ownership
 * is unchanged. The scsi device remains not-ready until a later explicit
 * scsi_probe(); failure keeps all objects, endpoints and DMA retained.
 */
int raspi4b_usb_storage_reset(void);

/* In-progress accessor for the retained, probed SCSI object. The shared
 * owner must already be held and no hardware operation is performed.
 */
struct scsi_device_s *raspi4b_usb_storage_scsi(void);

/* Pure selector validation; no ownership, DMA or device access. */
int raspi4b_usb_storage_validate_selector(
  const struct raspi4b_usb_storage_selector_s *selector);

/* Require the same owner, exact original device/controller objects and a
 * successful xHCI close/Halt (release_device clears controller and slot_id).
 * A failed close/Halt leaves the session untouched and returns EBUSY.
 * Must happen before the device object is reused. No forced reset/free.
 */
int raspi4b_usb_storage_retire(void);
bool raspi4b_usb_storage_retained(void);
