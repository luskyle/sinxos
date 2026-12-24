/****************************************************************************
 * drivers/pci/pcie_msi_session.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "pcie_msi_session.h"

static int session_handler(void *context, unsigned int vector)
{
  struct pcie_msi_session_s *session = context;

  if (session == NULL || session->identity != session ||
      !session->ready || !session->active || session->fault ||
      vector != session->vector || session->handler == NULL)
    {
      return -EINVAL;
    }

  int ret = session->handler(session->handler_context, vector);
  return ret > 0 ? -EIO : ret;
}

int pcie_msi_session_initialize(
  struct pcie_msi_session_s *session,
  struct pcie_brcmstb_s *pcie,
  const struct bcm2711_pcie_msi_gic_ops_s *gic, void *gic_context,
  unsigned int gic_irq, unsigned int bus, unsigned int devfn,
  unsigned int capability_offset, unsigned int vector,
  bcm2711_pcie_msi_handler_t handler, void *handler_context)
{
  int ret;

  if (session == NULL || session->identity != NULL || pcie == NULL ||
      !pcie->msi_ready || !pcie->msi_receiver_enabled ||
      (pcie->msi_target_lo & 1u) == 0 || pcie->msi_target_hi != 0 ||
      (pcie->msi_target_lo & 3u) != 1u || vector >= 32 ||
      handler == NULL || capability_offset < 0x40 ||
      capability_offset > 0xf4 || (capability_offset & 3u) != 0)
    {
      return -EINVAL;
    }

  memset(session, 0, sizeof(*session));
  ret = pcie_brcmstb_msi_endpoint_initialize(&session->binding, pcie, bus,
                                             devfn, capability_offset);
  if (ret != 0)
    {
      return ret;
    }
  ret = bcm2711_pcie_msi_irq_initialize(&session->irq, pcie, gic_irq, gic,
                                        gic_context);
  if (ret != 0)
    {
      memset(session, 0, sizeof(*session));
      return ret;
    }
  ret = bcm2711_pcie_msi_irq_allocate(&session->irq, vector, session_handler,
                                      session);
  if (ret != 0)
    {
      memset(session, 0, sizeof(*session));
      return ret;
    }

  session->vector = vector;
  session->address = pcie->msi_target_lo & ~1u;
  session->data = (uint16_t)pcie->msi_data | (uint16_t)vector;
  session->handler = handler;
  session->handler_context = handler_context;
  session->identity = session;
  session->ready = true;
  return 0;
}

int pcie_msi_session_start(struct pcie_msi_session_s *session)
{
  int ret;

  if (session == NULL || session->identity != session ||
      !session->ready || session->active || session->fault)
    {
      return -EINVAL;
    }

  ret = bcm2711_pcie_msi_irq_start(&session->irq);
  if (ret != 0)
    {
      session->last_error = ret;
      session->fault = true;
      return ret;
    }
  ret = bcm2711_pcie_msi_irq_arm(&session->irq, session->vector);
  if (ret != 0)
    {
      session->last_error = ret;
      session->fault = true;
      return ret;
    }
  ret = pcie_msi_endpoint_start(&session->binding.endpoint,
                                session->address, session->data);
  if (ret != 0)
    {
      session->last_error = ret;
      int cleanup = bcm2711_pcie_msi_irq_stop(&session->irq);
      if (session->binding.endpoint.fault || cleanup != 0)
        {
          session->fault = true;
          return session->binding.endpoint.fault ? ret : cleanup;
        }
      return ret;
    }

  session->active = true;
  return 0;
}

int pcie_msi_session_stop(struct pcie_msi_session_s *session)
{
  int ret;
  int cleanup;

  if (session == NULL || session->identity != session ||
      !session->ready || session->fault)
    {
      return -EINVAL;
    }
  if (!session->active)
    {
      return 0;
    }

  ret = pcie_msi_endpoint_stop(&session->binding.endpoint);
  if (ret != 0)
    {
      session->last_error = ret;
      session->fault = true;
      return ret;
    }
  cleanup = bcm2711_pcie_msi_irq_stop(&session->irq);
  if (cleanup != 0)
    {
      session->last_error = cleanup;
      session->fault = true;
      return cleanup;
    }

  session->active = false;
  return 0;
}

int pcie_msi_session_recover(struct pcie_msi_session_s *session)
{
  int ret;

  if (session == NULL || session->identity != session ||
      !session->ready || !session->fault)
    {
      return -EINVAL;
    }
  if (session->binding.endpoint.owned)
    {
      ret = pcie_msi_endpoint_stop(&session->binding.endpoint);
      if (ret != 0)
        {
          return ret;
        }
    }
  ret = bcm2711_pcie_msi_irq_recover(&session->irq);
  if (ret != 0)
    {
      return ret;
    }
  session->active = false;
  session->fault = false;
  session->last_error = 0;
  return 0;
}

int pcie_msi_session_close(struct pcie_msi_session_s *session)
{
  int ret;

  if (session == NULL || session->identity != session ||
      !session->ready || session->fault || session->active)
    {
      return -EINVAL;
    }
  if (session->binding.endpoint.owned)
    {
      ret = pcie_msi_endpoint_close(&session->binding.endpoint);
      if (ret != 0)
        {
          session->fault = true;
          session->last_error = ret;
          return ret;
        }
    }
  ret = bcm2711_pcie_msi_irq_close(&session->irq);
  if (ret != 0)
    {
      session->fault = true;
      session->last_error = ret;
      return ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
