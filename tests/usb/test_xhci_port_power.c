/****************************************************************************
 * tests/usb/test_xhci_port_power.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#define main xhci_base_tests_main
#include "test_xhci.c"
#undef main

static unsigned int selected_port;
static unsigned int writes;
static unsigned int fault;
static uint32_t submitted;

static void power_write(void *arg, uintptr_t address, uint32_t value)
{
  if (address >= FAKE_MMIO_BASE + FAKE_SP_OFFSET &&
      address < FAKE_MMIO_BASE + FAKE_SP_OFFSET + 5u * 16u)
    {
      assert(address == FAKE_MMIO_BASE + FAKE_SP_OFFSET + (selected_port - 1u) * 16u);
      assert((value & ((0x7fu << 17) | (1u << 1) | (1u << 4))) == 0);
      writes++;
      submitted = value;
      if (fault == 1) { return; }
      /* Model all PORTSC change bits; the base fixture only needs bits17..20.
       * RW1C changes and RO state survive a PP-only write.
       */
      unsigned int offset = (unsigned int)(address - FAKE_MMIO_BASE);
      uint32_t current = fake_read_reg(offset);
      fake_write_reg(offset, (current & ~(0x0e00c3e0u | (0x7fu << 17))) |
                     (current & (0x7fu << 17) & ~value) |
                     (value & 0x0e00c3e0u));
      return;
    }
  fake_write32(arg, address, value);
}

static uint32_t power_read(void *arg, uintptr_t address)
{
  if (address == FAKE_MMIO_BASE + FAKE_SP_OFFSET + (selected_port - 1u) * 16u)
    {
      if (fault == 2 || (fault == 3 && writes)) { return UINT32_MAX; }
      if (fault == 4 || (fault == 5 && writes))
        { return fake_read32(arg, address) | (1u << 3); }
      if (fault == 6 || (fault == 7 && writes))
        { return fake_read32(arg, address) | (1u << 20); }
    }
  return fake_read32(arg, address);
}

int main(void)
{
  unsigned int cases = 0;
  for (selected_port = 1; selected_port <= 5; selected_port++)
    for (unsigned int on = 0; on < 2; on++)
      for (fault = 0; fault < 8; fault++)
        {
          start_devices();
          writes = submitted = 0;
          xhci.hccparams1 |= 8u;
          xhci.io.read32 = power_read;
          xhci.io.write32 = power_write;
          uint32_t before[5];
          for (unsigned int p = 0; p < 5; p++)
            {
              before[p] = 0xa50000u | (0xbu << 25) | (2u << 14) |
                          (3u << 10) | (on ? 0 : 1u << 9) | 3u;
              /* OCC must be absent in normal input; other W1C flags stay. */
              before[p] &= ~(1u << 20);
              fake_write_reg(FAKE_SP_OFFSET + p * 16, before[p]);
            }
          uint64_t before_us = fake.elapsed_us;
          int ret = xhci_port_power(&xhci, selected_port, on);
          assert(ret == (fault ? -EIO : 0));
          assert(writes == (fault == 2 || fault == 4 || fault == 6 ? 0u : 1u));
          assert(fake.elapsed_us - before_us == (writes ? 20000u : 0u));
          for (unsigned int p = 1; p <= 5; p++)
            if (p != selected_port)
              { assert(fake_read_reg(FAKE_SP_OFFSET + (p - 1u) * 16) == before[p - 1u]); }
          if (writes)
            {
              assert(submitted == ((before[selected_port - 1u] & 0x0e00c3e0u &
                                     ~(1u << 9)) | (on ? 1u << 9 : 0)));
            }
          if (!fault)
            {
              uint32_t after = fake_read_reg(FAKE_SP_OFFSET + (selected_port - 1u) * 16);
              assert(((after >> 9) & 1u) == on);
              assert((after & (0x7fu << 17)) == (before[selected_port - 1u] & (0x7fu << 17)));
              before_us = fake.elapsed_us;
              assert(xhci_port_power(&xhci, selected_port, on) == 0 && writes == 1);
              assert(fake.elapsed_us == before_us);
            }
          xhci.io.read32 = fake_read32;
          xhci.io.write32 = fake_write32;
          assert(xhci_stop(&xhci) == 0);
          cases++;
        }
  start_bulk_root(3);
  selected_port = 1;
  writes = fault = 0;
  xhci.io.write32 = power_write;
  xhci.hccparams1 |= 8;
  fake_write_reg(FAKE_SP_OFFSET, (1u << 9) | 3u | (3u << 10));
  assert(xhci_port_power(&xhci, 1, false) == -EBUSY && !writes);
  xhci.hccparams1 &= ~8u;
  assert(xhci_port_power(&xhci, 1, false) == -ENOTSUP && !writes);
  assert(xhci_port_power(&xhci, 1, true) == 0 && !writes);
  assert(xhci_port_power(NULL, 1, true) == -EINVAL);
  assert(xhci_port_power(&xhci, 0, true) == -EINVAL);
  assert(xhci_port_power(&xhci, 6, true) == -EINVAL);
  xhci.io.write32 = fake_write32;
  assert(xhci_stop(&xhci) == 0);
  assert(xhci_port_power(&xhci, 1, true) == -ENODEV);
  printf("xHCI selected root power passed: %u scenarios, logical PP/readback, "
         "PPC/active-slot admission and unrelated-port/W1C preservation verified.\n", cases + 7);
  return 0;
}
