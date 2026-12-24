/****************************************************************************
 * tests/pcie/test_bcm2711_pcie_msi_irq.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/pci/bcm2711_pcie_msi_irq.h"

static uint32_t regs[0x10000 / 4];
static unsigned int gic_attach_calls;
static unsigned int gic_detach_calls;
static unsigned int gic_enable_calls;
static unsigned int gic_disable_calls;
static unsigned int handler_calls;
static unsigned int handler_vector;
static int handler_result;
static bool gic_attached;
static bool gic_enabled;
static bool fail_attach;
static bool fail_enable;
static bool fail_disable;
static bool fail_detach;
static bool fail_handler;
static bool leave_pending;
static int fail_clear_at;
static xcpt_t captured_handler;
static void *captured_argument;

static uint32_t mmio_read32(void *arg, uintptr_t address)
{
  unsigned int offset;

  (void)arg;
  offset = (unsigned int)(address - 0xfd500000u);
  assert((offset & 3u) == 0 && offset < 0x9210u);
  if (offset == 0x4500u && fail_clear_at == 0)
    {
      return 0xffffffffu;
    }
  return regs[offset / 4u];
}

static void mmio_write32(void *arg, uintptr_t address, uint32_t value)
{
  unsigned int offset;

  (void)arg;
  offset = (unsigned int)(address - 0xfd500000u);
  assert((offset & 3u) == 0);
  if (offset == 0x4508u && fail_clear_at > 0)
    {
      fail_clear_at--;
      if (fail_clear_at == 0 && leave_pending)
        {
          regs[0x4500u / 4u] = 1u << 3;
        }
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

static int gic_attach(void *context, unsigned int irq, xcpt_t handler,
                      void *argument)
{
  assert(context == regs && irq == 180 && handler != NULL &&
         argument != NULL);
  if (fail_attach)
    {
      return -EIO;
    }
  gic_attach_calls++;
  gic_attached = true;
  captured_handler = handler;
  captured_argument = argument;
  return 0;
}

static int gic_detach(void *context, unsigned int irq, xcpt_t handler,
                      void *argument)
{
  assert(context == regs && irq == 180 && handler != NULL &&
         argument != NULL);
  if (fail_detach)
    {
      return -EIO;
    }
  gic_detach_calls++;
  gic_attached = false;
  return 0;
}

static int gic_enable(void *context, unsigned int irq)
{
  assert(context == regs && irq == 180);
  if (fail_enable)
    {
      return -EIO;
    }
  gic_enable_calls++;
  gic_enabled = true;
  return 0;
}

static int gic_disable(void *context, unsigned int irq)
{
  assert(context == regs && irq == 180);
  if (fail_disable)
    {
      return -EIO;
    }
  gic_disable_calls++;
  gic_enabled = false;
  return 0;
}

static const struct bcm2711_pcie_msi_gic_ops_s gic =
{
  gic_attach, gic_detach, gic_enable, gic_disable
};

static struct pcie_brcmstb_s pcie;
static struct bcm2711_pcie_msi_irq_s irq;

static void reset(void)
{
  memset(regs, 0, sizeof(regs));
  memset(&pcie, 0, sizeof(pcie));
  memset(&irq, 0, sizeof(irq));
  pcie.base = 0xfd500000u;
  pcie.msi_ready = true;
  pcie.msi_receiver_enabled = true;
  pcie.io.read32 = mmio_read32;
  pcie.io.write32 = mmio_write32;
  pcie.io.delay_us = delay_us;
  gic_attach_calls = gic_detach_calls = gic_enable_calls = gic_disable_calls = 0;
  handler_calls = handler_vector = 0;
  handler_result = 0;
  gic_attached = gic_enabled = false;
  fail_attach = fail_enable = fail_disable = fail_detach = false;
  fail_handler = false;
  leave_pending = false;
  fail_clear_at = -1;
}

static int handler(void *context, unsigned int vector)
{
  assert(context == regs);
  handler_calls++;
  handler_vector = vector;
  return fail_handler ? -EIO : handler_result;
}

static void setup(struct bcm2711_pcie_msi_irq_s *irq)
{
  reset();
  assert(bcm2711_pcie_msi_irq_initialize(irq, &pcie, 180, &gic, regs) == 0);
  assert(bcm2711_pcie_msi_irq_allocate(irq, 3, handler, regs) == 0);
}

static void normal(void)
{
  struct bcm2711_pcie_msi_irq_s *s = &irq;

  setup(s);
  assert(bcm2711_pcie_msi_irq_start(s) == 0);
  assert(gic_attach_calls == 1 && gic_enable_calls == 1 && gic_attached && gic_enabled);
  assert(bcm2711_pcie_msi_irq_arm(s, 3) == 0);
  assert((regs[0x100u / 4u] & ~(1u << 3)) ==
         (0xffffffffu & ~(1u << 3)));
  regs[0x4500u / 4u] = 1u << 3;
  assert(bcm2711_pcie_msi_irq_start(s) == -EINVAL);
  assert(handler_calls == 0);
  assert(bcm2711_pcie_msi_irq_stop(s) == 0);
  assert(gic_disable_calls == 1 && gic_detach_calls == 1 &&
         !gic_attached && !gic_enabled);
  assert(regs[0x4500u / 4u] == 0);
  assert(bcm2711_pcie_msi_irq_close(s) == 0);
  assert(s->identity == NULL);
}

static void invalid_vectors(void)
{
  struct bcm2711_pcie_msi_irq_s *s = &irq;

  setup(s);
  assert(bcm2711_pcie_msi_irq_allocate(s, 32, handler, regs) == -EINVAL);
  assert(bcm2711_pcie_msi_irq_allocate(s, 3, handler, regs) == -EBUSY);
  assert(bcm2711_pcie_msi_irq_free(s, 31) == -EINVAL);
  assert(bcm2711_pcie_msi_irq_start(s) == 0);
  assert(bcm2711_pcie_msi_irq_allocate(s, 31, handler, regs) == -EINVAL);
  assert(bcm2711_pcie_msi_irq_free(s, 3) == -EINVAL);
}

static void start_failures(void)
{
  struct bcm2711_pcie_msi_irq_s *s = &irq;

  setup(s);
  fail_attach = true;
  assert(bcm2711_pcie_msi_irq_start(s) == -EIO);
  assert(s->fault && !s->attached && !s->active &&
         regs[0x100u / 4u] == 0xffffffffu);
  assert(bcm2711_pcie_msi_irq_recover(s) == 0);
  assert(!s->fault);

  setup(s);
  fail_enable = true;
  assert(bcm2711_pcie_msi_irq_start(s) == -EIO);
  assert(s->fault && s->attached && !s->active && !gic_enabled);
  assert(gic_disable_calls == 1);
  assert(bcm2711_pcie_msi_irq_recover(s) == 0);

  setup(s);
  fail_disable = true;
  assert(bcm2711_pcie_msi_irq_start(s) == 0);
  assert(bcm2711_pcie_msi_irq_stop(s) == -EIO);
  assert(s->fault && s->attached && gic_enabled);
  fail_disable = false;
  assert(bcm2711_pcie_msi_irq_recover(s) == 0);

  setup(s);
  fail_detach = true;
  assert(bcm2711_pcie_msi_irq_start(s) == 0);
  assert(bcm2711_pcie_msi_irq_stop(s) == -EIO);
  assert(s->fault && s->attached && !gic_enabled);
  fail_detach = false;
  assert(bcm2711_pcie_msi_irq_recover(s) == 0);
  assert(!s->fault && !s->attached && !s->active);
}

static void isr_failures(void)
{
  struct bcm2711_pcie_msi_irq_s *s = &irq;

  setup(s);
  assert(bcm2711_pcie_msi_irq_start(s) == 0);
  assert(bcm2711_pcie_msi_irq_arm(s, 3) == 0);
  regs[0x4500u / 4u] = 1u << 3;
  assert(captured_handler != NULL && captured_argument == s);
  assert(captured_handler(180, NULL, captured_argument) == 0);
  assert(handler_calls == 1 && handler_vector == 3 &&
         regs[0x4500u / 4u] == 0 && (regs[0x100u / 4u] & (1u << 3)) == 0);

  setup(s);
  assert(bcm2711_pcie_msi_irq_start(s) == 0);
  assert(bcm2711_pcie_msi_irq_arm(s, 3) == 0);
  regs[0x4500u / 4u] = 1u << 3;
  fail_handler = true;
  assert(captured_handler(180, NULL, captured_argument) == -EIO);
  assert(s->fault && gic_disable_calls == 1 && !gic_enabled);

  setup(s);
  assert(bcm2711_pcie_msi_irq_start(s) == 0);
  assert(bcm2711_pcie_msi_irq_arm(s, 3) == 0);
  regs[0x4500u / 4u] = 1u << 31;
  assert(captured_handler(180, NULL, captured_argument) == -EUCLEAN);
  assert(s->fault && gic_disable_calls == 1);

  setup(s);
  assert(bcm2711_pcie_msi_irq_start(s) == 0);
  assert(bcm2711_pcie_msi_irq_arm(s, 3) == 0);
  regs[0x4500u / 4u] = 1u << 3;
  leave_pending = true;
  fail_clear_at = 1;
  assert(captured_handler(180, NULL, captured_argument) == -EUCLEAN);
  assert(s->fault && gic_disable_calls == 1);

  setup(s);
  assert(bcm2711_pcie_msi_irq_start(s) == 0);
  assert(bcm2711_pcie_msi_irq_stop(s) == 0);
  assert(gic_disable_calls == 1 && gic_detach_calls == 1);
}

int main(void)
{
  normal();
  invalid_vectors();
  start_failures();
  isr_failures();
  puts("BCM2711 PCIe MSI IRQ lifecycle tests passed.");
  return 0;
}
