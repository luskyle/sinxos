/****************************************************************************
 * drivers/mmc/sdhci_sdio_irq_close.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"

#include "sdhci_sdio_irq_close.h"

int sdhci_sdio_irq_close(struct sdhci_sdio_host_s *host,
                         sdhci_sdio_irq_unregister_s unregister,
                         void *context)
{
  if (host == NULL || unregister == NULL)
    {
      return -EINVAL;
    }
  int ret = host->irq_enabled ?
            sdhci_sdio_recover_close(host) : 0;
  if (ret < 0)
    {
      return ret;
    }
  ret = unregister(context);
  if (ret < 0)
    {
      return ret;
    }
  return 0;
}
