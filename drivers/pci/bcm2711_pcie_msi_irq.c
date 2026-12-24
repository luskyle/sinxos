/****************************************************************************
 * drivers/pci/bcm2711_pcie_msi_irq.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_pcie_msi_irq.h"

#define PCIE_MSI_INTR2_BASE       0x4500u
#define PCIE_MSI_INT_STATUS       0x0000u
#define PCIE_MSI_INT_CLR          0x0008u
#define PCIE_MSI_INT_MASK_SET     0x0010u
#define PCIE_MSI_INT_MASK_CLR     0x0014u
#define PCIE_MSI_ALL_VECTORS      0xffffffffu

static int bcm2711_msi_isr(int irq, void *context, void *argument);
static xcpt_t g_bcm2711_pcie_msi_isr = bcm2711_msi_isr;

static bool valid(const struct bcm2711_pcie_msi_irq_s *irq)
{
  return irq != NULL && irq->identity == irq && irq->ready &&
         irq->pcie != NULL && irq->pcie->io.read32 != NULL &&
         irq->pcie->io.write32 != NULL && irq->gic != NULL &&
         irq->gic->attach != NULL && irq->gic->detach != NULL &&
         irq->gic->enable != NULL && irq->gic->disable != NULL;
}

static int read32(struct bcm2711_pcie_msi_irq_s *irq,
                  uintptr_t offset, uint32_t *value)
{
  if (value == NULL || irq->pcie->io.read32 == NULL)
    {
      return -EINVAL;
    }
  *value = irq->pcie->io.read32(irq->pcie->io.arg,
                                irq->pcie->base + offset);
  return 0;
}

static int mask_and_clear(struct bcm2711_pcie_msi_irq_s *irq);

static int write32(struct bcm2711_pcie_msi_irq_s *irq,
                   uintptr_t offset, uint32_t value)
{
  if (irq->pcie->io.write32 == NULL)
    {
      return -EINVAL;
    }
  irq->pcie->io.write32(irq->pcie->io.arg, irq->pcie->base + offset, value);
  return 0;
}

static int quiesce(struct bcm2711_pcie_msi_irq_s *irq)
{
  int disable = 0;
  int mask;

  if (irq->attached)
    {
      disable = irq->gic->disable(irq->gic_context, irq->irq);
      if (disable > 0)
        {
          disable = -EIO;
        }
    }
  mask = mask_and_clear(irq);
  return disable != 0 ? disable : mask;
}

static int mask_and_clear(struct bcm2711_pcie_msi_irq_s *irq)
{
  uint32_t pending;
  int ret;

  ret = write32(irq, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_MASK_SET,
                PCIE_MSI_ALL_VECTORS);
  if (ret == 0)
    {
      for (unsigned int vector = 0; vector < 32; vector++)
        {
          irq->slots[vector].armed = false;
        }
    }
  if (ret == 0)
    {
      ret = write32(irq, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_CLR,
                    PCIE_MSI_ALL_VECTORS);
    }
  if (ret == 0)
    {
      ret = read32(irq, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_STATUS,
                   &pending);
      if (ret == 0 && pending != 0)
        {
          ret = -EUCLEAN;
        }
    }
  return ret;
}

static int fault(struct bcm2711_pcie_msi_irq_s *irq, int error)
{
  int cleanup;

  irq->fault = true;
  irq->last_error = error;
  irq->errors++;
  cleanup = quiesce(irq);
  if (cleanup != 0)
    {
      irq->last_error = cleanup;
      return cleanup;
    }
  return error;
}

static int bcm2711_msi_isr(int irqnum, void *context, void *argument)
{
  struct bcm2711_pcie_msi_irq_s *irq = argument;
  uint32_t observed;
  uint32_t pending;
  uint32_t allowed = 0;
  int ret;

  (void)context;
  if (!valid(irq) || !irq->attached || !irq->active ||
      irq->fault || irqnum != (int)irq->irq)
    {
      return -EINVAL;
    }

  irq->dispatches++;
  ret = read32(irq, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_STATUS, &pending);
  if (ret != 0)
    {
      return fault(irq, ret);
    }
  if (pending == 0)
    {
      return fault(irq, -ENOENT);
    }

  for (unsigned int vector = 0; vector < 32; vector++)
    {
      if ((pending & (1u << vector)) != 0 &&
          irq->slots[vector].used && irq->slots[vector].armed)
        {
          allowed |= 1u << vector;
        }
    }
  if (allowed != pending)
    {
      return fault(irq, -EUCLEAN);
    }
  observed = pending;

  /* Mask before clearing so a reasserted line cannot be dispatched while
   * callbacks run. Clear before callbacks so the source cannot be
   * acknowledged twice. */
  ret = write32(irq, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_MASK_SET,
                PCIE_MSI_ALL_VECTORS);
  if (ret == 0)
    {
      ret = write32(irq, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_CLR,
                    pending);
    }
  if (ret != 0)
    {
      return fault(irq, ret);
    }
  uint32_t verify;
  ret = read32(irq, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_STATUS, &verify);
  if (ret != 0 || verify != 0)
    {
      return fault(irq, ret != 0 ? ret : -EUCLEAN);
    }

  for (unsigned int vector = 0; vector < 32; vector++)
    {
      if ((observed & (1u << vector)) == 0)
        {
          continue;
        }
      ret = irq->slots[vector].handler(irq->slots[vector].context, vector);
      if (ret > 0)
        {
          ret = -EIO;
        }
      if (ret < 0)
        {
          return fault(irq, ret);
        }
      irq->handled++;
    }

  uint32_t restore = 0;
  for (unsigned int vector = 0; vector < 32; vector++)
    {
      if (irq->slots[vector].used && irq->slots[vector].armed)
        {
          restore |= 1u << vector;
        }
    }
  ret = write32(irq, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_MASK_CLR,
                restore);
  if (ret != 0)
    {
      return fault(irq, ret);
    }
  for (unsigned int vector = 0; vector < 32; vector++)
    {
      if ((restore & (1u << vector)) != 0)
        {
          irq->slots[vector].armed = true;
        }
    }
  return 0;
}

int bcm2711_pcie_msi_irq_initialize(
  struct bcm2711_pcie_msi_irq_s *irq, struct pcie_brcmstb_s *pcie,
  unsigned int gic_irq, const struct bcm2711_pcie_msi_gic_ops_s *gic,
  void *gic_context)
{
  if (irq == NULL || pcie == NULL || !pcie->msi_ready ||
      !pcie->msi_receiver_enabled || gic_irq == 0 || gic == NULL ||
      pcie->io.read32 == NULL || pcie->io.write32 == NULL ||
      gic->attach == NULL || gic->detach == NULL ||
      gic->enable == NULL || gic->disable == NULL)
    {
      return -EINVAL;
    }
  if (irq->identity != NULL)
    {
      return -EBUSY;
    }
  memset(irq, 0, sizeof(*irq));
  irq->identity = irq;
  irq->pcie = pcie;
  irq->gic = gic;
  irq->gic_context = gic_context;
  irq->irq = gic_irq;
  irq->ready = true;
  return 0;
}

int bcm2711_pcie_msi_irq_allocate(struct bcm2711_pcie_msi_irq_s *irq,
                                  unsigned int vector,
                                  bcm2711_pcie_msi_handler_t handler,
                                  void *context)
{
  if (!valid(irq) || irq->active || irq->fault || vector >= 32 || handler == NULL)
    {
      return -EINVAL;
    }
  if (irq->slots[vector].used)
    {
      return -EBUSY;
    }
  irq->slots[vector] = (struct bcm2711_pcie_msi_slot_s)
    { handler, context, true, false };
  return 0;
}

int bcm2711_pcie_msi_irq_free(struct bcm2711_pcie_msi_irq_s *irq,
                              unsigned int vector)
{
  if (!valid(irq) || irq->active || irq->fault || vector >= 32 ||
      !irq->slots[vector].used)
    {
      return -EINVAL;
    }
  memset(&irq->slots[vector], 0, sizeof(irq->slots[vector]));
  return 0;
}

int bcm2711_pcie_msi_irq_start(struct bcm2711_pcie_msi_irq_s *irq)
{
  int ret;

  if (!valid(irq) || irq->attached || irq->active || irq->fault)
    {
      return -EINVAL;
    }
  ret = mask_and_clear(irq);
  if (ret != 0)
    {
      return fault(irq, ret);
    }
  ret = irq->gic->attach(irq->gic_context, irq->irq,
                         g_bcm2711_pcie_msi_isr, irq);
  if (ret != 0)
    {
      return fault(irq, ret > 0 ? -EIO : ret);
    }
  irq->attached = true;
  ret = irq->gic->enable(irq->gic_context, irq->irq);
  if (ret != 0)
    {
      return fault(irq, ret > 0 ? -EIO : ret);
    }
  irq->active = true;
  return 0;
}

int bcm2711_pcie_msi_irq_arm(struct bcm2711_pcie_msi_irq_s *irq,
                             unsigned int vector)
{
  if (!valid(irq) || !irq->active || irq->fault || vector >= 32 ||
      !irq->slots[vector].used || irq->slots[vector].armed)
    {
      return -EINVAL;
    }
  uint32_t pending;
  int ret = read32(irq, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_STATUS,
                   &pending);
  if (ret == 0 && (pending & (1u << vector)) != 0)
    {
      return -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = write32(irq, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_MASK_CLR,
                    1u << vector);
    }
  if (ret != 0)
    {
      return fault(irq, ret);
    }
  irq->slots[vector].armed = true;
  return 0;
}

int bcm2711_pcie_msi_irq_stop(struct bcm2711_pcie_msi_irq_s *irq)
{
  int ret;

  if (!valid(irq) || irq->fault)
    {
      return irq != NULL && irq->fault ? -EUCLEAN : -EINVAL;
    }
  if (!irq->active && !irq->attached)
    {
      return 0;
    }
  ret = quiesce(irq);
  if (ret != 0)
    {
      return fault(irq, ret);
    }
  ret = irq->gic->detach(irq->gic_context, irq->irq,
                         g_bcm2711_pcie_msi_isr, irq);
  if (ret != 0)
    {
      return fault(irq, ret > 0 ? -EIO : ret);
    }
  irq->attached = false;
  irq->active = false;
  return 0;
}

int bcm2711_pcie_msi_irq_recover(struct bcm2711_pcie_msi_irq_s *irq)
{
  int ret;

  if (!valid(irq) || !irq->fault)
    {
      return -EINVAL;
    }
  ret = quiesce(irq);
  if (ret != 0)
    {
      return ret;
    }
  if (irq->attached)
    {
      ret = irq->gic->detach(irq->gic_context, irq->irq,
                             g_bcm2711_pcie_msi_isr, irq);
      if (ret != 0)
        {
          return ret;
        }
    }
  irq->attached = false;
  irq->active = false;
  irq->fault = false;
  irq->last_error = 0;
  return 0;
}

int bcm2711_pcie_msi_irq_close(struct bcm2711_pcie_msi_irq_s *irq)
{
  if (!valid(irq) || irq->fault || irq->active || irq->attached)
    {
      return -EINVAL;
    }
  memset(irq, 0, sizeof(*irq));
  return 0;
}

