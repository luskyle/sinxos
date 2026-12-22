// SPDX-License-Identifier: Apache-2.0

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "raspi4b_unicam_irq.h"

#define TEST_BASE ((uintptr_t)0x1000u)
#define FE BCM2835_UNICAM_IRQ_FE
#define IBOB BCM2835_UNICAM_IRQ_IBOB
#define LC_VALUE UINT32_C(0x04560000)

struct fake_s
{
  uint32_t ictl;
  uint32_t ista;
  bool attached;
  bool enabled;
  bool fail_enable;
  unsigned int irq;
  xcpt_t handler;
  void *argument;
};

static struct fake_s g_fake;
static void *g_mmio_context;
static unsigned int g_scenarios;

bool up_interrupt_context(void)
{
  return false;
}

static int mmio_read(void *context, uintptr_t base, uint32_t offset,
                     uint32_t *value)
{
  assert(context == g_mmio_context && base == TEST_BASE && value != NULL);
  if (offset == 0x100u)
    {
      *value = g_fake.ictl;
    }
  else if (offset == 0x104u)
    {
      *value = g_fake.ista;
    }
  else
    {
      return -EINVAL;
    }
  return 0;
}

static int mmio_write(void *context, uintptr_t base, uint32_t offset,
                      uint32_t value)
{
  assert(context == g_mmio_context && base == TEST_BASE);
  if (offset == 0x100u)
    {
      g_fake.ictl = value;
    }
  else if (offset == 0x104u)
    {
      g_fake.ista &= ~value;
    }
  else
    {
      return -EINVAL;
    }
  return 0;
}

static void mmio_barrier(void *context)
{
  assert(context == g_mmio_context);
}

static void mmio_relax(void *context)
{
  assert(context == g_mmio_context);
}

static const struct bcm2835_unicam_ops_s g_mmio_ops =
{
  .read32 = mmio_read,
  .write32 = mmio_write,
  .barrier = mmio_barrier,
  .relax = mmio_relax
};

const struct bcm2835_unicam_ops_s *raspi4b_unicam_native_core_ops(void)
{
  return &g_mmio_ops;
}

int irq_attach_exclusive(int irq, xcpt_t handler, void *argument)
{
  if (handler == NULL || g_fake.attached)
    {
      return -EINVAL;
    }
  g_fake.attached = true;
  g_fake.enabled = false;
  g_fake.irq = (unsigned int)irq;
  g_fake.handler = handler;
  g_fake.argument = argument;
  return 0;
}

int irq_detach_exclusive(int irq, xcpt_t handler, void *argument)
{
  if (!g_fake.attached || g_fake.irq != (unsigned int)irq ||
      g_fake.handler != handler || g_fake.argument != argument)
    {
      return -ENOENT;
    }
  g_fake.attached = false;
  g_fake.enabled = false;
  g_fake.handler = NULL;
  g_fake.argument = NULL;
  return 0;
}

void up_enable_irq(int irq)
{
  assert(g_fake.attached && g_fake.irq == (unsigned int)irq);
  if (!g_fake.fail_enable)
    {
      g_fake.enabled = true;
    }
}

void up_disable_irq(int irq)
{
  assert(g_fake.irq == (unsigned int)irq);
  g_fake.enabled = false;
}

static void reset_model(void)
{
  memset(&g_fake, 0, sizeof(g_fake));
  g_fake.ictl = LC_VALUE | BCM2835_UNICAM_IRQ_EVENTS;
  g_fake.ista = FE | IBOB;
}

static void setup(struct raspi4b_unicam_s *unicam, unsigned int csi_index,
                  unsigned int irq)
{
  memset(unicam, 0, sizeof(*unicam));
  unicam->identity = unicam;
  unicam->ready = true;
  unicam->csi_index = csi_index;
  unicam->irq = irq;
  unicam->native.identity = &unicam->native;
  unicam->native.ready = true;
  unicam->native.base = TEST_BASE;
  g_mmio_context = &unicam->native;
}

static void test_binding_lifecycle(void)
{
  struct raspi4b_unicam_irq_s binding;
  struct raspi4b_unicam_s unicam;

  reset_model();
  memset(&binding, 0, sizeof(binding));
  setup(&unicam, 0u, 134u);
  assert(raspi4b_unicam_irq_initialize(
    NULL, &unicam, FE) == -EINVAL);
  assert(raspi4b_unicam_irq_initialize(
    &binding, NULL, FE) == -EINVAL);
  assert(raspi4b_unicam_irq_initialize(
    &binding, &unicam, 0) == -EINVAL);
  unicam.native.ready = false;
  assert(raspi4b_unicam_irq_initialize(
    &binding, &unicam, FE) == -EINVAL);
  unicam.native.ready = true;
  unicam.irq = 135u;
  assert(raspi4b_unicam_irq_initialize(
    &binding, &unicam, FE) == -EINVAL);
  unicam.irq = 134u;
  assert(raspi4b_unicam_irq_start(NULL) == -ENODEV);
  assert(bcm2835_unicam_irq_start(NULL) == -ENODEV);
  assert(raspi4b_unicam_irq_initialize(
    &binding, &unicam, FE | IBOB) == 0);
  assert(raspi4b_unicam_irq_initialize(
    &binding, &unicam, FE) == -EBUSY);
  assert(g_fake.attached == false && g_fake.enabled == false);
  assert(raspi4b_unicam_irq_start(&binding) == 0);
  assert(g_fake.attached && g_fake.enabled && g_fake.irq == 134u);
  assert(g_fake.ictl == (LC_VALUE | FE | IBOB) && g_fake.ista == 0u);
  assert(g_fake.handler != NULL && g_fake.argument == &binding.irq);
  g_fake.ista = FE;
  assert(g_fake.handler(134, NULL, g_fake.argument) == 0);
  assert(raspi4b_unicam_irq_peek(&binding, FE | IBOB) == FE);
  assert(raspi4b_unicam_irq_take(&binding, FE) == FE);
  assert(raspi4b_unicam_irq_take(&binding, FE) == 0u);
  assert(raspi4b_unicam_irq_arm(&binding, FE) == 0);
  assert((g_fake.ictl & BCM2835_UNICAM_IRQ_EVENTS) == FE);
  assert(raspi4b_unicam_irq_stop(&binding) == 0);
  assert(!g_fake.attached && !g_fake.enabled &&
         g_fake.ictl == (LC_VALUE | BCM2835_UNICAM_IRQ_EVENTS));
  assert(raspi4b_unicam_irq_close(&binding) == 0 &&
         binding.irq.identity == NULL);
  assert(raspi4b_unicam_irq_close(&binding) == -ENODEV);
  g_scenarios++;
}

static void test_csi1_and_recovery(void)
{
  struct raspi4b_unicam_irq_s binding;
  struct raspi4b_unicam_s unicam;

  reset_model();
  memset(&binding, 0, sizeof(binding));
  setup(&unicam, 1u, 135u);
  assert(raspi4b_unicam_irq_initialize(
    &binding, &unicam, FE) == 0);
  assert(raspi4b_unicam_irq_start(&binding) == 0);
  g_fake.ista = 0u;
  assert(g_fake.handler(135, NULL, g_fake.argument) == -ENOENT);
  assert(binding.irq.fault && binding.irq.attached && !g_fake.enabled);
  assert(raspi4b_unicam_irq_recover_close(&binding) == 0);
  assert(binding.irq.identity == NULL && !g_fake.attached);
  assert(raspi4b_unicam_irq_peek(&binding, FE) == 0u &&
         raspi4b_unicam_irq_take(&binding, FE) == 0u);
  assert(raspi4b_unicam_irq_initialize(
    &binding, &unicam, FE) == 0);
  assert(raspi4b_unicam_irq_start(&binding) == 0 &&
         g_fake.irq == 135u && g_fake.enabled);
  assert(raspi4b_unicam_irq_stop(&binding) == 0);
  g_scenarios++;
}

int main(void)
{
  test_binding_lifecycle();
  test_csi1_and_recovery();
  printf("Pi 4B Unicam IRQ binding tests passed: %u scenarios.\n",
         g_scenarios);
  return 0;
}
