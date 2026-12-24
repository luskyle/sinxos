/****************************************************************************
 * tests/wireless/test_bcmf_sdio_interrupt.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/wireless/bcmf_sdio_interrupt.h"

static struct sdhci_sdio_host_s host;
static struct bcmf_sdio_bus_s bus;
static uint8_t pending;
static uint32_t status;
static unsigned int pending_calls;
static unsigned int ack_calls;
static int pending_error;
static int status_read_error;
static int status_write_error;
static int host_ack_error;

int sdhci_sdio_function_irq_pending(struct sdhci_sdio_host_s *h,
                                    uint8_t *value)
{
  assert(h == &host && value != NULL);
  pending_calls++;
  if (pending_error != 0)
    {
      return pending_error;
    }
  *value = pending;
  return 0;
}

int sdhci_sdio_function_irq_ack(struct sdhci_sdio_host_s *h)
{
  assert(h == &host);
  assert((status & (1u << 16)) == 0);
  ack_calls++;
  return host_ack_error;
}

int bcmf_sdio_read32(struct bcmf_sdio_bus_s *b, uint32_t address,
                     uint32_t *value)
{
  assert(b == &bus && address == BCMF_SDIO_INTSTATUS && value != NULL &&
         b->active);
  if (status_read_error != 0)
    {
      int ret = status_read_error;
      status_read_error = 0;
      return ret;
    }
  *value = status;
  return 0;
}

int bcmf_sdio_write32(struct bcmf_sdio_bus_s *b, uint32_t address,
                      uint32_t value)
{
  assert(b == &bus && address == BCMF_SDIO_INTSTATUS && b->active);
  if (status_write_error != 0)
    {
      int ret = status_write_error;
      status_write_error = 0;
      return ret;
    }
  status &= ~value;
  return 0;
}

static void reset(void)
{
  memset(&host, 0, sizeof(host));
  memset(&bus, 0, sizeof(bus));
  bus.host = &host;
  bus.active = true;
  pending = 0;
  status = 0;
  pending_calls = ack_calls = 0;
  pending_error = status_read_error = status_write_error = 0;
  host_ack_error = 0;
}

static void setup(struct bcmf_sdio_interrupt_s *interrupt)
{
  reset();
  assert(bcmf_sdio_interrupt_initialize(interrupt, &bus,
                                        BCMF_SDIO_INTSTATUS) == 0);
}

int main(void)
{
  struct bcmf_sdio_interrupt_s interrupt;
  bool function_pending = false;

  reset();
  assert(bcmf_sdio_interrupt_initialize(NULL, &bus,
                                        BCMF_SDIO_INTSTATUS) == -EINVAL);
  bus.active = false;
  assert(bcmf_sdio_interrupt_initialize(&interrupt, &bus,
                                        BCMF_SDIO_INTSTATUS) == -EINVAL);
  assert(bcmf_sdio_interrupt_initialize(&interrupt, &bus,
                                        BCMF_SDIO_INTSTATUS + 4u) == -EINVAL);

  setup(&interrupt);
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == 0 &&
         !function_pending);
  assert(bcmf_sdio_interrupt_ack(&interrupt) == -EINVAL);
  pending = 1u << 2;
  status = (1u << 16) | (1u << 17);
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == 1 &&
         function_pending && interrupt.pending == (1u << 16) &&
         interrupt.reads == 2u);
  assert(bcmf_sdio_interrupt_ack(&interrupt) == 0 &&
         (status & (1u << 16)) == 0 && (status & (1u << 17)) != 0 &&
         interrupt.pending == 0 && interrupt.clears == 1u &&
         ack_calls == 1u);
  assert(bcmf_sdio_interrupt_ack(&interrupt) == -EINVAL);

  setup(&interrupt);
  pending = 1u << 1;
  status = 1u << 16;
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == 0 &&
         !function_pending && interrupt.pending == 0);
  pending = 0;
  status = 1u << 16;
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == 0 &&
         !function_pending && interrupt.pending == 0);
  assert(bcmf_sdio_interrupt_ack(&interrupt) == -EINVAL);
  pending = 1u << 2;
  status = 1u << 15;
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == 0 &&
         !function_pending && interrupt.pending == 0);

  setup(&interrupt);
  pending_error = -EIO;
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == -EIO);
  pending_error = 0;
  status_read_error = -EIO;
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == -EIO);
  pending = 1u << 2;
  status = 1u << 16;
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == 1);
  status_write_error = -EIO;
  assert(bcmf_sdio_interrupt_ack(&interrupt) == -EUCLEAN &&
         interrupt.pending == (1u << 16) && status == (1u << 16));
  setup(&interrupt);
  pending = 1u << 2;
  status = 1u << 16;
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == 1);
  host_ack_error = -EIO;
  assert(bcmf_sdio_interrupt_ack(&interrupt) == -EUCLEAN &&
         status == 0 && interrupt.pending == (1u << 16));
  host_ack_error = 0;
  assert(bcmf_sdio_interrupt_ack(&interrupt) == 0 &&
         interrupt.pending == 0);

  puts("BCM43455 SDIO Function-2 interrupt tests passed.");
  return 0;
}
