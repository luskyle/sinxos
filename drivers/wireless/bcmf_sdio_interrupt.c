/****************************************************************************
 * drivers/wireless/bcmf_sdio_interrupt.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcmf_sdio_interrupt.h"

#define BCMF_SDIO_IRQ_FUNC1 1u
#define BCMF_SDIO_IRQ_FUNC2 2u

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
  interrupt->mask_address = BCMF_SDIO_HOSTINTMASK;
  interrupt->ready = true;
  return 0;
}

int bcmf_sdio_interrupt_enable(struct bcmf_sdio_interrupt_s *interrupt,
                               uint32_t mask)
{
  uint32_t actual = 0;
  int ret;

  if (interrupt == NULL || interrupt->bus == NULL || !interrupt->ready ||
      !interrupt->bus->active || mask == 0)
    {
      return -EINVAL;
    }
  if (interrupt->enabled)
    {
      return -EBUSY;
    }
  ret = bcmf_sdio_write32(interrupt->bus, interrupt->mask_address, mask);
  if (ret == 0)
    {
      ret = bcmf_sdio_read32(interrupt->bus, interrupt->mask_address,
                             &actual);
    }
  if (ret < 0 || (actual & mask) != mask)
    {
      interrupt->enabled = false;
      return -EUCLEAN;
    }
  interrupt->enabled = true;
  return 0;
}

int bcmf_sdio_interrupt_disable(struct bcmf_sdio_interrupt_s *interrupt)
{
  uint32_t actual = 0;
  int ret;

  if (interrupt == NULL || interrupt->bus == NULL || !interrupt->ready ||
      !interrupt->bus->active)
    {
      return -EINVAL;
    }
  if (!interrupt->enabled)
    {
      return 0;
    }
  ret = bcmf_sdio_write32(interrupt->bus, interrupt->mask_address, 0);
  if (ret == 0)
    {
      ret = bcmf_sdio_read32(interrupt->bus, interrupt->mask_address,
                             &actual);
    }
  if (ret < 0 || actual != 0)
    {
      return -EUCLEAN;
    }
  interrupt->enabled = false;
  interrupt->pending = 0;
  return 0;
}

int bcmf_sdio_interrupt_start(struct bcmf_sdio_interrupt_s *interrupt,
                              uint32_t mask)
{
  int cleanup;
  int ret;

  if (interrupt == NULL || interrupt->bus == NULL || !interrupt->ready ||
      !interrupt->bus->active || interrupt->armed)
    {
      return -EINVAL;
    }
  ret = bcmf_sdio_interrupt_enable(interrupt, mask);
  if (ret < 0)
    {
      return ret;
    }
  /* The BCM43455 raises its host interrupt on SDIO function 1; Linux
   * brcmfmac claims both function 1 (real ISR) and function 2 (dummy).
   * Enabling only function 2 leaves CCCR.INTx reporting bit 1 and the host
   * CARD_INT never fires.
   */
  ret = sdhci_sdio_enable_function_irq(interrupt->bus->host,
                                       BCMF_SDIO_IRQ_FUNC1);
  if (ret == 0)
    {
      ret = sdhci_sdio_enable_function_irq(interrupt->bus->host,
                                           BCMF_SDIO_IRQ_FUNC2);
      if (ret < 0)
        {
          (void)sdhci_sdio_disable_function_irq(interrupt->bus->host,
                                                BCMF_SDIO_IRQ_FUNC1);
        }
    }
  if (ret < 0)
    {
      cleanup = bcmf_sdio_interrupt_disable(interrupt);
      return cleanup < 0 ? -EUCLEAN : ret;
    }
  interrupt->armed = true;
  return 0;
}

int bcmf_sdio_interrupt_stop(struct bcmf_sdio_interrupt_s *interrupt)
{
  int ret;

  if (interrupt == NULL || interrupt->bus == NULL || !interrupt->ready ||
      !interrupt->bus->active)
    {
      return -EINVAL;
    }
  if (!interrupt->armed && !interrupt->enabled)
    {
      return 0;
    }
  ret = 0;
  if (interrupt->armed)
    {
      ret = sdhci_sdio_disable_function_irq(interrupt->bus->host,
                                            BCMF_SDIO_IRQ_FUNC2);
      if (ret == 0)
        {
          ret = sdhci_sdio_disable_function_irq(interrupt->bus->host,
                                                BCMF_SDIO_IRQ_FUNC1);
        }
    }
  if (ret == 0)
    {
      ret = bcmf_sdio_interrupt_disable(interrupt);
    }
  if (ret < 0)
    {
      return -EUCLEAN;
    }
  interrupt->armed = false;
  return 0;
}

int bcmf_sdio_interrupt_poll(struct bcmf_sdio_interrupt_s *interrupt,
                             bool *function_pending)
{
  uint8_t pending = 0;
  uint32_t status = 0;
  uint32_t mask = 0;
  int ret;

  if (interrupt == NULL || interrupt->bus == NULL ||
      !interrupt->ready || !interrupt->enabled ||
      !interrupt->bus->active ||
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
  ret = bcmf_sdio_read32(interrupt->bus, interrupt->mask_address, &mask);
  if (ret < 0)
    {
      return ret;
    }
  interrupt->reads++;
  interrupt->last_pending = pending;
  interrupt->last_status = status;
  interrupt->last_mask = mask;
  /* Snapshot only status sources enabled in HOSTINTMASK and reported as
   * pending by the SDIO functions this layer owns. The BCM43455 reports
   * function 1 pending (bit 1) for the chip's intstatus; function 2 is kept
   * enabled for parity with Linux brcmfmac. A device bit owned by another
   * consumer must not become eligible for this layer's acknowledge.
   */
  if ((pending & ((1u << BCMF_SDIO_IRQ_FUNC1) |
                  (1u << BCMF_SDIO_IRQ_FUNC2))) != 0 &&
      (status & mask) != 0)
    {
      interrupt->pending = status & mask;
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
  ret = sdhci_sdio_function_irq_ack(interrupt->bus->host);
  if (ret < 0)
    {
      return -EUCLEAN;
    }
  interrupt->pending = 0;
  interrupt->clears++;
  return 0;
}
