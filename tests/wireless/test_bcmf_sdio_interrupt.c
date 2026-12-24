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
static uint32_t mask;
static unsigned int pending_calls;
static unsigned int ack_calls;
static int pending_error;
static int status_read_error;
static int status_write_error;
static int mask_read_error;
static int mask_write_error;
static int host_ack_error;
static int host_rearm_error;
static int enable_error;
static int disable_error;
static unsigned int enable_calls;
static unsigned int disable_calls;
static unsigned int rearm_calls;

int sdhci_sdio_enable_function_irq(struct sdhci_sdio_host_s *h,
                                   unsigned int function)
{
  assert(h == &host && (function == 1u || function == 2u));
  enable_calls++;
  return enable_error;
}

int sdhci_sdio_disable_function_irq(struct sdhci_sdio_host_s *h,
                                    unsigned int function)
{
  assert(h == &host && (function == 1u || function == 2u));
  disable_calls++;
  return disable_error;
}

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
  assert((status & mask) == 0);
  ack_calls++;
  return host_ack_error;
}

int sdhci_sdio_rearm_function_irq(struct sdhci_sdio_host_s *h)
{
  assert(h == &host);
  rearm_calls++;
  return host_rearm_error;
}

int bcmf_sdio_read32(struct bcmf_sdio_bus_s *b, uint32_t address,
                     uint32_t *value)
{
  assert(b == &bus && value != NULL && b->active);
  if (address == BCMF_SDIO_INTSTATUS)
    {
      if (status_read_error != 0)
        {
          int ret = status_read_error;
          status_read_error = 0;
          return ret;
        }
      *value = status;
      return 0;
    }
  assert(address == BCMF_SDIO_HOSTINTMASK);
  if (mask_read_error != 0)
    {
      int ret = mask_read_error;
      mask_read_error = 0;
      return ret;
    }
  *value = mask;
  return 0;
}

int bcmf_sdio_write32(struct bcmf_sdio_bus_s *b, uint32_t address,
                      uint32_t value)
{
  assert(b == &bus && b->active);
  if (address == BCMF_SDIO_INTSTATUS)
    {
      if (status_write_error != 0)
        {
          int ret = status_write_error;
          status_write_error = 0;
          return ret;
        }
      status &= ~value;
      return 0;
    }
  assert(address == BCMF_SDIO_HOSTINTMASK);
  if (mask_write_error != 0)
    {
      int ret = mask_write_error;
      mask_write_error = 0;
      return ret;
    }
  mask = value & BCMF_SDIO_I_HMB_SW_MASK;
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
  mask = 0;
  pending_calls = ack_calls = 0;
  pending_error = status_read_error = status_write_error = 0;
  mask_read_error = mask_write_error = 0;
  host_ack_error = 0;
  host_rearm_error = 0;
  enable_error = disable_error = 0;
  enable_calls = disable_calls = rearm_calls = 0;
}

static void setup(struct bcmf_sdio_interrupt_s *interrupt)
{
  reset();
  assert(bcmf_sdio_interrupt_initialize(interrupt, &bus,
                                        BCMF_SDIO_INTSTATUS) == 0);
  assert(bcmf_sdio_interrupt_enable(interrupt,
                                    BCMF_SDIO_I_HMB_SW_MASK) == 0);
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
         !function_pending && rearm_calls == 0);
  assert(bcmf_sdio_interrupt_ack(&interrupt) == -EINVAL);
  pending = 1u << 2;
  status = (1u << 6) | BCMF_SDIO_I_RI;
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == 1 &&
         function_pending && interrupt.pending == (1u << 6) &&
         interrupt.reads == 2u);
  assert(bcmf_sdio_interrupt_ack(&interrupt) == 0 &&
         (status & (1u << 6)) == 0 && (status & BCMF_SDIO_I_RI) != 0 &&
         interrupt.pending == 0 && interrupt.clears == 1u &&
         ack_calls == 1u);
  assert(bcmf_sdio_interrupt_ack(&interrupt) == -EINVAL);

  setup(&interrupt);
  /* A pending SDIO bit without a matching HOSTINTMASK-qualified device
   * event is not a source. */
  pending = 1u << 2;
  status = BCMF_SDIO_I_RI;
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == 0 &&
         !function_pending && interrupt.pending == 0 && rearm_calls == 0);
  /* The BCM43455 reports its interrupt through function 1; function 2 is
   * also accepted for parity with Linux brcmfmac. */
  pending = 1u << 1;
  status = 1u << 6;
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == 1 &&
         function_pending && interrupt.pending == (1u << 6));
  assert(bcmf_sdio_interrupt_ack(&interrupt) == 0 &&
         interrupt.pending == 0 && status == 0);
  pending = 0;
  status = 1u << 6;
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == 0 &&
         !function_pending && interrupt.pending == 0 && rearm_calls == 0);
  assert(bcmf_sdio_interrupt_ack(&interrupt) == -EINVAL);

  setup(&interrupt);
  pending_error = -EIO;
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == -EIO);
  pending_error = 0;
  status_read_error = -EIO;
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == -EIO);
  mask_read_error = -EIO;
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == -EIO);
  pending = 1u << 2;
  status = 1u << 6;
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == 1);
  status_write_error = -EIO;
  assert(bcmf_sdio_interrupt_ack(&interrupt) == -EUCLEAN &&
         interrupt.pending == (1u << 6) && status == (1u << 6));
  assert(bcmf_sdio_interrupt_ack(&interrupt) == 0 &&
         interrupt.pending == 0);

  setup(&interrupt);
  pending = 1u << 2;
  status = 1u << 6;
  assert(bcmf_sdio_interrupt_poll(&interrupt, &function_pending) == 1);
  host_ack_error = -EIO;
  assert(bcmf_sdio_interrupt_ack(&interrupt) == -EUCLEAN &&
         status == 0 && interrupt.pending == (1u << 6));
  host_ack_error = 0;
  assert(bcmf_sdio_interrupt_ack(&interrupt) == 0 &&
         interrupt.pending == 0);

  setup(&interrupt);
  assert(bcmf_sdio_interrupt_disable(&interrupt) == 0 && mask == 0);
  assert(bcmf_sdio_interrupt_disable(&interrupt) == 0);

  reset();
  assert(bcmf_sdio_interrupt_initialize(&interrupt, &bus,
                                        BCMF_SDIO_INTSTATUS) == 0);
  assert(bcmf_sdio_interrupt_start(&interrupt,
                                   BCMF_SDIO_I_HMB_SW_MASK) == 0 &&
         interrupt.armed && interrupt.enabled && enable_calls == 2);
  assert(bcmf_sdio_interrupt_stop(&interrupt) == 0 &&
         !interrupt.armed && !interrupt.enabled && disable_calls == 2 &&
         mask == 0);
  assert(bcmf_sdio_interrupt_stop(&interrupt) == 0 && disable_calls == 2);

  reset();
  assert(bcmf_sdio_interrupt_initialize(&interrupt, &bus,
                                        BCMF_SDIO_INTSTATUS) == 0);
  assert(bcmf_sdio_interrupt_enable(&interrupt,
                                    BCMF_SDIO_I_HMB_SW_MASK) == 0);
  assert(bcmf_sdio_interrupt_stop(&interrupt) == 0 &&
         !interrupt.enabled && mask == 0 && disable_calls == 0);

  reset();
  assert(bcmf_sdio_interrupt_initialize(&interrupt, &bus,
                                        BCMF_SDIO_INTSTATUS) == 0);
  enable_error = -EIO;
  assert(bcmf_sdio_interrupt_start(&interrupt,
                                   BCMF_SDIO_I_HMB_SW_MASK) == -EIO &&
         !interrupt.armed && !interrupt.enabled && mask == 0);
  enable_error = 0;
  assert(bcmf_sdio_interrupt_start(&interrupt,
                                   BCMF_SDIO_I_HMB_SW_MASK) == 0);
  disable_error = -EIO;
  assert(bcmf_sdio_interrupt_stop(&interrupt) == -EUCLEAN &&
         interrupt.armed && interrupt.enabled && mask != 0);
  disable_error = 0;
  assert(bcmf_sdio_interrupt_stop(&interrupt) == 0 &&
         !interrupt.armed && !interrupt.enabled && mask == 0);
  assert(bcmf_sdio_interrupt_enable(&interrupt, 0) == -EINVAL);
  assert(bcmf_sdio_interrupt_enable(&interrupt,
                                    BCMF_SDIO_I_CHIPACTIVE) == -EUCLEAN &&
         !interrupt.enabled);
  mask_write_error = -EIO;
  assert(bcmf_sdio_interrupt_enable(&interrupt,
                                    BCMF_SDIO_I_HMB_SW_MASK) == -EUCLEAN);
  mask_write_error = 0;
  assert(bcmf_sdio_interrupt_enable(&interrupt,
                                    BCMF_SDIO_I_HMB_SW_MASK) == 0);
  mask_write_error = -EIO;
  assert(bcmf_sdio_interrupt_disable(&interrupt) == -EUCLEAN);
  mask_write_error = 0;
  assert(bcmf_sdio_interrupt_disable(&interrupt) == 0);

  puts("BCM43455 SDIO Function-2 interrupt tests passed.");
  return 0;
}
