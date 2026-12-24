/****************************************************************************
 * drivers/pci/pcie_capabilities.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Read-only PCI/PCIe capability discovery. Layout follows PCI Local Bus
 * Specification 3.0 section 6.7 and PCI Express Base Specification 6.x.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "pcie_capabilities.h"

#define PCI_STATUS_CAPABILITIES 0x10u
#define PCI_CAP_ID_POWER_MANAGEMENT 0x01u
#define PCI_CAP_ID_MSI 0x05u
#define PCI_CAP_ID_PCI_EXPRESS 0x10u
#define PCI_CAP_ID_MSIX 0x11u
#define PCI_CAP_ID_SLOT_ID 0x04u
#define PCIE_CAP_LIMIT 0xfcu
#define PCIE_CAP_MIN 0x40u

static int read16(pcie_cfg16_s read, void *context, unsigned int offset,
                  uint16_t *value)
{
  if (read == NULL || value == NULL || (offset & 1u) != 0 ||
      offset > 0xfeu)
    { return -EINVAL; }
  int ret = read(context, offset, value);
  return ret > 0 ? -EIO : ret;
}

int pcie_capability_enumerate(pcie_cfg16_s read, void *context,
                              struct pcie_capability_list_s *result)
{
  if (read == NULL || result == NULL) { return -EINVAL; }
  memset(result, 0, sizeof(*result));
  uint16_t vendor, device, status, command, line_pin, pointer, header;
  int ret = read16(read, context, 0x00u, &vendor);
  if (ret != 0) { return ret; }
  ret = read16(read, context, 0x02u, &device);
  if (ret != 0) { return ret; }
  ret = read16(read, context, 0x04u, &command);
  if (ret != 0) { return ret; }
  ret = read16(read, context, 0x06u, &status);
  if (ret != 0) { return ret; }
  if (vendor == 0xffffu || vendor == 0 || device == 0xffffu ||
      device == 0)
    { return -ENODEV; }
  result->vendor = vendor;
  result->device = device;
  result->command = command;
  result->status = status;
  ret = read16(read, context, 0x3cu, &line_pin);
  if (ret != 0) { return ret; }
  result->interrupt_line = (uint8_t)line_pin;
  result->interrupt_pin = (uint8_t)(line_pin >> 8);
  if ((status & PCI_STATUS_CAPABILITIES) == 0) { return -ENODEV; }
  ret = read16(read, context, 0x34u, &pointer);
  if (ret != 0) { return ret; }
  unsigned int offset = pointer & 0xffu;
  if (offset == 0) { return -ENODEV; }
  if (offset < PCIE_CAP_MIN || offset > PCIE_CAP_LIMIT ||
      (offset & 3u) != 0)
    { return -EILSEQ; }
  result->capabilities_offset = offset;
  uint64_t seen = 0;
  while (offset != 0)
    {
      if (result->count >= PCIE_CAPABILITY_MAX) { return -ENOSPC; }
      if (offset < PCIE_CAP_MIN || offset > PCIE_CAP_LIMIT ||
          (offset & 3u) != 0 || (seen & (UINT64_C(1) << (offset >> 2))) != 0)
        { return -EILSEQ; }
      seen |= UINT64_C(1) << (offset >> 2);
      ret = read16(read, context, offset, &header);
      if (ret != 0) { return ret; }
      unsigned int type = header & 0xffu;
      unsigned int next = (header >> 8) & 0xffu;
      if (type == 0 || type == PCIE_CAPABILITY_NONE) { return -EILSEQ; }
      if (next != 0 &&
          (next < PCIE_CAP_MIN || next > PCIE_CAP_LIMIT || (next & 3u) != 0))
        { return -EILSEQ; }
      result->types[result->count] = (uint8_t)type;
      result->offsets[result->count] = (uint8_t)offset;
      result->count++;
      if (type == PCI_CAP_ID_MSI) { result->msi = true; }
      if (type == PCI_CAP_ID_MSIX) { result->msix = true; }
      if (type == PCI_CAP_ID_PCI_EXPRESS) { result->pci_express = true; }
      if (type == PCI_CAP_ID_POWER_MANAGEMENT) { result->power_management = true; }
      if (type == PCI_CAP_ID_SLOT_ID) { result->slot_id = true; }
      offset = next;
    }
  /* command is retained as the capability walk's configuration snapshot. */
  return 0;
}

static int find_type(const struct pcie_capability_list_s *list,
                     unsigned int type, unsigned int *offset)
{
  if (list == NULL || offset == NULL) { return -EINVAL; }
  for (unsigned int i = 0; i < list->count; i++)
    if (list->types[i] == type)
      {
        *offset = list->offsets[i];
        return 0;
      }
  return -ENODEV;
}

int pcie_capability_read_msi(pcie_cfg16_s read, void *context,
                             const struct pcie_capability_list_s *list,
                             struct pcie_msi_info_s *info)
{
  if (read == NULL || list == NULL || info == NULL) { return -EINVAL; }
  memset(info, 0, sizeof(*info));
  unsigned int offset;
  int ret = find_type(list, PCI_CAP_ID_MSI, &offset);
  if (ret != 0) { return ret; }
  uint16_t control, address_lo0, address_lo1, address_hi0 = 0;
  uint16_t address_hi1 = 0, data, mask0 = 0, mask1 = 0;
  uint16_t pending0 = 0, pending1 = 0;
  ret = read16(read, context, offset + 2u, &control);
  if (ret != 0) { return ret; }
  ret = read16(read, context, offset + 4u, &address_lo0);
  if (ret != 0) { return ret; }
  ret = read16(read, context, offset + 6u, &address_lo1);
  if (ret != 0) { return ret; }
  unsigned int data_offset = offset + 8u;
  if ((control & 0x80u) != 0)
    {
      ret = read16(read, context, offset + 8u, &address_hi0);
      if (ret != 0) { return ret; }
      ret = read16(read, context, offset + 10u, &address_hi1);
      if (ret != 0) { return ret; }
      data_offset = offset + 12u;
    }
  ret = read16(read, context, data_offset, &data);
  if (ret != 0) { return ret; }
  if ((control & 0x100u) != 0)
    {
      ret = read16(read, context, data_offset + 4u, &mask0);
      if (ret != 0) { return ret; }
      ret = read16(read, context, data_offset + 6u, &mask1);
      if (ret != 0) { return ret; }
      ret = read16(read, context, data_offset + 8u, &pending0);
      if (ret != 0) { return ret; }
      ret = read16(read, context, data_offset + 10u, &pending1);
      if (ret != 0) { return ret; }
    }
  info->offset = offset;
  info->control = control;
  info->address64 = (control & 0x80u) != 0;
  info->per_vector_mask = (control & 0x100u) != 0;
  info->multiple_message_enable = (uint8_t)((control >> 1) & 7u);
  info->multiple_message_capable = (uint8_t)((control >> 4) & 7u);
  info->address = (uint64_t)address_lo0 |
                  ((uint64_t)address_lo1 << 16) |
                  ((uint64_t)address_hi0 << 32) |
                  ((uint64_t)address_hi1 << 48);
  info->data = data;
  info->mask_bits = (uint32_t)mask0 | ((uint32_t)mask1 << 16);
  info->pending_bits = (uint32_t)pending0 | ((uint32_t)pending1 << 16);
  info->enabled = (control & 1u) != 0;
  return 0;
}

int pcie_capability_read_msix(pcie_cfg16_s read, void *context,
                              const struct pcie_capability_list_s *list,
                              struct pcie_msix_info_s *info)
{
  if (read == NULL || list == NULL || info == NULL) { return -EINVAL; }
  memset(info, 0, sizeof(*info));
  unsigned int offset;
  int ret = find_type(list, PCI_CAP_ID_MSIX, &offset);
  if (ret != 0) { return ret; }
  uint16_t control, table_low, table_high, pba_low, pba_high;
  ret = read16(read, context, offset + 2u, &control);
  if (ret != 0) { return ret; }
  ret = read16(read, context, offset + 4u, &table_low);
  if (ret != 0) { return ret; }
  ret = read16(read, context, offset + 6u, &table_high);
  if (ret != 0) { return ret; }
  ret = read16(read, context, offset + 8u, &pba_low);
  if (ret != 0) { return ret; }
  ret = read16(read, context, offset + 10u, &pba_high);
  if (ret != 0) { return ret; }
  info->offset = offset;
  info->control = control;
  info->table_size = (uint16_t)((control & 0x7ffu) + 1u);
  info->table_bir_value = (uint32_t)table_low | ((uint32_t)table_high << 16);
  info->pba_bir_value = (uint32_t)pba_low | ((uint32_t)pba_high << 16);
  info->enabled = (control & 0x8000u) != 0;
  info->masked = (control & 0x4000u) != 0;
  return 0;
}
