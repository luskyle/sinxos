/****************************************************************************
 * drivers/wireless/bcmf_sdio_interrupt.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcmf_sdio_interrupt.h"

int bcmf_sdio_interrupt_initialize(struct bcmf_sdio_interrupt_s *interrupt,
                                   struct bcmf_sdio_bus_s *bus,
                                   uint32_t status_address)
{
  if (interrupt == NULL || bus == NULL || !bus->active ||
      status_address != BCMF_SDIO_INTSTATUS)
    {
      return -EINVAL;
    }
  memset(interrupt, 0, sizeof(*interrupt));
  interrupt->bus = bus;
  interrupt->status_address = status_address;
  interrupt->ready = true;
  return 0;
}

int bcmf_sdio_interrupt_poll(struct bcmf_sdio_interrupt_s *interrupt,
                             bool *function_pending)
{
  uint8_t pending = 0;
  uint32_t status = 0;
  int ret;

  if (interrupt == NULL || interrupt->bus == NULL ||
      !interrupt->ready || !interrupt->bus->active ||
      function_pending == NULL)
    {
      return -EINVAL;
    }
  ret = sdhci_sdio_function_irq_pending(interrupt->bus->host, &pending);
  if (ret < 0)
    {
      return ret;
    }
  ret = bcmf_sdio_read32(interrupt->bus, interrupt->status_address, &status);
  if (ret < 0)
    {
      return ret;
    }
  interrupt->reads++;
  /* Snapshot only a receive source that is also reported through Function 2.
   * An unqualified device I_RI remains owned by another consumer and must not
   * become eligible for this layer's acknowledge. */
  if ((pending & (1u << 2)) != 0 && (status & (1u << 16)) != 0)
    {
      interrupt->pending = 1u << 16;
      *function_pending = true;
      return 1;
    }
  interrupt->pending = 0;
  *function_pending = false;
  return 0;
}

int bcmf_sdio_interrupt_ack(struct bcmf_sdio_interrupt_s *interrupt)
{
  uint32_t remaining = 0;
  int ret;

  if (interrupt == NULL || interrupt->bus == NULL || !interrupt->ready ||
      !interrupt->bus->active || interrupt->pending == 0)
    {
      return -EINVAL;
    }
  ret = sdhci_sdio_function_irq_ack(interrupt->bus->host);
  if (ret < 0)
    {
      return -EUCLEAN;
    }
  ret = bcmf_sdio_write32(interrupt->bus, interrupt->status_address,
                          interrupt->pending);
  if (ret < 0)
    {
      return -EUCLEAN;
    }
  ret = bcmf_sdio_read32(interrupt->bus, interrupt->status_address,
                         &remaining);
  if (ret < 0 || (remaining & interrupt->pending) != 0)
    {
      return -EUCLEAN;
    }
  interrupt->pending = 0;
  interrupt->clears++;
  return 0;
}
