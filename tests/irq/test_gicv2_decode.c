/* SPDX-License-Identifier: Apache-2.0 */

#include <stdio.h>

static uint32_t g_ack;
static unsigned int g_writes;
static uint32_t g_values[2];
static unsigned long g_addresses[2];
static int g_dispatched;
static uint64_t g_next_regs[1];

uint32_t getreg32(unsigned long address)
{
  assert(address == CONFIG_GICR_BASE + 0x000c);
  return g_ack;
}

void putreg32(uint32_t value, unsigned long address)
{
  assert(g_writes < 2);
  g_values[g_writes] = value;
  g_addresses[g_writes++] = address;
}

uint64_t *arm64_doirq(int irq, uint64_t *regs)
{
  assert(regs != NULL);
#ifdef CONFIG_ARM_GIC_EOIMODE
  assert(g_writes == 1);
#else
  assert(g_writes == 0);
#endif
  g_dispatched = irq;
  return g_next_regs;
}

static void check(uint64_t *(*decode)(uint64_t *))
{
  uint64_t regs[1];
  unsigned int irq;

  for (irq = 1020; irq <= 1023; irq++)
    {
      g_ack = (3 << 10) | irq;
      g_writes = 0;
      g_dispatched = -1;
      assert(decode(regs) == regs);
      assert(g_writes == 0 && g_dispatched == -1);
    }

  g_ack = (3 << 10) | 7;
  g_writes = 0;
  g_dispatched = -1;
  assert(decode(regs) == g_next_regs);
  assert(g_dispatched == 7);
#ifdef CONFIG_ARM_GIC_EOIMODE
  assert(g_writes == 2);
  assert(g_addresses[1] == CONFIG_GICR_BASE + 0x1000);
  assert(g_values[1] == g_ack);
#else
  assert(g_writes == 1);
#endif
  assert(g_addresses[0] == CONFIG_GICR_BASE + 0x0010);
  assert(g_values[0] == g_ack);
}

int main(void)
{
  check(arm64_decodeirq);
  check(arm64_decodefiq);
  puts("GICv2 decode tests passed.");
  return 0;
}
