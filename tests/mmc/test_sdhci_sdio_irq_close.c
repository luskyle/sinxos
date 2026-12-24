/****************************************************************************
 * tests/mmc/test_sdhci_sdio_irq_close.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#define main sdhci_sdio_model_main
#include "test_sdhci_sdio.c"
#undef main

#include "drivers/mmc/sdhci_sdio_irq_close.h"

static unsigned int close_unregisters;
static int close_unregister_error;

static int close_unregister(void *context)
{
  (void)context;
  close_unregisters++;
  return close_unregister_error;
}

static void close_host(struct sdhci_sdio_host_s *host,
                       struct sdhci_sdio_event_ops_s *event)
{
  struct sdhci_sdio_ops_s ops =
    {
      .read = fake_read,
      .write = fake_write,
      .delay_us = fake_delay,
      .context = &fake
    };
  struct sdhci_sdio_info_s info;

  memset(&fake, 0, sizeof(fake));
  memset(host, 0, sizeof(*host));
  fake.cccr[0] = 2;
  fake.cccr[1] = 2;
  fake.cccr[2] = 0;
  fake.cis[0] = 0x10;
  fake.cis[1] = 0x0a;
  assert(sdhci_sdio_initialize(host, &ops, NULL, &info) == 0);
  fake.status_enable = 0x07ff0033u;
  assert(sdhci_sdio_enable_irq(host, event) == 0);
  assert(sdhci_sdio_enable_function_irq(host, 2u) == 0);
}

int main(void)
{
  struct sdhci_sdio_host_s host;
  struct sdhci_sdio_event_ops_s event =
    {
      .lock = event_lock,
      .unlock = event_unlock,
      .wait = event_wait,
      .notify = event_notify,
      .time_us = event_time,
      .context = &fake
    };

  assert(sdhci_sdio_irq_close(NULL, close_unregister, NULL) == -EINVAL);
  assert(sdhci_sdio_irq_close(&host, NULL, NULL) == -EINVAL);

  close_unregisters = 0;
  close_unregister_error = 0;
  close_host(&host, &event);
  fake.ignore_cccr_irq_write = 1;
  assert(sdhci_sdio_irq_close(&host, close_unregister, NULL) == -EIO);
  assert(host.irq_enabled && close_unregisters == 0);
  fake.ignore_cccr_irq_write = 0;
  assert(sdhci_sdio_irq_close(&host, close_unregister, NULL) == 0);
  assert(!host.irq_enabled && close_unregisters == 1);

  close_host(&host, &event);
  close_unregister_error = -EIO;
  assert(sdhci_sdio_irq_close(&host, close_unregister, NULL) == -EIO);
  assert(!host.irq_enabled && close_unregisters == 2);
  unsigned int cccr_writes = fake.cccr_writes;
  close_unregister_error = 0;
  assert(sdhci_sdio_irq_close(&host, close_unregister, NULL) == 0);
  assert(!host.irq_enabled && close_unregisters == 3 &&
         fake.cccr_writes == cccr_writes);

  puts("SDHCI SDIO IRQ close composition tests passed.");
  return 0;
}
