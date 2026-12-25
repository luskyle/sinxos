/****************************************************************************
 * tests/pcie/test_raspi4b_pcie_bringup_msi_order.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Ordering regression for the Pi 4B PCIe bring-up diagnostic. The real BSP
 * bring-up body runs; controller and firmware primitives are recording stubs.
 * The pairing of MSI receiver initialization and board adapter construction
 * must not regress: the adapter binds the endpoint and reserves a vector and
 * therefore cannot be constructed before the receiver is ready.
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <libfdt.h>

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/libs/fdt.h"
#include "drivers/pci/pcie_brcmstb.h"
#include "drivers/pci/pcie_msi_session.h"
#include "drivers/reset/firmware_reset.h"
#include "drivers/watchdog/bcm2835_pm_wdt.h"
#include "raspi4b_pcie_internal.h"
#include "raspi4b_pcie_msi.h"
#include "raspi4b_xhci_owner.h"

enum order_event_e
{
  EVENT_MSI_INITIALIZE,
  EVENT_MSI_MASK,
  EVENT_BOARD_INITIALIZE,
  EVENT_BOARD_CLOSE,
};

static unsigned int events;
static enum order_event_e log_events[16];
static uint16_t cfg[128];
static bool bar_mask_read;

static void record(enum order_event_e event)
{
  assert(events < 16);
  log_events[events++] = event;
}

uint32_t getreg32(unsigned long address)
{
  (void)address;
  return 0;
}

void putreg32(uint32_t value, unsigned long address)
{
  (void)value;
  (void)address;
}

void up_udelay(unsigned int microseconds)
{
  (void)microseconds;
}

void up_putc(int ch)
{
  (void)ch;
}

void up_enable_irq(int irq)
{
  (void)irq;
}

void up_disable_irq(int irq)
{
  (void)irq;
}

int irq_attach_exclusive(int irq, xcpt_t handler, void *argument)
{
  (void)irq;
  (void)handler;
  (void)argument;
  return 0;
}

int irq_detach_exclusive(int irq, xcpt_t handler, void *argument)
{
  (void)irq;
  (void)handler;
  (void)argument;
  return 0;
}

uint64_t test_read_ttbr0_el1(void)
{
  return 0;
}

static unsigned char g_fdt[16384] __attribute__((aligned(8)));

static int node(const char *path)
{
  int result = fdt_path_offset(g_fdt, path);

  assert(result >= 0);
  return result;
}

static void cells(const char *path, const char *name,
                  const uint32_t *values, unsigned int count)
{
  fdt32_t encoded[24];

  assert(count <= 24);
  for (unsigned int i = 0; i < count; i++)
    {
      encoded[i] = cpu_to_fdt32(values[i]);
    }
  assert(fdt_setprop(g_fdt, node(path), name, encoded,
                     count * sizeof(encoded[0])) == 0);
}

static void make_fdt(void)
{
  uint32_t self;

  memset(g_fdt, 0, sizeof(g_fdt));
  assert(fdt_create_empty_tree(g_fdt, sizeof(g_fdt)) == 0);
  assert(fdt_setprop_u32(g_fdt, 0, "#address-cells", 2) == 0);
  assert(fdt_setprop_u32(g_fdt, 0, "#size-cells", 2) == 0);
  assert(fdt_add_subnode(g_fdt, 0, "gic") >= 0);
  assert(fdt_setprop_string(g_fdt, node("/gic"), "compatible",
                            "arm,gic-400") == 0);
  assert(fdt_setprop(g_fdt, node("/gic"), "interrupt-controller",
                     NULL, 0) == 0);
  assert(fdt_setprop_u32(g_fdt, node("/gic"), "#interrupt-cells", 3) == 0);
  self = (uint32_t)node("/gic") + 1u;
  cells("/gic", "phandle", &self, 1);
  assert(fdt_setprop_u32(g_fdt, 0, "interrupt-parent", self) == 0);
  assert(fdt_add_subnode(g_fdt, 0, "scb") >= 0);
  assert(fdt_setprop_string(g_fdt, node("/scb"), "compatible",
                            "simple-bus") == 0);
  cells("/scb", "#address-cells", (uint32_t[]){2}, 1);
  cells("/scb", "#size-cells", (uint32_t[]){2}, 1);
  cells("/scb", "ranges",
        (uint32_t[]){0, 0x7c000000, 0, 0xfc000000, 0, 0x03800000,
                     6, 0, 6, 0, 0, 0x80000000}, 12);
  cells("/scb", "dma-ranges", (uint32_t[]){0, 0, 0, 0, 4, 0}, 6);
  assert(fdt_add_subnode(g_fdt, node("/scb"), "pcie") >= 0);
  self = (uint32_t)node("/scb/pcie") + 1u;
  cells("/scb/pcie", "phandle", &self, 1);
  cells("/scb/pcie", "msi-parent", &self, 1);
  assert(fdt_setprop_string(g_fdt, node("/scb/pcie"), "interrupt-names",
                            "pcie") == 0);
  assert(fdt_appendprop_string(g_fdt, node("/scb/pcie"), "interrupt-names",
                               "msi") == 0);
  assert(fdt_setprop(g_fdt, node("/scb/pcie"), "msi-controller",
                     NULL, 0) == 0);
  assert(fdt_setprop_string(g_fdt, node("/scb/pcie"), "compatible",
                            "brcm,bcm2711-pcie") == 0);
  cells("/scb/pcie", "#address-cells", (uint32_t[]){3}, 1);
  cells("/scb/pcie", "#size-cells", (uint32_t[]){2}, 1);
  cells("/scb/pcie", "reg", (uint32_t[]){0, 0x7d500000, 0, 0x9310}, 4);
  cells("/scb/pcie", "interrupts",
        (uint32_t[]){0, 147, 4, 0, 148, 4}, 6);
  cells("/scb/pcie", "ranges",
        (uint32_t[]){0x02000000, 0, 0x80000000, 6, 0, 0, 0x80000000}, 7);
  cells("/scb/pcie", "dma-ranges",
        (uint32_t[]){0x02000000, 4, 0, 0, 0, 0, 0xc0000000}, 7);
}

const char *fdt_get(void)
{
  return (const char *)g_fdt;
}

uint32_t fdt_get_size(void)
{
  return (uint32_t)fdt_totalsize(g_fdt);
}

bool raspi4b_xhci_owner_held(void)
{
  return true;
}

int raspi4b_mailbox_initialize(uintptr_t *base, uint32_t *bus_address)
{
  *base = 0xfe00b880u;
  *bus_address = 0xc0100000u;
  return 0;
}

int firmware_reset_initialize(struct firmware_reset_s *reset,
                              uintptr_t mailbox_base,
                              uint32_t mailbox_bus_address)
{
  reset->mailbox_base = mailbox_base;
  reset->mailbox_bus_address = mailbox_bus_address;
  return 0;
}

int firmware_reset_assert(struct firmware_reset_s *reset, unsigned int id)
{
  (void)reset;
  assert(id == 0u);
  return 0;
}

int bcm2835_pm_wdt_initialize(struct bcm2835_pm_wdt_s *wdt,
                              uintptr_t base, size_t size)
{
  wdt->base = base;
  wdt->size = size;
  return 0;
}

int bcm2835_pm_wdt_start(struct bcm2835_pm_wdt_s *wdt, unsigned int seconds)
{
  (void)wdt;
  (void)seconds;
  return 0;
}

int bcm2835_pm_wdt_stop(struct bcm2835_pm_wdt_s *wdt)
{
  (void)wdt;
  return 0;
}

int pcie_brcmstb_enable_ssc(const struct pcie_brcmstb_s *pcie)
{
  (void)pcie;
  return 0;
}

int pcie_brcmstb_initialize(struct pcie_brcmstb_s *pcie,
                            uintptr_t base, size_t size,
                            const struct pcie_brcmstb_io_s *io,
                            uint64_t outbound_cpu, uint64_t outbound_pci,
                            uint64_t outbound_size,
                            uint64_t inbound_cpu, uint64_t inbound_pci,
                            uint64_t inbound_size)
{
  memset(pcie, 0, sizeof(*pcie));
  pcie->base = base;
  pcie->size = size;
  pcie->io = *io;
  pcie->revision = 0x0303u;
  pcie->link_up = true;
  pcie->outbound_cpu = outbound_cpu;
  pcie->outbound_pci = outbound_pci;
  pcie->outbound_size = outbound_size;
  pcie->inbound_cpu = inbound_cpu;
  pcie->inbound_pci = inbound_pci;
  pcie->inbound_size = inbound_size;
  return 0;
}

bool pcie_brcmstb_link_up(const struct pcie_brcmstb_s *pcie)
{
  return pcie->link_up;
}

int pcie_brcmstb_configure_bridge(const struct pcie_brcmstb_s *pcie,
                                  unsigned int secondary,
                                  unsigned int subordinate)
{
  (void)pcie;
  (void)secondary;
  (void)subordinate;
  return 0;
}

uint32_t pcie_brcmstb_read32(const struct pcie_brcmstb_s *pcie,
                             uintptr_t offset)
{
  (void)pcie;
  (void)offset;
  return 0;
}

int pcie_brcmstb_read_cfg32(const struct pcie_brcmstb_s *pcie,
                            unsigned int bus, unsigned int devfn,
                            unsigned int where, uint32_t *value)
{
  (void)bus;
  (void)devfn;
  if (where == 0x10u && bar_mask_read)
    {
      *value = 0xfffffff0u;
      return 0;
    }
  *value = (uint32_t)cfg[where / 2u] |
           (uint32_t)cfg[where / 2u + 1u] << 16;
  (void)pcie;
  return 0;
}

int pcie_brcmstb_write_cfg32(const struct pcie_brcmstb_s *pcie,
                             unsigned int bus, unsigned int devfn,
                             unsigned int where, uint32_t value)
{
  (void)pcie;
  (void)bus;
  (void)devfn;
  if (where == 0x10u && value == 0xffffffffu)
    {
      bar_mask_read = true;
      return 0;
    }
  if (where == 0x10u)
    {
      bar_mask_read = false;
    }
  cfg[where / 2u] = (uint16_t)value;
  cfg[where / 2u + 1u] = (uint16_t)(value >> 16);
  return 0;
}

int pcie_brcmstb_read_cfg16(const struct pcie_brcmstb_s *pcie,
                            unsigned int bus, unsigned int devfn,
                            unsigned int where, uint16_t *value)
{
  (void)pcie;
  (void)bus;
  (void)devfn;
  *value = cfg[where / 2u];
  return 0;
}

int pcie_brcmstb_msi_initialize(struct pcie_brcmstb_s *pcie)
{
  record(EVENT_MSI_INITIALIZE);
  pcie->msi_target_lo = 0xfffffffdU;
  pcie->msi_target_hi = 0;
  pcie->msi_data = 0xffe06540U;
  pcie->msi_ready = true;
  pcie->msi_receiver_enabled = true;
  return 0;
}

int pcie_brcmstb_msi_mask(struct pcie_brcmstb_s *pcie,
                          uint32_t vector_mask, uint32_t *observed)
{
  (void)vector_mask;
  record(EVENT_MSI_MASK);
  *observed = 0;
  pcie->msi_ready = true;
  return 0;
}

int pcie_brcmstb_msi_endpoint_initialize(
  struct pcie_brcmstb_msi_s *msi,
  const struct pcie_brcmstb_s *pcie,
  unsigned int bus, unsigned int devfn, unsigned int offset)
{
  assert(pcie->msi_ready && pcie->msi_receiver_enabled);
  assert(events >= 2 && log_events[0] == EVENT_MSI_INITIALIZE &&
         log_events[1] == EVENT_MSI_MASK);
  memset(msi, 0, sizeof(*msi));
  msi->identity = msi;
  msi->pcie = pcie;
  msi->bus = bus;
  msi->devfn = devfn;
  (void)offset;
  return 0;
}

int bcm2711_pcie_msi_irq_initialize(
  struct bcm2711_pcie_msi_irq_s *irq, struct pcie_brcmstb_s *pcie,
  unsigned int gic_irq, const struct bcm2711_pcie_msi_gic_ops_s *gic,
  void *gic_context)
{
  memset(irq, 0, sizeof(*irq));
  irq->identity = irq;
  irq->pcie = pcie;
  irq->gic = gic;
  irq->gic_context = gic_context;
  irq->irq = gic_irq;
  irq->ready = true;
  return 0;
}

int bcm2711_pcie_msi_irq_allocate(struct bcm2711_pcie_msi_irq_s *irq,
                                  unsigned int vector,
                                  bcm2711_pcie_msi_handler_t handler,
                                  void *context)
{
  (void)irq;
  (void)vector;
  (void)handler;
  (void)context;
  return 0;
}

int bcm2711_pcie_msi_irq_start(struct bcm2711_pcie_msi_irq_s *irq)
{
  (void)irq;
  return 0;
}

int bcm2711_pcie_msi_irq_arm(struct bcm2711_pcie_msi_irq_s *irq,
                             unsigned int vector)
{
  (void)irq;
  (void)vector;
  return 0;
}

int bcm2711_pcie_msi_irq_stop(struct bcm2711_pcie_msi_irq_s *irq)
{
  (void)irq;
  return 0;
}

int bcm2711_pcie_msi_irq_recover(struct bcm2711_pcie_msi_irq_s *irq)
{
  (void)irq;
  return 0;
}

int bcm2711_pcie_msi_irq_close(struct bcm2711_pcie_msi_irq_s *irq)
{
  (void)irq;
  return 0;
}

int raspi4b_pcie_msi_board_initialize(
  struct raspi4b_pcie_msi_board_s *board,
  struct pcie_brcmstb_s *pcie,
  const void *fdt, unsigned int fdt_size,
  unsigned int bus, unsigned int devfn,
  unsigned int capability_offset, unsigned int vector,
  bcm2711_pcie_msi_handler_t handler, void *handler_context)
{
  int ret;

  assert(pcie->msi_ready && pcie->msi_receiver_enabled);
  assert(events >= 2 && log_events[0] == EVENT_MSI_INITIALIZE &&
         log_events[1] == EVENT_MSI_MASK);
  record(EVENT_BOARD_INITIALIZE);
  (void)fdt;
  (void)fdt_size;
  (void)bus;
  (void)devfn;
  (void)handler;
  (void)handler_context;
  memset(board, 0, sizeof(*board));
  board->gic_irq = 180u;
  board->session.vector = vector;
  ret = pcie_msi_session_initialize(&board->session, pcie, &board->gic,
                                    board, board->gic_irq, bus, devfn,
                                    capability_offset, vector, handler,
                                    handler_context);
  if (ret != 0)
    {
      memset(board, 0, sizeof(*board));
      return ret;
    }
  board->identity = board;
  board->ready = true;
  return 0;
}

int raspi4b_pcie_msi_board_close(struct raspi4b_pcie_msi_board_s *board)
{
  int ret;

  assert(board->identity == board && board->ready);
  record(EVENT_BOARD_CLOSE);
  ret = pcie_msi_session_close(&board->session);
  if (ret != 0)
    {
      return ret;
    }
  memset(board, 0, sizeof(*board));
  return 0;
}

int main(void)
{
  struct raspi4b_pcie_bringup_result_s result;

  make_fdt();
  memset(cfg, 0, sizeof(cfg));
  cfg[0] = 0x14e4u;
  cfg[1] = 0x2711u;
  cfg[0x04u / 2u] = 0x0006u;
  cfg[0x06u / 2u] = 0x0010u;
  cfg[0x34u / 2u] = 0x0040u;
  cfg[0x3cu / 2u] = 0x0100u;
  cfg[0x40u / 2u] = 0x0005u;
  cfg[0x42u / 2u] = 0x0000u;
  cfg[0x10u / 2u] = 0x0000u;
  cfg[0x12u / 2u] = 0x8000u;

  assert(raspi4b_pcie_bringup_owned(&result) == 0);
  assert(result.msi_error == 0);
  assert(result.msi_receiver_enabled == 1u);
  assert(result.msi_board_error == 0);
  assert(result.msi_board_ready == 1u);
  assert(result.msi_board_irq == 180u);
  assert(result.msi_board_vector == 0u);
  assert(events == 4);
  assert(log_events[0] == EVENT_MSI_INITIALIZE);
  assert(log_events[1] == EVENT_MSI_MASK);
  assert(log_events[2] == EVENT_BOARD_INITIALIZE);
  assert(log_events[3] == EVENT_BOARD_CLOSE);

  puts("Pi 4B PCIe bring-up MSI ordering tests passed.");
  return 0;
}
