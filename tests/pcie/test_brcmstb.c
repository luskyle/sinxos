/****************************************************************************
 * tests/pcie/test_brcmstb.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/pci/pcie_brcmstb.h"

#define FAKE_REG_COUNT 0x10000u / 4u

struct fake_pcie_s
{
  uint32_t regs[FAKE_REG_COUNT];
  uint32_t cfg_data;
  uint32_t last_index;
  uint64_t elapsed_us;
  unsigned int index_writes;
  unsigned int reset_reads;
  bool link_after_perst;
  bool link_wait;
  bool reset_asserted;
  uint32_t msi_masked;
  uint32_t msi_sticky;
  bool msi_readback_fault;
  bool msi_status_fault;
  bool msi_fail_last_readback;
  bool msi_cleanup_fault;
  unsigned int msi_clear_writes;
};

static struct fake_pcie_s fake;

static void fake_reset(void)
{
  memset(&fake, 0, sizeof(fake));
  fake.regs[0x9210u / 4u] = 0x3u;
  fake.regs[0x4068u / 4u] = 0x80u;
  fake.regs[0x406cu / 4u] = 0x0303u;
  fake.regs[0x4204u / 4u] = 0x08000000u;
  fake.link_after_perst = true;
  fake.link_wait = true;
  fake.reset_asserted = true;
  fake.msi_masked = 0xffffffffu;
  fake.msi_clear_writes = 0;
}

static uint32_t fake_read32(void *arg, uintptr_t address)
{
  unsigned int offset;

  assert(arg == &fake);
  assert(address >= 0xfd500000u);
  offset = (unsigned int)(address - 0xfd500000u);
  assert((offset & 3u) == 0 && offset / 4u < FAKE_REG_COUNT);

  if (offset != 0x9210u && fake.reset_asserted)
    {
      fake.reset_reads++;
      return 0xdeadbeefu;
    }

  if (offset == 0x4068u && fake.link_wait && fake.elapsed_us >= 100000u)
    {
      return 0xb0u;
    }

  if (offset == 0x4500u)
    {
      return fake.regs[offset / 4u] | fake.msi_sticky;
    }

  if (offset == 0x4044u && fake.msi_readback_fault &&
      fake.regs[offset / 4u] != 0)
    {
      return 0;
    }

  if (offset == 0x404cu && fake.msi_fail_last_readback)
    {
      fake.msi_fail_last_readback = false;
      return 0;
    }

  if (offset >= 0x8000u && offset <= 0x8ffcu)
    {
      return fake.cfg_data;
    }

  return fake.regs[offset / 4u];
}

static void fake_write32(void *arg, uintptr_t address, uint32_t value)
{
  unsigned int offset;

  assert(arg == &fake);
  assert(address >= 0xfd500000u);
  offset = (unsigned int)(address - 0xfd500000u);
  assert((offset & 3u) == 0 && offset / 4u < FAKE_REG_COUNT);

  if (offset != 0x9210u && fake.reset_asserted)
    {
      assert(0);
    }

  if (offset == 0x9210u)
    {
      fake.regs[offset / 4u] = value;
      fake.reset_asserted = (value & 2u) != 0;
      if (!fake.reset_asserted && (value & 1u) == 0)
        {
          fake.elapsed_us = 0;
        }

      return;
    }

  if (offset == 0x9000u)
    {
      fake.last_index = value;
      fake.index_writes++;
      return;
    }

  if (offset == 0x4508u)
    {
      fake.regs[0x4500u / 4u] &= ~value;
      fake.msi_clear_writes++;
      if (fake.msi_status_fault)
        {
          fake.regs[0x4500u / 4u] = 1u;
        }

      if (fake.msi_cleanup_fault && fake.msi_clear_writes == 2)
        {
          fake.regs[0x4500u / 4u] = 0x80u;
        }

      return;
    }

  if (offset == 0x4510u)
    {
      fake.msi_masked |= value;
      return;
    }

  if (offset == 0x4514u)
    {
      fake.msi_masked &= ~value;
      return;
    }

  if (offset >= 0x8000u && offset <= 0x8ffcu)
    {
      assert(fake.last_index == 0x00100000u);
      fake.cfg_data = value;
      return;
    }

  fake.regs[offset / 4u] = value;
}

static void fake_delay_us(void *arg, unsigned int microseconds)
{
  assert(arg == &fake);
  fake.elapsed_us += microseconds;
}

static void init_driver(struct pcie_brcmstb_s *pcie, unsigned int *delay_calls)
{
  static const struct pcie_brcmstb_io_s io =
  {
    .read32 = fake_read32,
    .write32 = fake_write32,
    .delay_us = fake_delay_us,
    .arg = &fake,
  };
  int ret;

  (void)delay_calls;
  fake_reset();
  ret = pcie_brcmstb_initialize(pcie, 0xfd500000u, 0x9310u, &io,
                                0x600000000ull, 0x80000000ull,
                                0x80000000ull,
                                0, 0x400000000ull, 0xc0000000ull);
  assert(ret == 0);
  assert(fake.reset_reads == 0);
  assert(!fake.reset_asserted);
  assert(pcie_brcmstb_link_up(pcie));
  assert(pcie->revision == 0x0303u);
  assert(pcie->status == 0xb0u);
  assert((fake.regs[0x9210u / 4u] & 3u) == 0);
  assert(fake.regs[0x4008u / 4u] == 0x88003480u);
  assert(fake.regs[0x402cu / 4u] == 0);
  assert(fake.regs[0x4030u / 4u] == 0);
  assert(fake.regs[0x4034u / 4u] == 0x11u);
  assert(fake.regs[0x4038u / 4u] == 0x4u);
  assert(fake.regs[0x403cu / 4u] == 0);
  assert(fake.regs[0x4040u / 4u] == 0);
  assert(fake.regs[0x400cu / 4u] == 0x80000000u);
  assert(fake.regs[0x4010u / 4u] == 0);
  assert(fake.regs[0x4070u / 4u] == 0x7ff00000u);
  assert(fake.regs[0x4080u / 4u] == 6u);
  assert(fake.regs[0x4084u / 4u] == 6u);
  assert((fake.regs[0x043cu / 4u] & 0xffffffu) == 0x060400u);
  assert((fake.regs[0x04dcu / 4u] & 0xc00u) == 0xc00u);
  assert((fake.regs[0x0188u / 4u] & 0xcu) == 0);
  assert((fake.regs[0x4204u / 4u] & (1u << 27)) == 0);
  assert((fake.regs[0x4204u / 4u] & (1u << 21)) != 0);
  assert((fake.regs[0x4204u / 4u] & (1u << 1)) == 0);
  assert(fake.regs[0x9208u / 4u] == 216u * 4000000u);
}

static void check_config_access(struct pcie_brcmstb_s *pcie)
{
  uint32_t value = 0;

  fake.regs[0] = 0x271114e4u;
  fake.cfg_data = 0x11063483u;

  assert(pcie_brcmstb_read_cfg32(pcie, 0, 0, 0, &value) == 0);
  assert(value == 0x271114e4u);
  assert(fake.index_writes == 0);

  assert(pcie_brcmstb_configure_bridge(pcie, 1, 1) == 0);
  assert((fake.regs[0x04u / 4u] & 0x6u) == 0x6u);
  assert(fake.regs[0x18u / 4u] == 0x00010100u);
  assert(fake.regs[0x20u / 4u] == 0xfff08000u);
  assert(fake.regs[0x24u / 4u] == 0x0001fff1u);
  assert(pcie_brcmstb_configure_bridge(pcie, 0, 1) == -EINVAL);
  assert(pcie_brcmstb_configure_bridge(pcie, 2, 1) == -EINVAL);

  assert(pcie_brcmstb_read_cfg32(pcie, 1, 0, 0, &value) == 0);
  assert(fake.index_writes == 1);
  assert(fake.last_index == 0x00100000u);
  assert(value == 0x11063483u);

  assert(pcie_brcmstb_write_cfg32(pcie, 1, 0, 0x10, 0x60000000u) == 0);
  assert(fake.last_index == 0x00100000u);
  assert(fake.cfg_data == 0x60000000u);

  fake.cfg_data = 0;
  assert(pcie_brcmstb_write_cfg32(pcie, 0, 0, 0x04, 0x6u) == 0);
  assert(fake.regs[0x04u / 4u] == 0x6u);

  assert(pcie_brcmstb_read_cfg32(pcie, 1, 0, 0x0fe, &value) == -EINVAL);
  assert(pcie_brcmstb_read_cfg32(pcie, 1, 0, 0x1000, &value) == -EINVAL);
  assert(pcie_brcmstb_read_cfg32(pcie, 1, 0, 0x304, &value) == 0);
  uint16_t half = 0;
  assert(pcie_brcmstb_read_cfg16(pcie, 1, 0, 2, &half) == 0);
  assert(half == 0x1106 || half == 0);
  fake.cfg_data = 0x12345678u;
  assert(pcie_brcmstb_write_cfg16(pcie, 1, 0, 0x0a, 0xabcd) == 0);
  assert(fake.cfg_data == 0xabcd5678u);
  fake.cfg_data = 0x12345678u;
  assert(pcie_brcmstb_write_cfg16(pcie, 1, 0, 0x08, 0xabcd) == 0);
  assert(fake.cfg_data == 0x1234abcdu);
  assert(pcie_brcmstb_read_cfg16(pcie, 1, 0, 1, &half) == -EINVAL);
  assert(pcie_brcmstb_read_cfg16(pcie, 1, 0, 0, NULL) == -EINVAL);
  assert(pcie_brcmstb_read_cfg32(pcie, 0, 1, 0, &value) == -EINVAL);
  assert(pcie_brcmstb_read_cfg32(pcie, 1, 0, 0, NULL) == -EINVAL);
  assert(pcie_brcmstb_read_cfg32(pcie, 0x100, 0, 0, &value) == -EINVAL);

  assert(pcie_brcmstb_read32(pcie, 0x4068u) == 0xb0u);
  assert(pcie_brcmstb_read32(pcie, 0x9310u) == UINT32_MAX);
  assert(pcie_brcmstb_write32(pcie, 0x9310u, 0) == -EINVAL);
  assert(pcie_brcmstb_write32(pcie, 0x930cu, 0) == 0);
}

static void check_initial_validation(void)
{
  static const struct pcie_brcmstb_io_s io =
  {
    .read32 = fake_read32,
    .write32 = fake_write32,
    .delay_us = fake_delay_us,
    .arg = &fake,
  };
  struct pcie_brcmstb_s pcie;

  fake_reset();
  assert(pcie_brcmstb_initialize(NULL, 0xfd500000u, 0x9310u, &io,
                                 0x600000000ull, 0x80000000ull,
                                 0x80000000ull, 0, 0x400000000ull,
                                 0xc0000000ull) == -EINVAL);
  assert(pcie_brcmstb_initialize(&pcie, 0xfd500000u, 0x9210u, &io,
                                 0x600000000ull, 0x80000000ull,
                                 0x80000000ull, 0, 0x400000000ull,
                                 0xc0000000ull) == -EINVAL);
  assert(pcie_brcmstb_initialize(&pcie, 0xfd500000u, 0x9310u, &io,
                                 0x600000800ull, 0x80000000ull,
                                 0x80000000ull, 0, 0x400000000ull,
                                 0xc0000000ull) == -EINVAL);
  assert(pcie_brcmstb_initialize(&pcie, 0xfd500000u, 0x9310u, &io,
                                 0x600000000ull, 0x80000000ull,
                                 0x80000000ull, 1, 0x400000000ull,
                                 0xc0000000ull) == -EINVAL);
  assert(pcie_brcmstb_initialize(&pcie, 0xfd500000u, 0x9310u, &io,
                                 0x600000000ull, 0x80000000ull,
                                 0x80000000ull, 0, 0x400001000ull,
                                 0xc0000000ull) == -EINVAL);
  assert(pcie_brcmstb_initialize(&pcie, 0xfd500000u, 0x9310u, &io,
                                 0x600000000ull, 0x80000000ull,
                                 0x80000000ull, 0, 0x2c0000000ull,
                                 0xc0000000ull) == -EINVAL);
}

static void check_link_timeout(void)
{
  static const struct pcie_brcmstb_io_s io =
  {
    .read32 = fake_read32,
    .write32 = fake_write32,
    .delay_us = fake_delay_us,
    .arg = &fake,
  };
  struct pcie_brcmstb_s pcie;
  uint32_t value = 0;

  fake_reset();
  fake.link_wait = false;
  assert(pcie_brcmstb_initialize(&pcie, 0xfd500000u, 0x9310u, &io,
                                 0x600000000ull, 0x80000000ull,
                                 0x80000000ull, 0, 0x400000000ull,
                                 0xc0000000ull) == -ETIMEDOUT);
  assert(!pcie_brcmstb_link_up(&pcie));
  assert(pcie.status == 0x80u);
  assert(pcie_brcmstb_configure_bridge(&pcie, 1, 1) == -ENODEV);
  assert(pcie_brcmstb_read_cfg32(&pcie, 1, 0, 0, &value) == -ENODEV);
  fake.regs[0] = 0x12345678u;
  assert(pcie_brcmstb_read_cfg32(&pcie, 0, 0, 0, &value) == 0);
  assert(value == 0x12345678u);
}

static void check_msi_configuration(void)
{
  struct pcie_brcmstb_s pcie;
  uint32_t observed = 0;

  memset(&pcie, 0, sizeof(pcie));
  assert(pcie_brcmstb_msi_mask(&pcie, 1u, &observed) == -EINVAL);

  init_driver(&pcie, NULL);
  fake.msi_masked = 0;
  fake.regs[0x4500u / 4u] = 0x80000000u;
  assert(pcie_brcmstb_msi_initialize(&pcie) == 0);
  assert(pcie.msi_ready && pcie.msi_receiver_enabled);
  assert(fake.msi_masked == 0xffffffffu);
  assert(pcie.msi_target_lo == 0xfffffffdull);
  assert(fake.regs[0x4044u / 4u] == pcie.msi_target_lo);
  assert(fake.regs[0x4048u / 4u] == 0);
  assert(fake.regs[0x404cu / 4u] == 0xffe06540u);
  assert(fake.regs[0x4500u / 4u] == 0);
  assert(pcie_brcmstb_msi_mask(&pcie, 0x20u, &observed) == 0);
  assert(observed == 0 && fake.msi_masked == 0xffffffffu);
  assert(pcie_brcmstb_msi_mask(&pcie, 0, &observed) == -EINVAL);
  assert(pcie_brcmstb_msi_mask(NULL, 1, &observed) == -EINVAL);
  assert(pcie_brcmstb_msi_mask(&pcie, 1, NULL) == -EINVAL);
  assert(pcie_brcmstb_msi_mask(&pcie, 0xffffffffu, &observed) == 0);

  init_driver(&pcie, NULL);
  pcie.inbound_pci = 0x100000000ull;
  pcie.inbound_size = 0x100000000ull;
  assert(pcie_brcmstb_msi_initialize(&pcie) == 0);
  assert(pcie.msi_target_lo == 0xfffffffdull &&
         pcie.msi_target_hi == 0x0u);

  init_driver(&pcie, NULL);
  pcie.inbound_pci = 0;
  pcie.inbound_size = 0xc0000000ull;
  assert(pcie_brcmstb_msi_initialize(&pcie) == 0);
  assert(pcie.msi_target_lo == 0xfffffffdull &&
         pcie.msi_target_hi == 0xfu);

  init_driver(&pcie, NULL);
  fake.msi_readback_fault = true;
  assert(pcie_brcmstb_msi_initialize(&pcie) == -EIO);
  assert(!pcie.msi_ready && !pcie.msi_receiver_enabled);
  assert(fake.msi_masked == 0xffffffffu);
  assert(fake.regs[0x4044u / 4u] == 0);

  init_driver(&pcie, NULL);
  fake.msi_fail_last_readback = true;
  assert(pcie_brcmstb_msi_initialize(&pcie) == -EIO);
  assert(!pcie.msi_ready && !pcie.msi_receiver_enabled);
  assert(fake.msi_masked == 0xffffffffu);
  assert(fake.regs[0x4044u / 4u] == 0);

  init_driver(&pcie, NULL);
  fake.msi_readback_fault = true;
  fake.msi_cleanup_fault = true;
  assert(pcie_brcmstb_msi_initialize(&pcie) == -EUCLEAN);
  assert(!pcie.msi_ready && !pcie.msi_receiver_enabled);
  assert(fake.msi_masked == 0xffffffffu);
  assert(fake.regs[0x4044u / 4u] == 0);

  init_driver(&pcie, NULL);
  assert(pcie_brcmstb_msi_initialize(&pcie) == 0);
  fake.msi_status_fault = true;
  assert(pcie_brcmstb_msi_mask(&pcie, 1u, &observed) == -EIO);
  assert(observed == 1u && !pcie.msi_ready &&
         !pcie.msi_receiver_enabled);

  init_driver(&pcie, NULL);
  pcie.revision = 0x0200u;
  assert(pcie_brcmstb_msi_initialize(&pcie) == -ENOTSUP);
}

static void check_msi_endpoint_binding(void)
{
  struct pcie_brcmstb_s pcie;
  struct pcie_brcmstb_msi_s msi;

  init_driver(&pcie, NULL);
  memset(&msi, 0, sizeof(msi));
  fake.cfg_data = 0x00000005u;
  assert(pcie_brcmstb_msi_initialize(&pcie) == 0);
  assert(pcie_brcmstb_msi_endpoint_initialize(&msi, &pcie, 1, 0, 0x80) == 0);
  assert(msi.identity == &msi && msi.pcie == &pcie &&
         msi.endpoint.identity == &msi.endpoint && msi.endpoint.ready);
  assert(pcie_brcmstb_msi_endpoint_initialize(&msi, &pcie, 1, 0, 0x80) == -EINVAL);
  memset(&msi, 0, sizeof(msi));
  pcie.msi_ready = false;
  assert(pcie_brcmstb_msi_endpoint_initialize(&msi, &pcie, 1, 0, 0x80) == -EINVAL);
  assert(msi.identity == NULL);
  pcie.msi_ready = true;
  pcie.msi_receiver_enabled = true;
  assert(pcie_brcmstb_msi_endpoint_initialize(&msi, &pcie, 0x100, 0, 0x80) == -EINVAL);
}

int main(void)
{
  struct pcie_brcmstb_s pcie;
  unsigned int delays = 0;

  init_driver(&pcie, &delays);
  check_config_access(&pcie);
  check_initial_validation();
  check_link_timeout();
  check_msi_configuration();
  check_msi_endpoint_binding();
  puts("BCM2711 PCIe host controller tests passed.");
  return 0;
}
