/* SPDX-License-Identifier: Apache-2.0 */

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/stddef.h"

#include "raspi4b_mmc_irq.h"

struct raspi4b_mmc_irq_client_s
{
  xcpt_t handler;
  void *arg;
};

static struct raspi4b_mmc_irq_client_s g_mmc_clients[2];
static int g_mmc_irq_attached;

static int mmc_irq_dispatch(int irq, void *context, void *arg)
{
  unsigned int i;
  int result = 0;
  int ret;

  (void)arg;
  if (irq != RASPI4B_MMC_IRQ)
    {
      return -EINVAL;
    }

  for (i = 0; i < 2; i++)
    {
      if (g_mmc_clients[i].handler != NULL)
        {
          ret = g_mmc_clients[i].handler(irq, context, g_mmc_clients[i].arg);
          if (result == 0 && ret < 0)
            {
              result = ret;
            }
        }
    }

  return result;
}

int raspi4b_mmc_irq_register(unsigned int controller, xcpt_t handler, void *arg)
{
  irqstate_t flags;
  int ret = 0;

  if (controller >= 2 || handler == NULL)
    {
      return -EINVAL;
    }

  flags = enter_critical_section();
  if (g_mmc_clients[controller].handler != NULL)
    {
      ret = -EBUSY;
    }
  else
    {
      if (!g_mmc_irq_attached)
        {
          ret = irq_attach(RASPI4B_MMC_IRQ, mmc_irq_dispatch, NULL);
          if (ret == 0)
            {
              g_mmc_irq_attached = 1;
            }
        }

      if (ret == 0)
        {
          g_mmc_clients[controller].handler = handler;
          g_mmc_clients[controller].arg = arg;
          up_enable_irq(RASPI4B_MMC_IRQ);
        }
    }

  leave_critical_section(flags);
  return ret;
}

int raspi4b_mmc_irq_unregister(unsigned int controller, xcpt_t handler,
                               void *arg)
{
  irqstate_t flags;
  int ret = 0;

  if (controller >= 2 || handler == NULL)
    {
      return -EINVAL;
    }

  flags = enter_critical_section();
  if (g_mmc_clients[controller].handler != handler ||
      g_mmc_clients[controller].arg != arg)
    {
      ret = -ENOENT;
    }
  else
    {
      g_mmc_clients[controller].handler = NULL;
      g_mmc_clients[controller].arg = NULL;
      if (g_mmc_clients[0].handler == NULL &&
          g_mmc_clients[1].handler == NULL)
        {
          up_disable_irq(RASPI4B_MMC_IRQ);
          ret = irq_detach(RASPI4B_MMC_IRQ);
          if (ret == 0)
            {
              g_mmc_irq_attached = 0;
            }
        }
    }

  leave_critical_section(flags);
  return ret;
}
