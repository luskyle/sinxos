/****************************************************************************
 * tests/pcie/test_msi_session.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/pci/pcie_msi_session.h"

static uint32_t regs[0x10000 / 4];
static uint8_t cfg[256];
static unsigned int gic_attach_calls;
static unsigned int gic_enable_calls;
static unsigned int gic_disable_calls;
static unsigned int gic_detach_calls;
static unsigned int handler_calls;
static xcpt_t captured;
static void *captured_arg;
static bool fail_enable;
static bool fail_endpoint_read;

static uint32_t read32(void *arg, uintptr_t address)
{
  unsigned int offset;

  (void)arg;
  offset = (unsigned int)(address - 0xfd500000u);
  assert((offset & 3u) == 0);
  if (offset >= 0x8000u && offset < 0x9000u)
    {
      unsigned int field = offset - 0x8000u;
      if (fail_endpoint_read && field == 0x80u)
        {
          return 0;
        }
      return (uint32_t)cfg[field] |
             (uint32_t)cfg[field + 1u] << 8 |
             (uint32_t)cfg[field + 2u] << 16 |
             (uint32_t)cfg[field + 3u] << 24;
    }
  return regs[offset / 4u];
}

static void write32(void *arg, uintptr_t address, uint32_t value)
{
  unsigned int offset;

  (void)arg;
  offset = (unsigned int)(address - 0xfd500000u);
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
      regs[0x4510u / 4u] |= value;
    }
  else if (offset == 0x4514u)
    {
      regs[0x4510u / 4u] &= ~value;
    }
}

static void now(void *arg, unsigned int us)
{
  (void)arg;
  (void)us;
}

static int gic_attach(void *context, unsigned int irq, xcpt_t handler,
                      void *argument)
{
  (void)context;
  assert(irq == 180u && handler != NULL && argument != NULL);
  gic_attach_calls++;
  captured = handler;
  captured_arg = argument;
  return 0;
}

static int gic_detach(void *context, unsigned int irq, xcpt_t handler,
                      void *argument)
{
  (void)context;
  assert(irq == 180u && handler == captured && argument == captured_arg);
  gic_detach_calls++;
  return 0;
}

static int gic_enable(void *context, unsigned int irq)
{
  (void)context;
  assert(irq == 180u);
  if (fail_enable)
    {
      return -EIO;
    }
  gic_enable_calls++;
  return 0;
}

static int gic_disable(void *context, unsigned int irq)
{
  (void)context;
  assert(irq == 180u);
  gic_disable_calls++;
  return 0;
}

static const struct bcm2711_pcie_msi_gic_ops_s gic =
{
  gic_attach, gic_detach, gic_enable, gic_disable
};

static struct pcie_brcmstb_s pcie;
static struct pcie_msi_session_s session;

static int handler(void *context, unsigned int vector)
{
  assert(context == regs);
  assert(vector == 3u);
  handler_calls++;
  return 0;
}

static void reset(void)
{
  memset(regs, 0, sizeof(regs));
  memset(cfg, 0, sizeof(cfg));
  memset(&pcie, 0, sizeof(pcie));
  memset(&session, 0, sizeof(session));
  cfg[0x04u] = 0x06u;
  cfg[0x80u] = 0x05u;
  cfg[0x84u] = 0xfcu;
  cfg[0x85u] = 0xffu;
  cfg[0x86u] = 0xffu;
  cfg[0x87u] = 0xffu;
  cfg[0x88u] = 0x40u;
  cfg[0x89u] = 0x65u;
  cfg[0x8au] = 0xe0u;
  cfg[0x8bu] = 0xffu;
  pcie.base = 0xfd500000u;
  pcie.size = 0x9310u;
  pcie.link_up = true;
  pcie.revision = 0x303u;
  pcie.msi_ready = true;
  pcie.msi_receiver_enabled = true;
  pcie.msi_target_lo = 0xfffffffdU;
  pcie.msi_data = 0xffe06540U;
  pcie.io.read32 = read32;
  pcie.io.write32 = write32;
  pcie.io.delay_us = now;
  gic_attach_calls = gic_enable_calls = gic_disable_calls = gic_detach_calls = 0;
  handler_calls = 0;
  captured = NULL;
  captured_arg = NULL;
  fail_enable = false;
  fail_endpoint_read = false;
}

static void setup(struct pcie_msi_session_s *s)
{
  reset();
  assert(pcie_msi_session_initialize(s, &pcie, &gic, regs, 180u, 1u, 0u, 0x80u, 3u, handler, regs) == 0);
  assert(s->ready && !s->active && !s->fault);
  assert(gic_attach_calls == 0 && gic_enable_calls == 0 && cfg[0x80u] == 0x05u);
}

int main(void)
{
  struct pcie_msi_session_s *s = &session;

  setup(s);
  assert(pcie_msi_session_start(s) == 0);
  assert(gic_attach_calls == 1u && gic_enable_calls == 1u &&
         cfg[0x80u] == 5u && (cfg[0x82u] & 1u) != 0);
  assert(captured != NULL && captured_arg == &s->irq);
  regs[0x4500u / 4u] = 1u << 3;
  assert(captured(180u, NULL, captured_arg) == 0);
  assert(handler_calls == 1u);
  assert(pcie_msi_session_stop(s) == 0);
  assert(gic_detach_calls == 1u && gic_disable_calls == 1u &&
         (cfg[0x82u] & 1u) == 0);
  assert(pcie_msi_session_close(s) == 0);
  assert(s->identity == NULL &&
         (uint32_t)cfg[0x84u] == 0xfcu &&
         (uint32_t)cfg[0x85u] == 0xffu &&
         (uint32_t)cfg[0x86u] == 0xffu &&
         (uint32_t)cfg[0x87u] == 0xffu);

  setup(s);
  fail_enable = true;
  assert(pcie_msi_session_start(s) == -EIO);
  assert(s->fault && gic_attach_calls == 1u &&
         (cfg[0x82u] & 1u) == 0);
  assert(pcie_msi_session_recover(s) == 0);
  assert(!s->fault);
  assert(pcie_msi_session_close(s) == 0);

  setup(s);
  fail_endpoint_read = true;
  assert(pcie_msi_session_start(s) == -EUCLEAN);
  assert(gic_detach_calls == 1u && cfg[0x82u] == 0);

  puts("PCIe MSI session tests passed.");
  return 0;
}
