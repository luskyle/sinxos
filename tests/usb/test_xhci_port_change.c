/****************************************************************************
 * tests/usb/test_xhci_port_change.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#define main xhci_base_tests_main
#include "test_xhci.c"
#undef main

static unsigned int selected_port;
static unsigned int writes;
static unsigned int fault_mode;
static uint32_t submitted;
static uint32_t expected[6];

static uint32_t change_read(void *arg, uintptr_t address)
{
  unsigned int offset;

  (void)arg;
  offset = (unsigned int)(address - FAKE_MMIO_BASE);
  if (offset >= FAKE_SP_OFFSET &&
      offset < FAKE_SP_OFFSET + 5u * 16u &&
      (offset - FAKE_SP_OFFSET) / 16u + 1u == selected_port)
    {
      if (fault_mode == 1 || (fault_mode == 2 && writes))
        {
          return UINT32_MAX;
        }
      if (fault_mode == 3 || (fault_mode == 4 && writes))
        {
          return fake_read_reg(offset) | (1u << 3);
        }
      if (fault_mode == 5 || (fault_mode == 6 && writes))
        {
          return fake_read_reg(offset) | (1u << 20);
        }
    }
  return fake_read32(arg, address);
}

static void change_write(void *arg, uintptr_t address, uint32_t value)
{
  unsigned int offset;

  (void)arg;
  offset = (unsigned int)(address - FAKE_MMIO_BASE);
  if (offset >= FAKE_SP_OFFSET &&
      offset < FAKE_SP_OFFSET + 5u * 16u &&
      (offset - FAKE_SP_OFFSET) / 16u + 1u == selected_port)
    {
      assert((value & ((1u << 1) | (1u << 4))) == 0);
      writes++;
      submitted = value;
      if (fault_mode == 7)
        {
          return;
        }
      uint32_t current = fake_read_reg(offset);
      fake_write_reg(offset, (current & ~(0x0e00c3e0u | (0x7fu << 17))) |
                     (value & 0x0e00c3e0u) |
                     (current & ((0x7fu << 17) & ~value)));
      return;
    }
  fake_write32(arg, address, value);
}

int main(void)
{
  unsigned int cases = 0;

  for (selected_port = 1; selected_port <= 5; selected_port++)
    for (unsigned int n = 0; n < 6; n++)
      for (fault_mode = 0; fault_mode < 8; fault_mode++)
        {
          start_devices();
          xhci.io.read32 = change_read;
          xhci.io.write32 = change_write;
          writes = 0;
          submitted = 0;
          for (unsigned int p = 0; p < 5; p++)
            {
              uint32_t v = 0x01000000u | (0xbu << 25) | (2u << 14) |
                           (3u << 10) | (3u << 0) | (1u << 9);
              expected[p] = v;
              fake_write_reg(FAKE_SP_OFFSET + p * 16, v);
            }
          uint32_t change = (1u << 17) | (1u << 18);
          if (n & 2u)
            {
              change |= 1u << 21;
            }
          fake_write_reg(FAKE_SP_OFFSET + (selected_port - 1u) * 16,
                         expected[selected_port - 1u] | change);

          uint32_t observed = 0;
          int ret = xhci_port_change_read(&xhci, selected_port, &observed);
          if (fault_mode == 1 || fault_mode == 3 || fault_mode == 5)
            {
              assert(ret == -EIO && writes == 0);
            }
          else
            {
              assert(ret == 0 && observed == change && writes == 0);
              ret = xhci_port_change_clear(&xhci, selected_port,
                                           observed & (1u << 17u),
                                           &observed);
              assert(ret == (fault_mode == 2 || fault_mode == 4 || fault_mode == 6 ? -EIO :
                             fault_mode ? -EUCLEAN : 0));
              assert(writes == (fault_mode == 1 || fault_mode == 3 ? 0u : 1u));
              if (ret == 0)
                {
                  uint32_t after = fake_read_reg(
                    FAKE_SP_OFFSET + (selected_port - 1u) * 16);
                  assert((after & (1u << 17)) == 0);
                  assert((after & (change & ~(1u << 17))) ==
                         (change & ~(1u << 17)));
                  assert((submitted & 1u) == 0);
                }
            }
          assert(xhci_port_change_read(NULL, selected_port, &observed) == -EINVAL);
          assert(xhci_port_change_read(&xhci, 0, &observed) == -EINVAL);
          assert(xhci_port_change_clear(&xhci, selected_port, 0,
                                        &observed) == -EINVAL);
          xhci.io.read32 = fake_read32;
          xhci.io.write32 = fake_write32;
          assert(xhci_stop(&xhci) == 0);
          cases++;
        }

  start_bulk_root(3);
  selected_port = 1;
  writes = fault_mode = 0;
  xhci.io.read32 = change_read;
  xhci.io.write32 = change_write;
  fake_write_reg(FAKE_SP_OFFSET, 3u | (1u << 17) | (1u << 18));
  uint32_t observed = 0;
  assert(xhci_port_change_clear(&xhci, 1, 1u << 17u, &observed) == -EBUSY);
  assert(writes == 0);
  fake_write_reg(FAKE_SP_OFFSET, 3u | (1u << 17) | (1u << 20));
  assert(xhci_port_change_read(&xhci, 1, &observed) == -EIO);
  assert(writes == 0);
  printf("xHCI port change monitoring passed: %u scenarios, W1C verification, "
         "active-slot rejection and unrelated-port preservation checked.\n",
         cases + 1);
  return 0;
}
