/****************************************************************************
 * tests/pcie/test_msi_endpoint.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/pci/pcie_msi_endpoint.h"

static uint32_t words[64];
static unsigned int reads;
static unsigned int writes;
static unsigned int fail_read;
static unsigned int fail_write;
static bool lie_write;

static int read32(void *context, unsigned int offset, uint32_t *value)
{
  assert(context == words && (offset & 3u) == 0 && offset < sizeof(words));
  reads++;
  if (fail_read == reads)
    {
      return -EIO;
    }
  *value = words[offset / 4u];
  return 0;
}

static int write32(void *context, unsigned int offset, uint32_t value)
{
  assert(context == words && (offset & 3u) == 0 && offset < sizeof(words));
  writes++;
  if (fail_write == writes)
    {
      return -EIO;
    }
  if (!lie_write)
    {
      words[offset / 4u] = value;
    }
  return 0;
}

static int write16(void *context, unsigned int offset, uint16_t value)
{
  assert(context == words && (offset & 1u) == 0 && offset < sizeof(words));
  writes++;
  if (fail_write == writes)
    {
      return -EIO;
    }
  if (lie_write)
    {
      return 0;
    }
  words[offset / 4u] = (words[offset / 4u] & 0xffff0000u) | value;
  return 0;
}

static void barrier(void *context) { assert(context == words); }

static struct pcie_msi_endpoint_io_s io =
{
  .read32 = read32,
  .write32 = write32,
  .write16 = write16,
  .barrier = barrier,
  .context = words,
};

static void reset(void)
{
  memset(words, 0, sizeof(words));
  words[0x04u / 4u] = 0x6u;
  words[0x80u / 4u] = 0x00000005u;
  words[0x84u / 4u] = 0x12345678u;
  words[0x88u / 4u] = 0x0000abcd;
  reads = writes = 0;
  fail_read = fail_write = 0;
  lie_write = false;
}

static void initialize(struct pcie_msi_endpoint_s *endpoint)
{
  memset(endpoint, 0, sizeof(*endpoint));
  reset();
  assert(pcie_msi_endpoint_initialize(endpoint, 0x80u, &io) == 0);
  assert(endpoint->ready && !endpoint->owned && !endpoint->enabled &&
         !endpoint->fault);
  assert(writes == 0);
}

static void check_normal(void)
{
  struct pcie_msi_endpoint_s endpoint;

  initialize(&endpoint);
  assert(pcie_msi_endpoint_start(&endpoint, 0xfffffffcU, 0x6540u) == 0);
  assert(endpoint.owned && endpoint.enabled && !endpoint.fault);
  assert((words[0x80u / 4u] & 0x00010000u) == 0x00010000u);
  assert(words[0x84u / 4u] == 0xfffffffcU);
  assert(words[0x88u / 4u] == 0x00006540u);
  assert(pcie_msi_endpoint_start(&endpoint, 0xfffffffcU, 0x6540u) == -EINVAL);
  assert(pcie_msi_endpoint_stop(&endpoint) == 0);
  assert((words[0x80u / 4u] & 0x00010000u) == 0 && !endpoint.enabled);
  assert(pcie_msi_endpoint_stop(&endpoint) == 0);
  assert(pcie_msi_endpoint_close(&endpoint) == 0);
  assert(!endpoint.identity && !endpoint.ready);
  assert(words[0x80u / 4u] == 0x00000005u &&
         words[0x84u / 4u] == 0x12345678u &&
         words[0x88u / 4u] == 0x0000abcd);
}

static void check_64bit(void)
{
  struct pcie_msi_endpoint_s endpoint;

  memset(&endpoint, 0, sizeof(endpoint));
  reset();
  words[0x80u / 4u] |= 0x00800000u;
  words[0x88u / 4u] = 0x11223344u;
  words[0x8cu / 4u] = 0x0000beefu;
  assert(pcie_msi_endpoint_initialize(&endpoint, 0x80u, &io) == 0);
  assert(endpoint.address64);
  assert(pcie_msi_endpoint_start(&endpoint, 0xfffffffcU, 0x6540u) == 0);
  assert(endpoint.owned && endpoint.enabled && !endpoint.fault);
  assert((words[0x80u / 4u] & 0x00010000u) == 0x00010000u);
  assert((words[0x80u / 4u] & 0x00800000u) == 0x00800000u);
  assert(words[0x84u / 4u] == 0xfffffffcU);
  assert(words[0x88u / 4u] == 0);
  assert(words[0x8cu / 4u] == 0x00006540u);
  assert(pcie_msi_endpoint_stop(&endpoint) == 0);
  assert(pcie_msi_endpoint_close(&endpoint) == 0);
  assert(words[0x80u / 4u] == 0x00800005u);
  assert(words[0x84u / 4u] == 0x12345678u);
  assert(words[0x88u / 4u] == 0x11223344u);
  assert(words[0x8cu / 4u] == 0x0000beefu);

  memset(&endpoint, 0, sizeof(endpoint));
  reset();
  words[0x80u / 4u] |= 0x00800000u;
  words[0x88u / 4u] = 0x11223344u;
  words[0x8cu / 4u] = 0x0000abcd;
  assert(pcie_msi_endpoint_initialize(&endpoint, 0x80u, &io) == 0);
  fail_write = 4;
  assert(pcie_msi_endpoint_start(&endpoint, 0xfffffffcU, 0x6540u) == -EIO);
  assert(!endpoint.owned && !endpoint.enabled && !endpoint.fault);
  assert(words[0x80u / 4u] == 0x00800005u);
  assert(words[0x84u / 4u] == 0x12345678u);
  assert(words[0x88u / 4u] == 0x11223344u);
  assert(words[0x8cu / 4u] == 0x0000abcd);

  memset(&endpoint, 0, sizeof(endpoint));
  reset();
  words[0x80u / 4u] |= 0x00800000u;
  assert(pcie_msi_endpoint_initialize(&endpoint, 0x80u, &io) == 0);
  lie_write = true;
  assert(pcie_msi_endpoint_start(&endpoint, 0xfffffffcU, 0x6540u) == -EIO);
  assert(!endpoint.owned && !endpoint.enabled && !endpoint.fault);

  memset(&endpoint, 0, sizeof(endpoint));
  reset();
  words[0x80u / 4u] |= 0x00800000u;
  assert(pcie_msi_endpoint_initialize(&endpoint, 0x80u, &io) == 0);
  lie_write = true;
  fail_read = 15;
  assert(pcie_msi_endpoint_start(&endpoint, 0xfffffffcU, 0x6540u) == -EUCLEAN);
  assert(endpoint.fault && !endpoint.owned && !endpoint.enabled);
}

static void check_rejections(void)
{
  struct pcie_msi_endpoint_s endpoint;

  memset(&endpoint, 0, sizeof(endpoint));
  reset();
  words[0x80u / 4u] |= 0x01000000u;
  assert(pcie_msi_endpoint_initialize(&endpoint, 0x80u, &io) == -ENOTSUP);
  reset();
  words[0x80u / 4u] |= 0x00010000u;
  assert(pcie_msi_endpoint_initialize(&endpoint, 0x80u, &io) == -EBUSY);
  reset();
  words[0x80u / 4u] = 0x00040000u;
  assert(pcie_msi_endpoint_initialize(&endpoint, 0x80u, &io) == -EINVAL);
  reset();
  words[0x80u / 4u] |= 0x00000100u;
  assert(pcie_msi_endpoint_initialize(&endpoint, 0x80u, &io) == -EILSEQ);
  reset();
  assert(pcie_msi_endpoint_initialize(&endpoint, 0x81u, &io) == -EINVAL);
  reset();
  assert(pcie_msi_endpoint_initialize(&endpoint, 0xf8u, &io) == -EINVAL);

  initialize(&endpoint);
  words[0x04u / 4u] = 0;
  assert(pcie_msi_endpoint_start(&endpoint, 0xfffffffcU, 0x6540u) == -ENOTSUP);
  words[0x04u / 4u] = 0x6u;
  words[0x84u / 4u] ^= 4u;
  assert(pcie_msi_endpoint_start(&endpoint, 0xfffffffcU, 0x6540u) == -EUCLEAN);
  assert(!endpoint.owned && !endpoint.enabled);

  initialize(&endpoint);
  assert(pcie_msi_endpoint_start(&endpoint, 0, 0x6540u) == -EINVAL);
  assert(pcie_msi_endpoint_start(&endpoint, 2, 0x6540u) == -EINVAL);
  assert(pcie_msi_endpoint_start(&endpoint, 0xfffffffcU, 0) == 0);
}

static void check_failures(void)
{
  struct pcie_msi_endpoint_s endpoint;

  initialize(&endpoint);
  fail_write = 2;
  assert(pcie_msi_endpoint_start(&endpoint, 0xfffffffcU, 0x6540u) == -EIO);
  assert(!endpoint.owned && !endpoint.enabled && !endpoint.fault);
  assert(words[0x80u / 4u] == 0x00000005u);
  assert(words[0x84u / 4u] == 0x12345678u);
  assert(words[0x88u / 4u] == 0x0000abcd);

  initialize(&endpoint);
  lie_write = true;
  assert(pcie_msi_endpoint_start(&endpoint, 0xfffffffcU, 0x6540u) == -EIO);
  assert(!endpoint.owned && !endpoint.enabled && !endpoint.fault);

  initialize(&endpoint);
  lie_write = true;
  fail_read = 12;
  assert(pcie_msi_endpoint_start(&endpoint, 0xfffffffcU, 0x6540u) == -EUCLEAN);
  assert(endpoint.fault && !endpoint.owned && !endpoint.enabled);
  assert(pcie_msi_endpoint_start(&endpoint, 0xfffffffcU, 0x6540u) == -EINVAL);
}

int main(void)
{
  check_normal();
  check_64bit();
  check_rejections();
  check_failures();
  puts("PCI MSI endpoint configuration tests passed.");
  return 0;
}
