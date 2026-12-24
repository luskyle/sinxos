/****************************************************************************
 * drivers/pci/pcie_intx_session.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "pcie_intx_session.h"

static bool valid(const struct pcie_intx_session_s *session)
{
  return session != NULL && session->identity == session &&
         session->ready && session->gic != NULL &&
         session->gic->attach != NULL && session->gic->detach != NULL &&
         session->gic->enable != NULL && session->gic->disable != NULL &&
         session->handler != NULL;
}

static int session_handler(int irq, void *context, void *argument)
{
  struct pcie_intx_session_s *session = argument;

  (void)context;
  if (!valid(session) || !session->active || session->fault ||
      irq != (int)session->irq)
    {
      return -EINVAL;
    }
  int ret = session->handler(irq, context, session->handler_argument);
  return ret > 0 ? -EIO : ret;
}

static int normalize(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static int route_stop(struct pcie_intx_session_s *session)
{
  int ret = 0;

  if (session->gic_enabled)
    {
      ret = normalize(session->gic->disable(session->gic_context,
                                            session->irq));
      if (ret != 0)
        {
          return ret;
        }
      session->gic_enabled = false;
    }
  if (session->attached)
    {
      ret = normalize(session->gic->detach(session->gic_context,
                                           session->irq, session_handler,
                                           session));
      if (ret != 0)
        {
          return ret;
        }
      session->attached = false;
    }
  return 0;
}

static int failed(struct pcie_intx_session_s *session, int error)
{
  session->fault = true;
  session->last_error = error;
  return error;
}

int pcie_intx_session_initialize(
  struct pcie_intx_session_s *session, pcie_cfg16_s read16,
  int (*write16)(void *context, unsigned int offset, uint16_t value),
  void *context, const struct pcie_capability_list_s *capabilities,
  const struct pcie_intx_gic_ops_s *gic, void *gic_context,
  unsigned int irq, xcpt_t handler, void *handler_argument)
{
  int ret;

  if (session == NULL || session->identity != NULL || irq == 0 ||
      gic == NULL || gic->attach == NULL || gic->detach == NULL ||
      gic->enable == NULL || gic->disable == NULL || handler == NULL)
    {
      return -EINVAL;
    }
  memset(session, 0, sizeof(*session));
  ret = pcie_intx_state_initialize(&session->state, read16, write16,
                                   context, capabilities);
  if (ret != 0)
    {
      memset(session, 0, sizeof(*session));
      return ret;
    }
  session->gic = gic;
  session->gic_context = gic_context;
  session->irq = irq;
  session->handler = handler;
  session->handler_argument = handler_argument;
  session->identity = session;
  session->ready = true;
  return 0;
}

int pcie_intx_session_start(struct pcie_intx_session_s *session)
{
  int ret;

  if (!valid(session) || session->active || session->fault)
    {
      return -EINVAL;
    }
  ret = pcie_intx_state_prepare(&session->state);
  if (ret != 0)
    {
      session->last_error = ret;
      return ret;
    }
  ret = normalize(session->gic->attach(session->gic_context, session->irq,
                                       session_handler, session));
  if (ret != 0)
    {
      session->last_error = ret;
      return ret;
    }
  session->attached = true;
  ret = normalize(session->gic->enable(session->gic_context, session->irq));
  if (ret != 0)
    {
      int cleanup = route_stop(session);
      session->last_error = cleanup != 0 ? cleanup : ret;
      return cleanup != 0 ? failed(session, cleanup) : ret;
    }
  session->gic_enabled = true;
  ret = pcie_intx_state_enable(&session->state);
  if (ret != 0)
    {
      if (session->state.active)
        {
          int restore = pcie_intx_state_restore(&session->state);
          if (restore != 0)
            {
              return failed(session, restore);
            }
        }
      int cleanup = route_stop(session);
      session->last_error = cleanup != 0 ? cleanup : ret;
      return cleanup != 0 ? failed(session, cleanup) : ret;
    }
  session->active = true;
  return 0;
}

int pcie_intx_session_stop(struct pcie_intx_session_s *session)
{
  int ret;

  if (!valid(session) || session->fault)
    {
      return -EINVAL;
    }
  if (!session->active)
    {
      return 0;
    }
  if (session->state.active)
    {
      ret = pcie_intx_state_restore(&session->state);
      if (ret != 0)
        {
          return failed(session, ret);
        }
    }
  ret = route_stop(session);
  if (ret != 0)
    {
      return failed(session, ret);
    }
  session->active = false;
  return 0;
}

int pcie_intx_session_recover(struct pcie_intx_session_s *session)
{
  int ret;

  if (!valid(session) || !session->fault)
    {
      return -EINVAL;
    }
  if (session->state.active)
    {
      ret = pcie_intx_state_restore(&session->state);
      if (ret != 0)
        {
          session->last_error = ret;
          return ret;
        }
    }
  ret = route_stop(session);
  if (ret != 0)
    {
      session->last_error = ret;
      return ret;
    }
  session->active = false;
  session->fault = false;
  session->last_error = 0;
  return 0;
}

int pcie_intx_session_close(struct pcie_intx_session_s *session)
{
  if (!valid(session) || session->fault || session->active ||
      session->attached || session->gic_enabled || session->state.active)
    {
      return -EINVAL;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
