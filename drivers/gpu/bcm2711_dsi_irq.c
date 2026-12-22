/****************************************************************************
 * drivers/gpu/bcm2711_dsi_irq.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_dsi_irq.h"

#define DSI0_INT_STAT 0x24u
#define DSI0_INT_EN   0x28u
#define DSI1_INT_STAT 0x30u
#define DSI1_INT_EN   0x34u

static int dsi_irq_handler(int irq, void *context, void *argument);

static bool dsi_irq_valid(const struct bcm2711_dsi_irq_s *session)
{
  return session != NULL && session->identity == session && session->ready &&
         session->dsi != NULL && session->dsi->identity == session->dsi &&
         session->dsi->ready && session->dsi->ops.read32 != NULL &&
         session->dsi->ops.write32 != NULL &&
         session->dsi->ops.barrier != NULL && session->gic != NULL &&
         session->gic->attach != NULL && session->gic->detach != NULL &&
         session->gic->enable != NULL && session->gic->disable != NULL;
}

static void dsi_irq_offsets(const struct bcm2711_dsi_irq_s *session,
                            uint32_t *stat, uint32_t *enable)
{
  if (session->dsi->config.variant == BCM2711_DSI1)
    {
      *stat = DSI1_INT_STAT;
      *enable = DSI1_INT_EN;
      return;
    }
  *stat = DSI0_INT_STAT;
  *enable = DSI0_INT_EN;
}

static int dsi_irq_read(struct bcm2711_dsi_irq_s *session, uint32_t offset,
                        uint32_t *value)
{
  int ret;

  if (value == NULL)
    {
      return -EINVAL;
    }
  ret = session->dsi->ops.read32(session->dsi->ops.context,
                                 session->dsi->base, offset, value);
  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret == 0 && *value == UINT32_MAX)
    {
      ret = -EIO;
    }
  return ret;
}

static int dsi_irq_write(struct bcm2711_dsi_irq_s *session, uint32_t offset,
                         uint32_t value)
{
  int ret = session->dsi->ops.write32(session->dsi->ops.context,
                                      session->dsi->base, offset, value);

  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret == 0)
    {
      session->dsi->ops.barrier(session->dsi->ops.context);
    }
  return ret;
}

static int dsi_irq_write_verify(struct bcm2711_dsi_irq_s *session,
                                uint32_t offset, uint32_t value)
{
  uint32_t actual;
  int ret = dsi_irq_write(session, offset, value);

  if (ret == 0)
    {
      ret = dsi_irq_read(session, offset, &actual);
    }
  return ret < 0 ? ret : actual == value ? 0 : -EUCLEAN;
}

static int dsi_irq_quiesce(struct bcm2711_dsi_irq_s *session, bool detach)
{
  uint32_t enable_offset;
  uint32_t stat_offset;
  uint32_t inten;
  uint32_t status;
  uint32_t verify;
  int ret;

  dsi_irq_offsets(session, &stat_offset, &enable_offset);
  if (!session->attached)
    {
      return 0;
    }
  ret = session->gic->disable(session->gic_context, session->irq);
  if (ret < 0)
    {
      return ret;
    }
  ret = dsi_irq_read(session, enable_offset, &inten);
  if (ret == 0)
    {
      ret = dsi_irq_write_verify(session, enable_offset,
                                 inten & ~session->owned_errors);
    }
  if (ret == 0)
    {
      ret = dsi_irq_read(session, stat_offset, &status);
    }
  if (ret == 0 && (status & session->owned_errors) != 0u)
    {
      ret = dsi_irq_write(session, stat_offset,
                          status & session->owned_errors);
      if (ret == 0)
        {
          ret = dsi_irq_read(session, stat_offset, &verify);
        }
      if (ret == 0 && (verify & session->owned_errors) != 0u)
        {
          ret = -EUCLEAN;
        }
    }
  if (ret == 0 && detach)
    {
      ret = session->gic->detach(session->gic_context, session->irq,
                                 dsi_irq_handler, session);
    }
  return ret;
}

static int dsi_irq_fault(struct bcm2711_dsi_irq_s *session, int error)
{
  session->fault = true;
  session->last_error = error;
  session->errors++;
  if (session->attached)
    {
      (void)session->gic->disable(session->gic_context, session->irq);
    }
  return error;
}

static int dsi_irq_handler(int irq, void *context, void *argument)
{
  struct bcm2711_dsi_irq_s *session = argument;
  irqstate_t flags;
  uint32_t status;
  uint32_t observed;
  uint32_t verify;
  uint32_t stat_offset;
  uint32_t enable_offset;
  int error;
  int ret;

  (void)context;
  if (!dsi_irq_valid(session) || !session->attached || !session->active)
    {
      return -EINVAL;
    }
  if ((unsigned int)irq != session->irq || session->fault)
    {
      return dsi_irq_fault(session, session->fault ? -EUCLEAN : -EINVAL);
    }

  session->dispatches++;
  dsi_irq_offsets(session, &stat_offset, &enable_offset);
  ret = dsi_irq_read(session, stat_offset, &status);
  if (ret < 0)
    {
      session->dsi->fault = true;
      session->dsi->last_error = ret;
      return dsi_irq_fault(session, ret);
    }
  observed = status & session->owned_errors;
  if (observed == 0u)
    {
      return dsi_irq_fault(session, -ENOENT);
    }
  ret = dsi_irq_write(session, stat_offset, observed);
  if (ret == 0)
    {
      ret = dsi_irq_read(session, stat_offset, &verify);
    }
  if (ret < 0)
    {
      session->dsi->fault = true;
      session->dsi->last_error = ret;
      return dsi_irq_fault(session, ret);
    }
  if ((verify & observed) != 0u)
    {
      session->dsi->fault = true;
      session->dsi->last_error = -EUCLEAN;
      return dsi_irq_fault(session, -EUCLEAN);
    }

  flags = enter_critical_section();
  session->pending_errors |= observed;
  session->observed_errors |= observed;
  leave_critical_section(flags);

  error = (observed & ~session->timeout_errors) != 0u ? -EIO : -ETIMEDOUT;
  session->dsi->fault = true;
  session->dsi->last_error = error;
  ret = dsi_irq_fault(session, error);
  if (session->notify != NULL)
    {
      session->notify(session->notify_context, observed);
    }
  return ret;
}

int bcm2711_dsi_irq_initialize(
  struct bcm2711_dsi_irq_s *session, struct bcm2711_dsi_s *dsi,
  unsigned int irq, const struct bcm2711_dsi_irq_gic_ops_s *gic,
  void *gic_context)
{
  struct bcm2711_dsi_irq_s local;

  if (session == NULL || dsi == NULL || dsi->identity != dsi || !dsi->ready ||
      dsi->ops.read32 == NULL || dsi->ops.write32 == NULL ||
      dsi->ops.barrier == NULL ||
      (dsi->config.variant != BCM2711_DSI0 &&
       dsi->config.variant != BCM2711_DSI1) || irq == 0u || irq >= 1020u ||
      gic == NULL || gic->attach == NULL || gic->detach == NULL ||
      gic->enable == NULL || gic->disable == NULL ||
      dsi->interrupt_owner != NULL)
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }

  memset(&local, 0, sizeof(local));
  local.dsi = dsi;
  local.gic = gic;
  local.gic_context = gic_context;
  local.irq = irq;
  local.owned_errors = dsi->config.variant == BCM2711_DSI1 ?
                       BCM2711_DSI_IRQ1_ERRORS : BCM2711_DSI_IRQ0_ERRORS;
  local.timeout_errors = dsi->config.variant == BCM2711_DSI1 ?
                         BCM2711_DSI_IRQ1_TIMEOUTS :
                         BCM2711_DSI_IRQ0_TIMEOUTS;
  local.identity = session;
  local.ready = true;
  *session = local;
  return 0;
}

int bcm2711_dsi_irq_start(struct bcm2711_dsi_irq_s *session)
{
  uint32_t stat_offset;
  uint32_t enable_offset;
  uint32_t status;
  uint32_t saved;
  uint32_t verify;
  int ret;

  if (!dsi_irq_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->dsi->fault)
    {
      return -EUCLEAN;
    }
  if (!session->dsi->active || session->attached || session->active ||
      session->dsi->interrupt_owner != NULL)
    {
      return -EBUSY;
    }

  ret = session->gic->attach(session->gic_context, session->irq,
                             dsi_irq_handler, session);
  if (ret < 0)
    {
      return dsi_irq_fault(session, ret);
    }
  session->attached = true;
  session->dsi->interrupt_owner = session;
  ret = session->gic->disable(session->gic_context, session->irq);
  dsi_irq_offsets(session, &stat_offset, &enable_offset);
  if (ret == 0)
    {
      ret = dsi_irq_read(session, enable_offset, &saved);
    }
  if (ret == 0)
    {
      session->saved_inten = saved;
      ret = dsi_irq_write_verify(session, enable_offset, 0u);
    }
  if (ret == 0)
    {
      ret = dsi_irq_read(session, stat_offset, &status);
    }
  if (ret == 0 && (status & session->owned_errors) != 0u)
    {
      ret = dsi_irq_write(session, stat_offset,
                          status & session->owned_errors);
      if (ret == 0)
        {
          ret = dsi_irq_read(session, stat_offset, &verify);
        }
      if (ret == 0 && (verify & session->owned_errors) != 0u)
        {
          ret = -EUCLEAN;
        }
    }
  if (ret == 0)
    {
      ret = dsi_irq_write_verify(session, enable_offset,
                                 session->owned_errors);
    }
  if (ret == 0)
    {
      ret = session->gic->enable(session->gic_context, session->irq);
    }
  if (ret < 0)
    {
      return dsi_irq_fault(session, ret);
    }
  session->active = true;
  return 0;
}

int bcm2711_dsi_irq_stop(struct bcm2711_dsi_irq_s *session)
{
  uint32_t stat_offset;
  uint32_t enable_offset;
  uint32_t status;
  uint32_t observed;
  uint32_t verify;
  int ret;

  if (!dsi_irq_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (!session->attached)
    {
      return 0;
    }

  dsi_irq_offsets(session, &stat_offset, &enable_offset);
  ret = session->gic->disable(session->gic_context, session->irq);
  if (ret == 0)
    {
      ret = dsi_irq_read(session, enable_offset, &verify);
    }
  if (ret == 0 && verify != session->owned_errors)
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = dsi_irq_read(session, stat_offset, &status);
    }
  observed = ret == 0 ? status & session->owned_errors : 0u;
  if (ret == 0 && observed != 0u)
    {
      ret = dsi_irq_write(session, stat_offset, observed);
      if (ret == 0)
        {
          ret = dsi_irq_read(session, stat_offset, &verify);
        }
      if (ret == 0 && (verify & observed) != 0u)
        {
          ret = -EUCLEAN;
        }
      if (ret == 0)
        {
          session->pending_errors |= observed;
          session->observed_errors |= observed;
          session->dsi->fault = true;
          session->dsi->last_error = -EIO;
          ret = -EIO;
        }
    }
  if (ret == 0)
    {
      ret = dsi_irq_write_verify(session, enable_offset,
                                 session->saved_inten);
    }
  if (ret == 0)
    {
      ret = session->gic->detach(session->gic_context, session->irq,
                                 dsi_irq_handler, session);
    }
  if (ret < 0)
    {
      return dsi_irq_fault(session, ret);
    }
  session->active = false;
  session->attached = false;
  session->dsi->interrupt_owner = NULL;
  return 0;
}

int bcm2711_dsi_irq_close(struct bcm2711_dsi_irq_s *session)
{
  int ret;

  if (!dsi_irq_valid(session))
    {
      return -ENODEV;
    }
  ret = bcm2711_dsi_irq_stop(session);
  if (ret < 0)
    {
      return ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_dsi_irq_recover_close(struct bcm2711_dsi_irq_s *session)
{
  int ret;

  if (!dsi_irq_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  ret = dsi_irq_quiesce(session, true);
  if (ret < 0)
    {
      return dsi_irq_fault(session, ret);
    }
  session->dsi->interrupt_owner = NULL;
  memset(session, 0, sizeof(*session));
  return 0;
}

void bcm2711_dsi_irq_set_notify(
  struct bcm2711_dsi_irq_s *session,
  void (*notify)(void *context, uint32_t errors), void *context)
{
  irqstate_t flags;

  if (!dsi_irq_valid(session))
    {
      return;
    }
  flags = enter_critical_section();
  session->notify = notify;
  session->notify_context = notify == NULL ? NULL : context;
  leave_critical_section(flags);
}

uint32_t bcm2711_dsi_irq_take(struct bcm2711_dsi_irq_s *session,
                               uint32_t mask)
{
  irqstate_t flags;
  uint32_t errors;

  if (!dsi_irq_valid(session))
    {
      return 0;
    }
  flags = enter_critical_section();
  errors = session->pending_errors & mask;
  session->pending_errors &= ~mask;
  leave_critical_section(flags);
  return errors;
}

uint32_t bcm2711_dsi_irq_peek(const struct bcm2711_dsi_irq_s *session,
                               uint32_t mask)
{
  return dsi_irq_valid(session) ? session->pending_errors & mask : 0u;
}
