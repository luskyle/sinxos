/****************************************************************************
 * drivers/reset/firmware_reset.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Firmware reset protocol cross-checked against Linux v6.12
 * drivers/reset/reset-raspberrypi.c (GPL-2.0+). This independent
 * Apache-2.0 implementation only exposes the documented VL805 USB reset.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"

#include "drivers/mailbox/bcm2835_mailbox.h"
#include "firmware_reset.h"

#define RPI_FIRMWARE_NOTIFY_XHCI_RESET 0x00030058u
#define RPI_FIRMWARE_XHCI_PCI_ADDRESS  0x00100000u

int firmware_reset_initialize(struct firmware_reset_s *reset,
                              uintptr_t mailbox_base,
                              uint32_t mailbox_bus_address)
{
  if (reset == NULL || mailbox_base == 0 || (mailbox_base & 3u) != 0 ||
      mailbox_bus_address == 0 || (mailbox_bus_address & 15u) != 0)
    {
      return -EINVAL;
    }

  reset->mailbox_base = mailbox_base;
  reset->mailbox_bus_address = mailbox_bus_address;
  return 0;
}

int firmware_reset_assert(struct firmware_reset_s *reset, unsigned int id)
{
  uint32_t value = RPI_FIRMWARE_XHCI_PCI_ADDRESS;
  unsigned int response_words;
  int ret;

  if (reset == NULL || reset->mailbox_base == 0 ||
      reset->mailbox_bus_address == 0 || id != FIRMWARE_RESET_ID_USB)
    {
      return -EINVAL;
    }

  ret = bcm2835_mailbox_property(reset->mailbox_base,
                                 reset->mailbox_bus_address,
                                 RPI_FIRMWARE_NOTIFY_XHCI_RESET,
                                 &value, 1, &response_words);
  if (ret < 0)
    {
      return ret;
    }

  return response_words <= 1 ? 0 : -EIO;
}
