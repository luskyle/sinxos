/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pcie.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#ifdef CONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST
#include <arch/chip/chip.h>
#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/libs/fdt.h"
#include "drivers/pci/pcie_brcmstb.h"
#include "drivers/pci/pcie_intx_state.h"
#include "drivers/reset/firmware_reset.h"
#include "drivers/watchdog/bcm2835_pm_wdt.h"
#include "raspi4b_pcie_internal.h"
#include "raspi4b_xhci_owner.h"
#ifdef CONFIG_RASPI4B_PCIE_MSI_BOARD
#include "raspi4b_pcie_msi.h"
#endif

#include "raspi4b_mailbox.h"
#endif
#include "raspi4b_pcie.h"

#ifdef CONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST
struct raspi4b_pcie_cfg16_context_s
{
  const struct pcie_brcmstb_s *pcie;
  unsigned int bus;
  unsigned int devfn;
};

static int raspi4b_pcie_cfg16_read(void *context, unsigned int offset,
                                   uint16_t *value)
{
  struct raspi4b_pcie_cfg16_context_s *ctx = context;
  return pcie_brcmstb_read_cfg16(ctx->pcie, ctx->bus, ctx->devfn,
                                 offset, value);
}
#endif

static unsigned long long pcie_read_cells(const unsigned char *data,
                                           unsigned int count)
{
  unsigned long long value = 0;
  unsigned int i;

  for (i = 0; i < count * 4; i++)
    {
      value = (value << 8) | data[i];
    }

  return value;
}

static int pcie_parent_translate(const void *fdt, int parent,
                                 const char *property,
                                 unsigned long long start,
                                 unsigned long long size,
                                 unsigned long long *result)
{
  const unsigned char *ranges;
  unsigned long long end;
  unsigned long long translated = 0;
  int length;
  int offset;
  int matches = 0;

  if (size == 0 || size - 1 > ~0ULL - start)
    {
      return -EINVAL;
    }

  end = start + size - 1;
  ranges = dtb_property(fdt, parent, property, &length);
  if (ranges == NULL || length <= 0 || length % 24 != 0)
    {
      return -EINVAL;
    }

  for (offset = 0; offset < length; offset += 24)
    {
      unsigned long long child = pcie_read_cells(ranges + offset, 2);
      unsigned long long cpu = pcie_read_cells(ranges + offset + 8, 2);
      unsigned long long span = pcie_read_cells(ranges + offset + 16, 2);
      unsigned long long window_end;

      if (span == 0 || span - 1 > ~0ULL - child ||
          span - 1 > ~0ULL - cpu)
        {
          return -EINVAL;
        }

      window_end = child + span - 1;
      if (start > window_end || end < child)
        {
          continue;
        }

      if (matches || start < child || end > window_end)
        {
          return -ERANGE;
        }

      translated = cpu + (start - child);
      matches++;
    }

  if (matches != 1)
    {
      return -ERANGE;
    }

  *result = translated;
  return 0;
}

static int pcie_window(const void *fdt, int node, int parent,
                       const char *property, unsigned long long *pci,
                       unsigned long long *cpu, unsigned long long *size)
{
  const unsigned char *entry;
  unsigned long long pci_start;
  unsigned long long parent_start;
  unsigned long long length_value;
  unsigned long long cpu_start;
  int length;
  int ret;

  entry = dtb_property(fdt, node, property, &length);
  if (entry == NULL || length != 28 ||
      pcie_read_cells(entry, 1) != 0x02000000)
    {
      return -ENOTSUP;
    }

  pci_start = pcie_read_cells(entry + 4, 2);
  parent_start = pcie_read_cells(entry + 12, 2);
  length_value = pcie_read_cells(entry + 20, 2);
  if (length_value == 0 || length_value - 1 > ~0ULL - pci_start)
    {
      return -EINVAL;
    }

  ret = pcie_parent_translate(fdt, parent, property, parent_start,
                              length_value, &cpu_start);
  if (ret < 0)
    {
      return ret;
    }

  *pci = pci_start;
  *cpu = cpu_start;
  *size = length_value;
  return 0;
}

int raspi4b_pcie_resources(const void *fdt, unsigned int fdt_size,
                            struct raspi4b_pcie_resources_s *resources)
{
  struct raspi4b_pcie_resources_s result;
  unsigned long long extra_address;
  unsigned long long extra_size;
  unsigned int extra_irq;
  unsigned int extra_flags;
  int node;
  int scb;
  int simple;
  int current;
  int length;
  int ret;

  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }

  node = dtb_next_compatible(fdt, -1, "brcm,bcm2711-pcie");
  scb = dtb_path_offset(fdt, "/scb");
  if (node < 0 || scb < 0 || dtb_parent(fdt, node) != scb ||
      dtb_parent(fdt, scb) != 0 ||
      dtb_next_compatible(fdt, node, "brcm,bcm2711-pcie") != DTB_ERR_NOTFOUND ||
      dtb_node_available_recursive(fdt, node) != 1 ||
      dtb_address_cells(fdt, 0) != 2 || dtb_address_cells(fdt, scb) != 2 ||
      dtb_size_cells(fdt, scb) != 2 || dtb_address_cells(fdt, node) != 3 ||
      dtb_size_cells(fdt, node) != 2 ||
      dtb_translate_reg(fdt, node, 0, &result.address, &result.size) < 0 ||
      dtb_reg(fdt, node, 1, &extra_address, &extra_size) != DTB_ERR_NOTFOUND ||
      result.address != 0xfd500000 || result.size != 0x9310 ||
      dtb_gicv2_interrupt(fdt, node, 0, &result.irq[0],
                          &result.irq_flags[0]) < 0 ||
      dtb_gicv2_interrupt(fdt, node, 1, &result.irq[1],
                          &result.irq_flags[1]) < 0 ||
      dtb_gicv2_interrupt(fdt, node, 2, &extra_irq, &extra_flags) !=
        DTB_ERR_NOTFOUND ||
      result.irq[0] == result.irq[1])
    {
      return -ENODEV;
    }

  simple = -1;
  while ((simple = dtb_next_compatible(fdt, simple, "simple-bus")) >= 0 &&
         simple != scb)
    {
    }

  if (simple != scb)
    {
      return -ENOTSUP;
    }

  for (current = node; current >= 0; current = dtb_parent(fdt, current))
    {
      if (dtb_property(fdt, current, "iommus", &length) != NULL ||
          length != DTB_ERR_NOTFOUND ||
          dtb_property(fdt, current, "iommu-map", &length) != NULL ||
          length != DTB_ERR_NOTFOUND)
        {
          return -ENOTSUP;
        }

      if (current == 0)
        {
          break;
        }
    }

  ret = pcie_window(fdt, node, scb, "ranges", &result.pci_address,
                    &result.cpu_address, &result.window_size);
  if (ret < 0)
    {
      return ret;
    }

  ret = pcie_window(fdt, node, scb, "dma-ranges", &result.dma_address,
                    &result.dma_cpu_address, &result.dma_size);
  if (ret < 0)
    {
      return ret;
    }

  {
    const unsigned char *names;
    const unsigned char *parent;
    const unsigned char *controller;
    int names_length;
    int parent_length;
    int controller_length;

    names = dtb_property(fdt, node, "interrupt-names", &names_length);
    parent = dtb_property(fdt, node, "msi-parent", &parent_length);
    controller = dtb_property(fdt, node, "msi-controller",
                              &controller_length);
    if (names == NULL || names_length != 9 ||
        memcmp(names, "pcie\0msi", 9) != 0 ||
        parent == NULL || parent_length != 4 ||
        dtb_phandle_node(fdt,
          ((uint32_t)parent[0] << 24) | ((uint32_t)parent[1] << 16) |
          ((uint32_t)parent[2] << 8) | parent[3]) != node ||
        controller == NULL || controller_length != 0)
      {
        return -ENODEV;
      }

    result.msi_controller = true;
  }

  *resources = result;
  return 0;
}


#ifdef CONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST

#define PCIE_PM_BASE              (CONFIG_DEVICEIO_BASEADDR + 0x100000u)
#define PCIE_PM_SIZE              0x114u
#define PCIE_WDT_TIMEOUT_SECONDS  15u
#define PCIE_BRIDGE_BUS           1u
#define PCIE_BRIDGE_DEVFN         0u

#ifdef CONFIG_RASPI4B_PCIE_MSI_BOARD
static int raspi4b_pcie_msi_probe_handler(void *context,
                                          unsigned int vector)
{
  (void)context;
  (void)vector;
  return 0;
}
#endif

static uint32_t raspi4b_pcie_io_read32(void *arg, uintptr_t address)
{
  (void)arg;
  return getreg32((unsigned long)address);
}

static void raspi4b_pcie_io_write32(void *arg, uintptr_t address,
                                    uint32_t value)
{
  (void)arg;
  putreg32(value, (unsigned long)address);
}

static void raspi4b_pcie_io_delay_us(void *arg, unsigned int microseconds)
{
  (void)arg;
  up_udelay(microseconds);
}

static uint64_t raspi4b_pcie_walk_pte(uint64_t address)
{
  uint64_t table = read_sysreg(ttbr0_el1) & 0x0000fffffffff000ull;
  unsigned int level;

  for (level = 0; level <= 3u; level++)
    {
      unsigned int shift = 39u - level * 9u;
      unsigned int index = (unsigned int)((address >> shift) & 0x1ffu);
      uint64_t entry;

      if (table == 0)
        {
          return 0;
        }

      entry = ((volatile uint64_t *)table)[index];
      if (level == 3u || (entry & 3u) != 3u)
        {
          return entry;
        }

      table = entry & 0x0000fffffffff000ull;
    }

  return 0;
}

int raspi4b_pcie_bringup_owned(
  struct raspi4b_pcie_bringup_result_s *result)
{
  static const struct pcie_brcmstb_io_s io =
  {
    .read32 = raspi4b_pcie_io_read32,
    .write32 = raspi4b_pcie_io_write32,
    .delay_us = raspi4b_pcie_io_delay_us,
    .arg = NULL,
  };
  struct raspi4b_pcie_resources_s resources;
  struct raspi4b_pcie_bringup_result_s local;
  struct pcie_brcmstb_s pcie;
  struct bcm2835_pm_wdt_s wdt;
  struct firmware_reset_s firmware_reset;
  uintptr_t mailbox_base;
  uint32_t mailbox_bus_address;
  uint32_t value;
  uint32_t bar0_before;
  uint32_t bar1_before = 0;
  uint32_t bar1_assigned;
  unsigned int stage = 1;
  unsigned int msi_offset = 0;
  unsigned int i;
  int stop_ret;
  bool wdt_started = false;
  int ret;

  if (result == NULL)
    {
      return -EINVAL;
    }

  if (!raspi4b_xhci_owner_held()) { return -EPERM; }
  memset(&local, 0, sizeof(local));
  memset(&pcie, 0, sizeof(pcie));

  ret = raspi4b_pcie_resources(fdt_get(), fdt_get_size(), &resources);
  if (ret < 0)
    {
      goto out;
    }

  if (resources.address != RASPI4B_PCIE_MMIO_BASE ||
      resources.size > RASPI4B_PCIE_MMIO_SIZE ||
      resources.cpu_address != RASPI4B_PCIE_CPU_WINDOW_BASE ||
      resources.window_size < RASPI4B_PCIE_CPU_WINDOW_SIZE)
    {
      ret = -EINVAL;
      goto out;
    }

  ret = bcm2835_pm_wdt_initialize(&wdt, PCIE_PM_BASE, PCIE_PM_SIZE);
  if (ret < 0)
    {
      goto out;
    }

  stage = 2;
  ret = bcm2835_pm_wdt_start(&wdt, PCIE_WDT_TIMEOUT_SECONDS);
  if (ret < 0)
    {
      goto out;
    }

  wdt_started = true;
  {
    const char *marker = "PCIEGUARD ARMED timeout_ms=15000\n";

    while (*marker != '\0')
      {
        up_putc(*marker++);
      }
  }

  stage = 3;
  ret = pcie_brcmstb_initialize(&pcie, (uintptr_t)resources.address,
                                (size_t)resources.size, &io,
                                resources.cpu_address, resources.pci_address,
                                resources.window_size,
                                resources.dma_cpu_address,
                                resources.dma_address, resources.dma_size);
  local.link_up = pcie_brcmstb_link_up(&pcie);
  local.revision = pcie.revision;
  local.status = pcie.status;
  local.misc_ctrl = pcie.misc_ctrl;
  local.sw_init = pcie.sw_init;
  local.hard_debug = pcie.hard_debug;
  if (ret < 0)
    {
      goto out;
    }

  {
    int node = dtb_next_compatible(fdt_get(), -1, "brcm,bcm2711-pcie");
    int length;
    const unsigned char *ssc;

    ssc = node >= 0 ?
          dtb_property(fdt_get(), node, "brcm,enable-ssc", &length) :
          NULL;
    if (ssc != NULL)
      {
        ret = pcie_brcmstb_enable_ssc(&pcie);
        if (ret < 0)
          {
            goto out;
          }
      }
  }

  stage = 4;
  ret = pcie_brcmstb_configure_bridge(&pcie, PCIE_BRIDGE_BUS,
                                      PCIE_BRIDGE_BUS);
  if (ret < 0)
    {
      goto out;
    }

  ret = raspi4b_mailbox_initialize(&mailbox_base, &mailbox_bus_address);
  if (ret == 0)
    {
      ret = firmware_reset_initialize(&firmware_reset, mailbox_base,
                                      mailbox_bus_address);
    }

  if (ret == 0)
    {
      ret = firmware_reset_assert(&firmware_reset, FIRMWARE_RESET_ID_USB);
    }

  local.reset_error = ret;
  local.firmware_reset_done = ret == 0;
  if (ret < 0)
    {
      goto out;
    }

  up_udelay(1000u);
  ret = pcie_brcmstb_read_cfg32(&pcie, 0, 0, 0x18u, &value);
  if (ret == 0)
    {
      local.bridge_bus = value;
      ret = pcie_brcmstb_read_cfg32(&pcie, 0, 0, 0x20u, &value);
    }

  if (ret == 0)
    {
      local.bridge_mem = value;
    }
  else
    {
      goto out;
    }

  stage = 5;

  ret = pcie_brcmstb_read_cfg32(&pcie, 0, 0, 0, &value);
  if (ret < 0)
    {
      goto out;
    }

  local.rc_id = value;
  ret = pcie_brcmstb_read_cfg32(&pcie, 0, 0, 0x08u, &value);
  if (ret < 0)
    {
      goto out;
    }

  local.rc_class = value;

  for (i = 0; i < 20u; i++)
    {
      ret = pcie_brcmstb_read_cfg32(&pcie, PCIE_BRIDGE_BUS,
                                    PCIE_BRIDGE_DEVFN, 0, &value);
      if (ret < 0)
        {
          goto out;
        }

      if ((value & 0xffffu) != 0xffffu)
        {
          break;
        }

      up_udelay(5000u);
    }

  local.dev_id = value;
  if ((value & 0xffffu) == 0xffffu)
    {
      ret = -ENODEV;
      goto out;
    }

  ret = pcie_brcmstb_read_cfg32(&pcie, PCIE_BRIDGE_BUS,
                                PCIE_BRIDGE_DEVFN, 0x08u, &value);
  if (ret < 0)
    {
      goto out;
    }

  local.dev_class = value;
  stage = 6;

  {
    struct pcie_capability_list_s capabilities;
    struct raspi4b_pcie_cfg16_context_s cfg =
      { &pcie, PCIE_BRIDGE_BUS, PCIE_BRIDGE_DEVFN };
    struct pcie_intx_state_s intx;
    ret = pcie_capability_enumerate(raspi4b_pcie_cfg16_read, &cfg,
                                    &capabilities);
    local.capability_error = ret < 0 ? (uint32_t)-ret : 0;
    if (ret == 0)
      {
        local.capability_count = capabilities.count;
        local.capability_msi = capabilities.msi;
        local.capability_msix = capabilities.msix;
        local.capability_pcie = capabilities.pci_express;
        local.capability_interrupt_line = capabilities.interrupt_line;
        local.capability_interrupt_pin = capabilities.interrupt_pin;
        for (unsigned int capability = 0;
             capability < capabilities.count; capability++)
          {
            if (capabilities.types[capability] == 0x05u)
              {
                msi_offset = capabilities.offsets[capability];
                break;
              }
          }
        ret = pcie_intx_state_initialize(&intx, raspi4b_pcie_cfg16_read,
                                         NULL, &cfg, &capabilities);
        local.intx_error = ret < 0 ? (uint32_t)-ret : 0;
        local.intx_ready = ret == 0 ? 1u : 0u;
      }
    ret = 0;
  }

  if (resources.msi_controller)
    {
      uint32_t observed = 0;

      ret = pcie_brcmstb_msi_initialize(&pcie);
      local.msi_error = ret < 0 ? (uint32_t)-ret : 0;
      local.msi_receiver_enabled =
        pcie.msi_receiver_enabled ? 1u : 0u;
      local.msi_target_lo = pcie.msi_target_lo;
      local.msi_target_hi = pcie.msi_target_hi;
      local.msi_data = pcie.msi_data;
      if (ret == 0)
        {
          ret = pcie_brcmstb_msi_mask(&pcie, UINT32_MAX, &observed);
          local.msi_status = observed;
          local.msi_error = ret < 0 ? (uint32_t)-ret : 0;
        }

      ret = 0;
    }

#ifdef CONFIG_RASPI4B_PCIE_MSI_BOARD
  if (msi_offset != 0)
    {
      struct raspi4b_pcie_msi_board_s board;
      int board_ret;

      /* Constructing the session binds the device endpoint and reserves a
       * vector, so it must run only after the controller MSI receiver has
       * been initialized, enabled and masked. The adapter is closed again
       * immediately; this diagnostic path does not start an MSI vector.
       * If receiver initialization failed, the adapter initialization
       * rejects the unready receiver without touching hardware and reports
       * that error in msi_board_error.
       */

      memset(&board, 0, sizeof(board));
      board_ret = raspi4b_pcie_msi_board_initialize(
        &board, &pcie, fdt_get(), fdt_get_size(), PCIE_BRIDGE_BUS,
        PCIE_BRIDGE_DEVFN, msi_offset, 0, raspi4b_pcie_msi_probe_handler,
        NULL);
      local.msi_board_error = board_ret;
      local.msi_board_ready = board_ret == 0 && board.ready ? 1u : 0u;
      local.msi_board_irq = board.gic_irq;
      local.msi_board_vector = board.session.vector;
      if (board_ret == 0)
        {
          board_ret = raspi4b_pcie_msi_board_close(&board);
          if (board_ret < 0)
            {
              local.msi_board_error = board_ret;
            }
        }
    }
#endif

  ret = pcie_brcmstb_read_cfg32(&pcie, PCIE_BRIDGE_BUS,
                                PCIE_BRIDGE_DEVFN, 0x10u, &value);
  if (ret < 0)
    {
      goto out;
    }

  local.dev_bar0_before = value;
  bar0_before = value;
  if ((bar0_before & 0x6u) == 0x4u)
    {
      ret = pcie_brcmstb_read_cfg32(&pcie, PCIE_BRIDGE_BUS,
                                    PCIE_BRIDGE_DEVFN, 0x14u, &bar1_before);
      if (ret < 0)
        {
          goto out;
        }
    }

  ret = pcie_brcmstb_write_cfg32(&pcie, PCIE_BRIDGE_BUS,
                                 PCIE_BRIDGE_DEVFN, 0x10u, 0xffffffffu);
  if (ret < 0)
    {
      goto out;
    }

  ret = pcie_brcmstb_read_cfg32(&pcie, PCIE_BRIDGE_BUS,
                                PCIE_BRIDGE_DEVFN, 0x10u, &value);
  if (ret < 0)
    {
      goto out;
    }

  local.dev_bar0_mask = value;
  ret = pcie_brcmstb_write_cfg32(&pcie, PCIE_BRIDGE_BUS,
                                 PCIE_BRIDGE_DEVFN, 0x10u, bar0_before);
  if (ret < 0)
    {
      goto out;
    }

  if ((bar0_before & 0x1u) != 0 || value == 0xffffffffu)
    {
      ret = (bar0_before & 0x1u) != 0 ? -ENOTSUP : -EIO;
      goto out;
    }

  local.dev_bar0_size = (~(value & ~0xfu)) + 1u;
  if (local.dev_bar0_size == 0 ||
      resources.pci_address != 0x80000000ull ||
      local.dev_bar0_size > resources.window_size)
    {
      ret = -EINVAL;
      goto out;
    }

  ret = pcie_brcmstb_write_cfg32(&pcie, PCIE_BRIDGE_BUS,
                                 PCIE_BRIDGE_DEVFN, 0x10u, 0x80000000u);
  if (ret < 0)
    {
      goto out;
    }

  if ((bar0_before & 0x6u) == 0x4u)
    {
      ret = pcie_brcmstb_write_cfg32(&pcie, PCIE_BRIDGE_BUS,
                                     PCIE_BRIDGE_DEVFN, 0x14u, 0);
      if (ret < 0)
        {
          goto out;
        }
    }

  ret = pcie_brcmstb_read_cfg32(&pcie, PCIE_BRIDGE_BUS,
                                PCIE_BRIDGE_DEVFN, 0x10u, &value);
  if (ret < 0)
    {
      goto out;
    }

  local.dev_bar0_assigned = value;
  if ((value & ~0xfu) != 0x80000000u ||
      (value & 0x6u) != (bar0_before & 0x6u))
    {
      ret = -EIO;
      goto out;
    }

  if ((bar0_before & 0x6u) == 0x4u)
    {
      ret = pcie_brcmstb_read_cfg32(&pcie, PCIE_BRIDGE_BUS,
                                    PCIE_BRIDGE_DEVFN, 0x14u,
                                    &bar1_assigned);
      if (ret < 0 || bar1_assigned != 0)
        {
          ret = ret < 0 ? ret : -EIO;
          goto out;
        }
    }

  ret = pcie_brcmstb_read_cfg32(&pcie, PCIE_BRIDGE_BUS,
                                PCIE_BRIDGE_DEVFN, 0x04u, &value);
  if (ret < 0)
    {
      goto out;
    }

  local.dev_command = value & 0xffffu;
  value = (value & 0xffffu) | 0x0006u;
  ret = pcie_brcmstb_write_cfg32(&pcie, PCIE_BRIDGE_BUS,
                                 PCIE_BRIDGE_DEVFN, 0x04u, value);
  if (ret < 0)
    {
      goto out;
    }

  ret = pcie_brcmstb_read_cfg32(&pcie, PCIE_BRIDGE_BUS,
                                PCIE_BRIDGE_DEVFN, 0x04u, &value);
  if (ret < 0)
    {
      goto out;
    }

  local.dev_command = value & 0xffffu;
  if ((local.dev_command & 0x0006u) != 0x0006u)
    {
      ret = -EIO;
      goto out;
    }

  stage = 7;
  local.outbound_lo = pcie_brcmstb_read32(&pcie, 0x400cu);
  local.outbound_hi = pcie_brcmstb_read32(&pcie, 0x4010u);
  local.outbound_base_limit = pcie_brcmstb_read32(&pcie, 0x4070u);
  local.outbound_base_hi = pcie_brcmstb_read32(&pcie, 0x4080u);
  local.outbound_limit_hi = pcie_brcmstb_read32(&pcie, 0x4084u);
  local.window_pte = raspi4b_pcie_walk_pte(resources.cpu_address);
  ret = 0;

out:
  if (wdt_started)
    {
      stop_ret = bcm2835_pm_wdt_stop(&wdt);
      if (ret == 0 && stop_ret < 0)
        {
          ret = stop_ret;
        }
    }

  local.error = ret;
  local.stage = stage;
  *result = local;
  return ret;
}


int raspi4b_pcie_xhci_owned(
  struct raspi4b_pcie_bringup_result_s *result)
{
  struct raspi4b_pcie_resources_s resources;
  struct bcm2835_pm_wdt_s wdt;
  struct raspi4b_pcie_bringup_result_s local;
  volatile uint32_t *xhci;
  uint32_t caplength;
  bool wdt_started = false;
  int stop_ret;
  int ret;

  if (result == NULL)
    {
      return -EINVAL;
    }

  if (!raspi4b_xhci_owner_held()) { return -EPERM; }
  memset(&local, 0, sizeof(local));
  ret = raspi4b_pcie_resources(fdt_get(), fdt_get_size(), &resources);
  if (ret < 0)
    {
      goto out;
    }

  if (resources.cpu_address != RASPI4B_PCIE_CPU_WINDOW_BASE ||
      resources.window_size < RASPI4B_PCIE_CPU_WINDOW_SIZE)
    {
      ret = -EINVAL;
      goto out;
    }

  ret = bcm2835_pm_wdt_initialize(&wdt, PCIE_PM_BASE, PCIE_PM_SIZE);
  if (ret < 0)
    {
      goto out;
    }

  ret = bcm2835_pm_wdt_start(&wdt, PCIE_WDT_TIMEOUT_SECONDS);
  if (ret < 0)
    {
      goto out;
    }

  wdt_started = true;
  xhci = (volatile uint32_t *)(uintptr_t)resources.cpu_address;
  local.xhci_cap0 = xhci[0];
  caplength = local.xhci_cap0 & 0xffu;
  if (caplength < 0x20u || caplength > 0x100u ||
      (caplength & 3u) != 0)
    {
      ret = -EIO;
      goto out;
    }

  local.xhci_hcsparams1 = xhci[0x04u / 4u];
  local.xhci_hccparams1 = xhci[0x10u / 4u];
  local.xhci_dboff = xhci[0x14u / 4u];
  local.xhci_rtsoff = xhci[0x18u / 4u];
  local.xhci_hccparams2 = xhci[0x1cu / 4u];
  local.xhci_usbcmd = xhci[caplength / 4u];
  local.xhci_usbsts = xhci[caplength / 4u + 1u];
  ret = 0;

out:
  if (wdt_started)
    {
      stop_ret = bcm2835_pm_wdt_stop(&wdt);
      if (ret == 0 && stop_ret < 0)
        {
          ret = stop_ret;
        }
    }

  local.error = ret;
  *result = local;
  return ret;
}

#endif
