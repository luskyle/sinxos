/****************************************************************************
 * tests/pcie/test_raspi4b_pcie_msi_board.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <libfdt.h>

#include "sinxos/arch/arch.h"
#include "sinxos/arch/irq.h"
#include "raspi4b_pcie_msi.h"
#include "raspi4b_pcie.h"

#define PCIE_BASE 0xfd500000u
#define PCIE_SIZE 0x10000u

static uint32_t regs[PCIE_SIZE / sizeof(uint32_t)];
static uint8_t cfg[256];
static unsigned int attach_calls;
static unsigned int detach_calls;
static unsigned int enable_calls;
static unsigned int disable_calls;
static unsigned int handler_calls;
static xcpt_t attached_handler;
static void *attached_argument;
static bool fail_attach;
static bool fail_detach;

void up_enable_irq(int irq)
{
  assert(irq == 180);
  enable_calls++;
}

void up_disable_irq(int irq)
{
  assert(irq == 180);
  disable_calls++;
}

int irq_attach_exclusive(int irq, xcpt_t handler, void *argument)
{
  assert(irq == 180 && handler != NULL && argument != NULL);
  if (fail_attach)
    {
      return -EIO;
    }
  assert(attached_handler == NULL);
  attach_calls++;
  attached_handler = handler;
  attached_argument = argument;
  return 0;
}

int irq_detach_exclusive(int irq, xcpt_t handler, void *argument)
{
  assert(irq == 180 && handler == attached_handler &&
         argument == attached_argument);
  if (fail_detach)
    {
      return -EIO;
    }
  detach_calls++;
  attached_handler = NULL;
  attached_argument = NULL;
  return 0;
}

static uint32_t read32(void *arg, uintptr_t address)
{
  unsigned int offset = (unsigned int)(address - PCIE_BASE);

  (void)arg;
  assert(address >= PCIE_BASE && offset < PCIE_SIZE);
  if (offset >= 0x8000u && offset < 0x9000u)
    {
      unsigned int field = offset - 0x8000u;
      return (uint32_t)cfg[field] |
             (uint32_t)cfg[field + 1u] << 8 |
             (uint32_t)cfg[field + 2u] << 16 |
             (uint32_t)cfg[field + 3u] << 24;
    }
  return regs[offset / 4u];
}

static void write32(void *arg, uintptr_t address, uint32_t value)
{
  unsigned int offset = (unsigned int)(address - PCIE_BASE);

  (void)arg;
  assert(address >= PCIE_BASE && offset < PCIE_SIZE);
  if (offset >= 0x8000u && offset < 0x9000u)
    {
      unsigned int field = offset - 0x8000u;
      cfg[field] = (uint8_t)value;
      cfg[field + 1u] = (uint8_t)(value >> 8);
      cfg[field + 2u] = (uint8_t)(value >> 16);
      cfg[field + 3u] = (uint8_t)(value >> 24);
    }
  else if (offset == 0x4508u)
    {
      regs[0x4500u / 4u] &= ~value;
    }
  else if (offset == 0x4510u)
    {
      regs[0x100u / 4u] |= value;
    }
  else if (offset == 0x4514u)
    {
      regs[0x100u / 4u] &= ~value;
    }
}

static void delay_us(void *arg, unsigned int microseconds)
{
  (void)arg;
  (void)microseconds;
}

static int msi_handler(void *context, unsigned int vector)
{
  assert(context == regs && vector == 3u);
  handler_calls++;
  return 0;
}

static int node(void *fdt, const char *path)
{
  int result = fdt_path_offset(fdt, path);
  assert(result >= 0);
  return result;
}

static void cells(void *fdt, const char *path, const char *name,
                  const uint32_t *values, unsigned int count)
{
  fdt32_t encoded[24];

  assert(count <= 24);
  for (unsigned int i = 0; i < count; i++)
    {
      encoded[i] = cpu_to_fdt32(values[i]);
    }
  assert(fdt_setprop(fdt, node(fdt, path), name, encoded,
                     count * sizeof(encoded[0])) == 0);
}

static void make_fdt(void *fdt, int capacity)
{
  uint32_t self;

  assert(fdt_create_empty_tree(fdt, capacity) == 0);
  assert(fdt_setprop_u32(fdt, 0, "#address-cells", 2) == 0);
  assert(fdt_setprop_u32(fdt, 0, "#size-cells", 2) == 0);
  assert(fdt_add_subnode(fdt, 0, "gic") >= 0);
  assert(fdt_setprop_string(fdt, node(fdt, "/gic"), "compatible",
                            "arm,gic-400") == 0);
  assert(fdt_setprop(fdt, node(fdt, "/gic"), "interrupt-controller",
                     NULL, 0) == 0);
  assert(fdt_setprop_u32(fdt, node(fdt, "/gic"), "#interrupt-cells", 3) == 0);
  assert(fdt_setprop_u32(fdt, node(fdt, "/gic"), "#address-cells", 0) == 0);
  assert(fdt_setprop_u32(fdt, node(fdt, "/gic"), "#size-cells", 0) == 0);
  assert(fdt_setprop(fdt, node(fdt, "/gic"), "reg", NULL, 0) == 0);
  self = (uint32_t)node(fdt, "/gic") + 1u;
  cells(fdt, "/gic", "phandle", &self, 1);
  assert(fdt_setprop_u32(fdt, 0, "interrupt-parent", self) == 0);
  assert(fdt_add_subnode(fdt, 0, "scb") >= 0);
  assert(fdt_setprop_string(fdt, node(fdt, "/scb"), "compatible",
                            "simple-bus") == 0);
  cells(fdt, "/scb", "#address-cells", (uint32_t[]){2}, 1);
  cells(fdt, "/scb", "#size-cells", (uint32_t[]){2}, 1);
  cells(fdt, "/scb", "ranges",
        (uint32_t[]){0, 0x7c000000, 0, 0xfc000000, 0, 0x03800000,
                     6, 0, 6, 0, 0, 0x80000000}, 12);
  cells(fdt, "/scb", "dma-ranges", (uint32_t[]){0, 0, 0, 0, 4, 0}, 6);
  assert(fdt_add_subnode(fdt, node(fdt, "/scb"), "pcie") >= 0);
  self = (uint32_t)node(fdt, "/scb/pcie") + 1u;
  cells(fdt, "/scb/pcie", "phandle", &self, 1);
  cells(fdt, "/scb/pcie", "msi-parent", &self, 1);
  assert(fdt_setprop_string(fdt, node(fdt, "/scb/pcie"), "interrupt-names",
                            "pcie") == 0);
  assert(fdt_appendprop_string(fdt, node(fdt, "/scb/pcie"), "interrupt-names",
                               "msi") == 0);
  assert(fdt_setprop(fdt, node(fdt, "/scb/pcie"), "msi-controller",
                     NULL, 0) == 0);
  assert(fdt_setprop_string(fdt, node(fdt, "/scb/pcie"), "compatible",
                            "brcm,bcm2711-pcie") == 0);
  cells(fdt, "/scb/pcie", "#address-cells", (uint32_t[]){3}, 1);
  cells(fdt, "/scb/pcie", "#size-cells", (uint32_t[]){2}, 1);
  cells(fdt, "/scb/pcie", "reg",
        (uint32_t[]){0, 0x7d500000, 0, 0x9310}, 4);
  cells(fdt, "/scb/pcie", "interrupts",
        (uint32_t[]){0, 147, 4, 0, 148, 4}, 6);
  cells(fdt, "/scb/pcie", "ranges",
        (uint32_t[]){0x02000000, 0, 0x80000000, 6, 0, 0, 0x80000000}, 7);
  cells(fdt, "/scb/pcie", "dma-ranges",
        (uint32_t[]){0x02000000, 4, 0, 0, 0, 0, 0xc0000000}, 7);
}

static void reset(struct pcie_brcmstb_s *pcie)
{
  memset(regs, 0, sizeof(regs));
  memset(cfg, 0, sizeof(cfg));
  memset(pcie, 0, sizeof(*pcie));
  attach_calls = detach_calls = enable_calls = disable_calls = 0;
  handler_calls = 0;
  attached_handler = NULL;
  attached_argument = NULL;
  fail_attach = fail_detach = false;
  cfg[0x04] = 0x06;
  cfg[0x80] = 0x05;
  cfg[0x84] = 0xfc;
  cfg[0x85] = 0xff;
  cfg[0x86] = 0xff;
  cfg[0x87] = 0xff;
  cfg[0x88] = 0x40;
  cfg[0x89] = 0x65;
  cfg[0x8a] = 0xe0;
  cfg[0x8b] = 0xff;
  pcie->base = PCIE_BASE;
  pcie->size = PCIE_SIZE;
  pcie->link_up = true;
  pcie->revision = 0x303u;
  pcie->msi_ready = true;
  pcie->msi_receiver_enabled = true;
  pcie->msi_target_lo = 0xfffffffdU;
  pcie->msi_data = 0xffe06540U;
  pcie->io.read32 = read32;
  pcie->io.write32 = write32;
  pcie->io.delay_us = delay_us;
}

int main(void)
{
  union
  {
    uint64_t alignment;
    unsigned char data[16384];
  } fdt;
  struct pcie_brcmstb_s pcie;
  struct raspi4b_pcie_msi_board_s board;

  make_fdt(fdt.data, sizeof(fdt.data));
  reset(&pcie);
  memset(&board, 0, sizeof(board));
  assert(raspi4b_pcie_msi_board_initialize(NULL, &pcie, fdt.data,
                                            sizeof(fdt.data), 1, 0, 0x80,
                                            3, msi_handler, regs) == -EINVAL);
  assert(raspi4b_pcie_msi_board_initialize(&board, NULL, fdt.data,
                                            sizeof(fdt.data), 1, 0, 0x80,
                                            3, msi_handler, regs) == -EINVAL);
  assert(raspi4b_pcie_msi_board_initialize(&board, &pcie, fdt.data,
                                            sizeof(fdt.data), 1, 0, 0x80,
                                            32, msi_handler, regs) == -EINVAL);
  assert(raspi4b_pcie_msi_board_initialize(&board, &pcie, fdt.data,
                                            sizeof(fdt.data), 1, 0, 0x80,
                                            3, NULL, regs) == -EINVAL);
  cells(fdt.data, "/scb/pcie", "interrupts",
        (uint32_t[]){1, 15, 4, 1, 15, 4}, 6);
  assert(raspi4b_pcie_msi_board_initialize(&board, &pcie, fdt.data,
                                            sizeof(fdt.data), 1, 0, 0x80,
                                            3, msi_handler, regs) == -ENODEV);
  cells(fdt.data, "/scb/pcie", "interrupts",
        (uint32_t[]){0, 147, 4, 0, 148, 4}, 6);
  assert(raspi4b_pcie_msi_board_initialize(&board, &pcie, fdt.data,
                                            sizeof(fdt.data), 1, 0, 0x80,
                                            3, msi_handler, regs) == 0);
  assert(board.ready && board.gic_irq == 180u && attach_calls == 0);
  assert(raspi4b_pcie_msi_board_start(&board) == 0);
  assert(board.active && board.gic_attached && board.gic_enabled &&
         attach_calls == 1u && enable_calls == 1u &&
         (cfg[0x82] & 1u) != 0);
  regs[0x4500u / 4u] = 1u << 3;
  assert(attached_handler(180, NULL, attached_argument) == 0);
  assert(handler_calls == 1u);
  assert(raspi4b_pcie_msi_board_start(&board) == -EINVAL);
  assert(raspi4b_pcie_msi_board_close(&board) == -EINVAL);
  assert(raspi4b_pcie_msi_board_stop(&board) == 0);
  assert(!board.active && !board.gic_attached && !board.gic_enabled &&
         detach_calls == 1u && disable_calls == 1u);
  assert(raspi4b_pcie_msi_board_stop(&board) == 0);
  assert(raspi4b_pcie_msi_board_close(&board) == 0);
  assert(board.identity == NULL);

  reset(&pcie);
  memset(&board, 0, sizeof(board));
  assert(raspi4b_pcie_msi_board_initialize(&board, &pcie, fdt.data,
                                            sizeof(fdt.data), 1, 0, 0x80,
                                            3, msi_handler, regs) == 0);
  fail_attach = true;
  assert(raspi4b_pcie_msi_board_start(&board) == -EIO && board.fault);
  assert(board.gic_attached == 0 && board.gic_enabled == 0);
  fail_attach = false;
  assert(raspi4b_pcie_msi_board_recover(&board) == 0);
  assert(raspi4b_pcie_msi_board_close(&board) == 0);

  reset(&pcie);
  memset(&board, 0, sizeof(board));
  assert(raspi4b_pcie_msi_board_initialize(&board, &pcie, fdt.data,
                                            sizeof(fdt.data), 1, 0, 0x80,
                                            3, msi_handler, regs) == 0);
  assert(raspi4b_pcie_msi_board_start(&board) == 0);
  fail_detach = true;
  assert(raspi4b_pcie_msi_board_stop(&board) == -EIO && board.fault);
  fail_detach = false;
  assert(raspi4b_pcie_msi_board_recover(&board) == 0);
  assert(raspi4b_pcie_msi_board_close(&board) == 0);

  puts("Pi 4B PCIe MSI board tests passed.");
  return 0;
}
