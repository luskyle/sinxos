/****************************************************************************
 * tests/genet/test_cache.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>

static size_t cache_line = 64;
static uint64_t sctlr = 4;
static unsigned int operations;
static int corrupt;
static uint64_t csselr = 3;
static int geometry_bad;
static int irq_masked;

uint64_t test_read_sctlr_el1(void)
{
  return sctlr;
}

uint64_t test_read_csselr_el1(void)
{
  assert(irq_masked);
  return csselr;
}

uint64_t test_read_ccsidr_el1(void)
{
  assert(irq_masked && csselr == 0);
  return (127u << 13) | (3u << 3) | 2u;
}

void test_write_csselr_el1(uint64_t value)
{
  assert(irq_masked);
  csselr = value;
}

void test_isb(void)
{
  assert(irq_masked);
}

unsigned long up_irq_save(void)
{
  assert(!irq_masked);
  irq_masked = 1;
  return 42;
}

void up_irq_restore(unsigned long flags)
{
  assert(irq_masked && flags == 42);
  irq_masked = 0;
}

size_t up_get_dcache_linesize(void)
{
  return cache_line;
}

size_t up_get_dcache_size(void)
{
  assert(irq_masked && csselr == 2);
  if (geometry_bad == 2)
    {
      csselr = 0;
    }

  return geometry_bad == 1 ? 1048576 : 32768;
}

void up_clean_dcache(uintptr_t start, uintptr_t end)
{
  assert(operations == 0 && start % 2048 == 0 && end - start == 2048);
  operations++;
}

void up_invalidate_dcache(uintptr_t start, uintptr_t end)
{
  assert(operations == 1 && end - start == 2048);
  operations++;
  if (corrupt)
    {
      *(volatile unsigned char *)start ^= 1;
    }
}

void up_flush_dcache(uintptr_t start, uintptr_t end)
{
  assert(operations == 2 && end - start == 2048);
  operations++;
}

int raspi4b_cache_selftest(unsigned int *line_size, uintptr_t *address,
                           size_t *length);
int raspi4b_cache_geometry_selftest(unsigned long *expected,
                                    unsigned long *observed);

int main(void)
{
  unsigned int size = 123;
  uintptr_t address = 456;
  size_t length = 789;
  unsigned long expected = 0;
  unsigned long observed = 0;

  assert(raspi4b_cache_geometry_selftest(NULL, &observed) == -EINVAL);
  geometry_bad = 1;
  assert(raspi4b_cache_geometry_selftest(&expected, &observed) == -EIO);
  assert(expected == 32768 && observed == 1048576 && csselr == 3);
  geometry_bad = 2;
  assert(raspi4b_cache_geometry_selftest(&expected, &observed) == -EIO);
  assert(expected == 32768 && observed == 32768 && csselr == 3);
  geometry_bad = 0;
  assert(raspi4b_cache_geometry_selftest(&expected, &observed) == 0);
  assert(expected == 32768 && observed == 32768 && csselr == 3);

  assert(raspi4b_cache_selftest(NULL, &address, &length) == -EINVAL);
  assert(raspi4b_cache_selftest(&size, NULL, &length) == -EINVAL);
  assert(raspi4b_cache_selftest(&size, &address, NULL) == -EINVAL);
  sctlr = 0;
  assert(raspi4b_cache_selftest(&size, &address, &length) == -ENODEV);
  assert(size == 123 && address == 456 && length == 789);
  sctlr = 4;
  cache_line = 0;
  assert(raspi4b_cache_selftest(&size, &address, &length) == -ENOTSUP);
  cache_line = 96;
  assert(raspi4b_cache_selftest(&size, &address, &length) == -ENOTSUP);
  cache_line = 4096;
  assert(raspi4b_cache_selftest(&size, &address, &length) == -ENOTSUP);
  assert(operations == 0);
  cache_line = 64;
  corrupt = 1;
  assert(raspi4b_cache_selftest(&size, &address, &length) == -EIO);
  assert(size == 123 && address == 456 && length == 789);
  operations = 0;
  corrupt = 0;
  assert(raspi4b_cache_selftest(&size, &address, &length) == 0);
  assert(size == 64 && address % 2048 == 0 && length == 2048 &&
         operations == 3);
  puts("ARM64 cache diagnostic tests passed.");
  return 0;
}
