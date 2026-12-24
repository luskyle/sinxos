/****************************************************************************
 * tests/pcie/test_capabilities.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/pci/pcie_capabilities.h"

static uint8_t config[256];
static unsigned int reads;
static unsigned int fail_at;

static int read16(void *context, unsigned int offset, uint16_t *value)
{
  assert(context == config && offset <= 0xfeu && (offset & 1u) == 0);
  reads++;
  if (fail_at != 0 && reads == fail_at) { return -EIO; }
  *value = config[offset] | (uint16_t)config[offset + 1u] << 8;
  return 0;
}

static void reset(void)
{
  memset(config, 0, sizeof(config));
  reads = 0;
  fail_at = 0;
  config[0] = 0x06; config[1] = 0x12;
  config[2] = 0x83; config[3] = 0x34;
  config[6] = 0x10;
}

static void linked(void)
{
  reset();
  config[0x34] = 0x80;
  config[0x80] = 0x05; config[0x81] = 0x90;
  config[0x90] = 0x11; config[0x91] = 0xa0;
  config[0xa0] = 0x10; config[0xa1] = 0;
  config[0x3c] = 7; config[0x3d] = 1;
  config[0x82] = 0x81; config[0x83] = 0x10;
  config[0x84] = 0x34; config[0x85] = 0x12;
  config[0x86] = 0x78; config[0x87] = 0x56;
  config[0x88] = 0xbc; config[0x89] = 0xde;
  config[0x8a] = 0xf0; config[0x8b] = 0x9a;
  config[0x8c] = 0xcd; config[0x8d] = 0xab;
  config[0x92] = 0x05; config[0x93] = 0xc0;
  config[0x94] = 0x20; config[0x95] = 0x10;
  config[0x96] = 0x00; config[0x97] = 0x00;
  config[0x98] = 0x40; config[0x99] = 0x00;
  config[0x9a] = 0x00; config[0x9b] = 0x00;
}

int main(void)
{
  struct pcie_capability_list_s list;
  struct pcie_msi_info_s msi;
  struct pcie_msix_info_s msix;
  assert(pcie_capability_enumerate(NULL, config, &list) == -EINVAL);
  assert(pcie_capability_enumerate(read16, config, NULL) == -EINVAL);

  reset();
  config[6] &= ~0x10;
  assert(pcie_capability_enumerate(read16, config, &list) == -ENODEV);

  reset();
  assert(pcie_capability_enumerate(read16, config, &list) == -ENODEV);

  linked();
  assert(pcie_capability_enumerate(read16, config, &list) == 0);
  assert(list.count == 3 && list.capabilities_offset == 0x80 &&
         list.msi && list.msix && list.pci_express &&
         !list.power_management && !list.slot_id);
  assert(list.vendor == 0x1206 && list.device == 0x3483);
  assert(list.interrupt_line == 7 && list.interrupt_pin == 1);
  assert(list.types[0] == 5 && list.offsets[0] == 0x80 &&
         list.types[1] == 0x11 && list.offsets[1] == 0x90 &&
         list.types[2] == 0x10 && list.offsets[2] == 0xa0);

  assert(pcie_capability_read_msi(read16, config, &list, &msi) == 0);
  assert(msi.offset == 0x80 && msi.control == 0x1081 &&
         msi.address == 0x9af0debc56781234ull && msi.data == 0xabcd &&
         msi.enabled && !msi.masked && msi.address64);
  assert(pcie_capability_read_msix(read16, config, &list, &msix) == 0);
  assert(msix.offset == 0x90 && msix.control == 0xc005 &&
         msix.table_size == 6 && msix.table_bir_value == 0x1020 &&
         msix.pba_bir_value == 0x0040 && msix.enabled && msix.masked);

  reset();
  config[0x34] = 0x80;
  config[0x80] = 0x05; config[0x81] = 0x80;
  assert(pcie_capability_enumerate(read16, config, &list) == -EILSEQ);
  reset();
  config[0x34] = 0x81;
  assert(pcie_capability_enumerate(read16, config, &list) == -EILSEQ);
  reset();
  config[0x34] = 0x80;
  config[0x80] = 0x05; config[0x81] = 0x00;
  assert(pcie_capability_enumerate(read16, config, &list) == 0);
  reset();
  config[0x34] = 0x80;
  config[0x80] = 0x05; config[0x81] = 0x90;
  config[0x90] = 0x11; config[0x91] = 0x80;
  assert(pcie_capability_enumerate(read16, config, &list) == -EILSEQ);
  reset();
  config[0x34] = 0x80;
  fail_at = 5;
  assert(pcie_capability_enumerate(read16, config, &list) == -EIO);
  linked();
  fail_at = 10;
  assert(pcie_capability_read_msix(read16, config, &list, &msix) < 0);
  puts("PCI/PCIe capability discovery tests passed.");
  return 0;
}
