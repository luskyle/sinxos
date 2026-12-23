/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_l2.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_hdmi_l2.h"

static const uint32_t g_port_mask[BCM2711_HDMI_L2_PORTS] =
{
  UINT32_C(0x0000003f), /* HDMI0: lines 0..5 */
  UINT32_C(0x00000fc0)  /* HDMI1: lines 8,7,6,9,10,11 */
};

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static bool valid(const struct bcm2711_hdmi_l2_s *l2)
{
  return l2 != NULL && l2->identity == l2;
}

static bool session_valid(const struct bcm2711_hdmi_l2_session_s *session)
{
  return session != NULL && session->active && valid(session->controller) &&
         session->port < BCM2711_HDMI_L2_PORTS &&
         session->controller->session[session->port] == session;
}

static uint32_t port_mask(const struct bcm2711_hdmi_l2_session_s *session)
{
  return g_port_mask[session->port];
}

static int read_register(struct bcm2711_hdmi_l2_s *l2, unsigned int offset,
                         uint32_t *value)
{
  int ret = normal(l2->ops.read(l2->ops.context, offset, value));
  l2->ops.barrier(l2->ops.context);
  return ret;
}

static int write_register(struct bcm2711_hdmi_l2_s *l2, unsigned int offset,
                          uint32_t value)
{
  int ret = normal(l2->ops.write(l2->ops.context, offset, value));
  l2->ops.barrier(l2->ops.context);
  return ret;
}

static int verify_mask(struct bcm2711_hdmi_l2_s *l2, uint32_t expected)
{
  uint32_t value;
  int ret = read_register(l2, BCM2711_HDMI_L2_MASK_STATUS, &value);
  if (ret < 0)
    {
      return ret;
    }
  return value == expected ? 0 : -EUCLEAN;
}

static int verify_status_clear(struct bcm2711_hdmi_l2_s *l2,
                               uint32_t owned, uint32_t cleared)
{
  uint32_t value;
  int ret = read_register(l2, BCM2711_HDMI_L2_STATUS, &value);
  if (ret < 0)
    {
      return ret;
    }
  (void)owned;
  return (value & cleared) == 0u ? 0 : -EUCLEAN;
}

static int fault(struct bcm2711_hdmi_l2_s *l2,
                 struct bcm2711_hdmi_l2_session_s *session, int error)
{
  l2->fault = true;
  if (l2->fault_port != BCM2711_HDMI_L2_PORTS)
    {
      l2->fault_port = session->port;
    }
  return normal(error);
}

static void parent_mark_fault(struct bcm2711_hdmi_l2_s *l2)
{
  l2->fault = true;
  l2->fault_port = BCM2711_HDMI_L2_PORTS;
}

static int set_mask(struct bcm2711_hdmi_l2_session_s *session, bool recover)
{
  struct bcm2711_hdmi_l2_s *l2 = session->controller;
  uint32_t owned = port_mask(session);
  uint32_t value;
  uint32_t target;
  int ret;

  ret = read_register(l2, BCM2711_HDMI_L2_MASK_STATUS, &value);
  if (ret < 0)
    {
      return fault(l2, session, ret);
    }
  if (((value ^ l2->current_mask) & ~owned) != 0u ||
      (!recover && value != l2->current_mask))
    {
      return fault(l2, session, -EUCLEAN);
    }
  target = value | owned;
  if (value != target)
    {
      ret = write_register(l2, BCM2711_HDMI_L2_MASK_SET, owned);
      if (ret < 0)
        {
          return fault(l2, session, ret);
        }
    }
  ret = verify_mask(l2, target);
  if (ret < 0)
    {
      return fault(l2, session, ret);
    }
  l2->current_mask = target;
  session->unmasked &= ~owned;
  session->masked = session->unmasked == 0u;
  return 0;
}

static int clear_masked(struct bcm2711_hdmi_l2_session_s *session)
{
  struct bcm2711_hdmi_l2_s *l2 = session->controller;
  uint32_t owned = port_mask(session);
  uint32_t pending;
  int ret;

  if ((l2->current_mask & owned) != owned)
    {
      return -EPERM;
    }
  ret = read_register(l2, BCM2711_HDMI_L2_STATUS, &pending);
  if (ret < 0)
    {
      return fault(l2, session, ret);
    }
  pending &= owned;
  if (pending != 0u)
    {
      ret = write_register(l2, BCM2711_HDMI_L2_CLEAR, pending);
      if (ret < 0)
        {
          return fault(l2, session, ret);
        }
      ret = verify_status_clear(l2, owned, pending);
      if (ret < 0)
        {
          return fault(l2, session, ret);
        }
    }
  return 0;
}

int bcm2711_hdmi_l2_initialize(struct bcm2711_hdmi_l2_s *l2,
                               const struct bcm2711_hdmi_l2_ops_s *ops)
{
  uint32_t status;
  uint32_t mask;
  int ret;

  if (l2 == NULL || ops == NULL || !ops->read || !ops->write ||
      !ops->barrier || l2->identity != NULL)
    {
      return -EINVAL;
    }
  memset(l2, 0, sizeof(*l2));
  l2->ops = *ops;
  l2->identity = l2;
  ret = read_register(l2, BCM2711_HDMI_L2_STATUS, &status);
  if (ret == 0)
    {
      ret = read_register(l2, BCM2711_HDMI_L2_MASK_STATUS, &mask);
    }
  if (ret < 0)
    {
      memset(l2, 0, sizeof(*l2));
      return ret;
    }
  l2->original_mask = mask;
  l2->current_mask = mask;
  return 0;
}

int bcm2711_hdmi_l2_acquire(struct bcm2711_hdmi_l2_s *l2,
                            struct bcm2711_hdmi_l2_session_s *session,
                            unsigned int port)
{
  uint32_t owned;
  uint32_t actual;
  int ret;

  if (!valid(l2) || session == NULL || port >= BCM2711_HDMI_L2_PORTS)
    {
      return -EINVAL;
    }
  if (l2->fault)
    {
      return -EUCLEAN;
    }
  if (session->active || session->controller != NULL ||
      l2->session[port] != NULL)
    {
      return -EBUSY;
    }
  owned = g_port_mask[port];
  if ((l2->current_mask & owned) != owned)
    {
      return -EBUSY;
    }

  session->controller = l2;
  session->port = port;
  session->active = true;
  session->unmasked = 0u;
  session->masked = true;
  l2->session[port] = session;
  ret = read_register(l2, BCM2711_HDMI_L2_MASK_STATUS, &actual);
  if (ret < 0)
    {
      return fault(l2, session, ret);
    }
  if (actual != l2->current_mask || (actual & owned) != owned)
    {
      return fault(l2, session, -EUCLEAN);
    }
  return 0;
}

int bcm2711_hdmi_l2_mask_bits(struct bcm2711_hdmi_l2_session_s *session,
                              uint32_t bits)
{
  struct bcm2711_hdmi_l2_s *l2;
  uint32_t owned;
  uint32_t value;
  uint32_t target;
  int ret;

  if (!session_valid(session) || bits == 0u)
    {
      return !session_valid(session) ? -ENOENT : -EINVAL;
    }
  l2 = session->controller;
  if (l2->fault)
    {
      return -EUCLEAN;
    }
  if (l2->parent_enabled)
    {
      return -EBUSY;
    }
  owned = port_mask(session);
  if ((bits & ~owned) != 0u)
    {
      return -EINVAL;
    }
  ret = read_register(l2, BCM2711_HDMI_L2_MASK_STATUS, &value);
  if (ret < 0)
    {
      return fault(l2, session, ret);
    }
  if (value != l2->current_mask)
    {
      return fault(l2, session, -EUCLEAN);
    }
  target = value | bits;
  if (target != value)
    {
      ret = write_register(l2, BCM2711_HDMI_L2_MASK_SET, bits);
      if (ret < 0)
        {
          return fault(l2, session, ret);
        }
      ret = verify_mask(l2, target);
      if (ret < 0)
        {
          return fault(l2, session, ret);
        }
    }
  l2->current_mask = target;
  session->unmasked &= ~bits;
  session->masked = session->unmasked == 0u;
  return 0;
}

int bcm2711_hdmi_l2_unmask_bits(struct bcm2711_hdmi_l2_session_s *session,
                                uint32_t bits)
{
  struct bcm2711_hdmi_l2_s *l2;
  uint32_t owned;
  uint32_t value;
  uint32_t target;
  int ret;

  if (!session_valid(session) || bits == 0u)
    {
      return !session_valid(session) ? -ENOENT : -EINVAL;
    }
  l2 = session->controller;
  if (l2->fault)
    {
      return -EUCLEAN;
    }
  if (l2->parent_enabled)
    {
      return -EBUSY;
    }
  owned = port_mask(session);
  if ((bits & ~owned) != 0u)
    {
      return -EINVAL;
    }
  ret = read_register(l2, BCM2711_HDMI_L2_MASK_STATUS, &value);
  if (ret < 0)
    {
      return fault(l2, session, ret);
    }
  if (value != l2->current_mask || (value & bits) != bits)
    {
      return fault(l2, session, -EUCLEAN);
    }
  target = value & ~bits;
  if (target != value)
    {
      ret = write_register(l2, BCM2711_HDMI_L2_MASK_CLEAR, bits);
      if (ret < 0)
        {
          return fault(l2, session, ret);
        }
      ret = verify_mask(l2, target);
      if (ret < 0)
        {
          return fault(l2, session, ret);
        }
    }
  l2->current_mask = target;
  session->unmasked |= bits;
  session->masked = session->unmasked == 0u;
  return 0;
}

int bcm2711_hdmi_l2_mask(struct bcm2711_hdmi_l2_session_s *session)
{
  if (!session_valid(session))
    {
      return -ENOENT;
    }
  if (session->controller->fault)
    {
      return -EUCLEAN;
    }
  if (session->controller->parent_enabled)
    {
      return -EBUSY;
    }
  return set_mask(session, false);
}

int bcm2711_hdmi_l2_unmask(struct bcm2711_hdmi_l2_session_s *session)
{
  if (!session_valid(session))
    {
      return -ENOENT;
    }
  return bcm2711_hdmi_l2_unmask_bits(session, port_mask(session));
}

int bcm2711_hdmi_l2_clear(struct bcm2711_hdmi_l2_session_s *session)
{
  if (!session_valid(session))
    {
      return -ENOENT;
    }
  if (session->controller->fault)
    {
      return -EUCLEAN;
    }
  if (session->controller->parent_enabled)
    {
      return -EBUSY;
    }
  return clear_masked(session);
}

int bcm2711_hdmi_l2_take(struct bcm2711_hdmi_l2_session_s *session,
                         uint32_t *pending)
{
  struct bcm2711_hdmi_l2_s *l2;
  uint32_t status;
  uint32_t observed;
  int ret;

  if (!session_valid(session) || pending == NULL)
    {
      return !session_valid(session) ? -ENOENT : -EINVAL;
    }
  l2 = session->controller;
  if (l2->fault)
    {
      return -EUCLEAN;
    }
  ret = read_register(l2, BCM2711_HDMI_L2_STATUS, &status);
  if (ret < 0)
    {
      return fault(l2, session, ret);
    }
  observed = status & session->unmasked;
  if (observed != 0u)
    {
      ret = write_register(l2, BCM2711_HDMI_L2_CLEAR, observed);
      if (ret < 0)
        {
          return fault(l2, session, ret);
        }
    }
  *pending = observed;
  return 0;
}

static void release_session(struct bcm2711_hdmi_l2_session_s *session)
{
  struct bcm2711_hdmi_l2_s *l2 = session->controller;

  l2->session[session->port] = NULL;
  session->controller = NULL;
  session->port = 0u;
  session->active = false;
  session->unmasked = 0u;
  session->masked = false;
}

int bcm2711_hdmi_l2_stop(struct bcm2711_hdmi_l2_session_s *session)
{
  int ret;

  if (!session_valid(session))
    {
      return -ENOENT;
    }
  if (session->controller->fault)
    {
      return -EUCLEAN;
    }
  if (session->controller->parent_enabled)
    {
      return -EBUSY;
    }
  ret = set_mask(session, false);
  if (ret == 0)
    {
      ret = clear_masked(session);
    }
  if (ret < 0)
    {
      return ret;
    }
  release_session(session);
  return 0;
}

int bcm2711_hdmi_l2_recover_close(
  struct bcm2711_hdmi_l2_session_s *session)
{
  struct bcm2711_hdmi_l2_s *l2;
  int ret;

  if (!session_valid(session))
    {
      return -ENOENT;
    }
  l2 = session->controller;
  if (!l2->fault)
    {
      return -EBUSY;
    }
  if (l2->fault_port != session->port)
    {
      return -EUCLEAN;
    }
  ret = set_mask(session, true);
  if (ret == 0)
    {
      ret = clear_masked(session);
    }
  if (ret < 0)
    {
      return ret;
    }
  l2->fault = false;
  release_session(session);
  return 0;
}

int bcm2711_hdmi_l2_set_dispatch(struct bcm2711_hdmi_l2_session_s *session,
                                bcm2711_hdmi_l2_dispatch_t dispatch,
                                void *context)
{
  if (!session_valid(session) || session->controller->fault)
    {
      return !session_valid(session) ? -ENOENT : -EUCLEAN;
    }
  if (!session->masked)
    {
      return -EBUSY;
    }
  session->dispatch = dispatch;
  session->dispatch_context = context;
  return 0;
}

static int parent_fail(struct bcm2711_hdmi_l2_s *l2,
                       unsigned int port, int error)
{
  int ret = l2->gic.disable(l2->gic_context, BCM2711_HDMI_L2_GIC_IRQ);
  if (ret == 0)
    {
      l2->parent_enabled = false;
    }
  parent_mark_fault(l2);
  (void)port;
  return error < 0 ? error : -EIO;
}

static int parent_isr(int irq, void *context, void *argument)
{
  struct bcm2711_hdmi_l2_s *l2 = argument;
  uint32_t status;
  uint32_t mask;
  bool delivered = false;
  unsigned int port;
  unsigned int spurious_port = 0u;
  int ret;

  (void)irq;
  (void)context;
  if (!valid(l2) || !l2->parent_attached || !l2->parent_enabled ||
      l2->fault)
    {
      return -EINVAL;
    }
  ret = read_register(l2, BCM2711_HDMI_L2_STATUS, &status);
  if (ret == 0)
    {
      ret = read_register(l2, BCM2711_HDMI_L2_MASK_STATUS, &mask);
    }
  if (ret == 0 && mask != l2->current_mask)
    {
      ret = -EUCLEAN;
    }
  if (ret < 0)
    {
      return parent_fail(l2, 0u, ret);
    }

  for (port = 0; port < BCM2711_HDMI_L2_PORTS; port++)
    {
      struct bcm2711_hdmi_l2_session_s *session = l2->session[port];
      uint32_t pending;

      if (session == NULL || session->unmasked == 0u)
        {
          continue;
        }
      if (spurious_port == 0u)
        {
          spurious_port = port + 1u;
        }
      pending = status & session->unmasked;
      if (pending == 0u)
        {
          continue;
        }
      ret = write_register(l2, BCM2711_HDMI_L2_CLEAR, pending);
      if (ret < 0)
        {
          return parent_fail(l2, port, ret);
        }
      delivered = true;
      if (session->dispatch != NULL)
        {
          ret = session->dispatch(session->dispatch_context, pending);
          if (ret < 0)
            {
              return parent_fail(l2, port, ret);
            }
        }
    }
  if (!delivered)
    {
      return parent_fail(l2, spurious_port == 0u ? 0u : spurious_port - 1u,
                         -ENOENT);
    }
  return 0;
}

int bcm2711_hdmi_l2_parent_attach(
  struct bcm2711_hdmi_l2_s *l2,
  const struct bcm2711_hdmi_l2_gic_ops_s *gic, void *context)
{
  uint32_t mask;
  int ret;

  if (!valid(l2) || gic == NULL || !gic->attach || !gic->detach ||
      !gic->enable || !gic->disable)
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (l2->fault)
    {
      return -EUCLEAN;
    }
  if (l2->parent_attached)
    {
      return -EBUSY;
    }
  ret = read_register(l2, BCM2711_HDMI_L2_MASK_STATUS, &mask);
  if (ret < 0)
    {
      return ret;
    }
  if (mask != UINT32_MAX)
    {
      return -EBUSY;
    }
  l2->gic = *gic;
  l2->gic_context = context;
  ret = l2->gic.attach(context, BCM2711_HDMI_L2_GIC_IRQ, parent_isr, l2);
  if (ret < 0)
    {
      memset(&l2->gic, 0, sizeof(l2->gic));
      l2->gic_context = NULL;
      return ret;
    }
  l2->parent_attached = true;
  return 0;
}

int bcm2711_hdmi_l2_parent_enable(struct bcm2711_hdmi_l2_s *l2)
{
  uint32_t active = 0u;
  uint32_t mask;
  unsigned int port;
  int ret;

  if (!valid(l2))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (l2->fault)
    {
      return -EUCLEAN;
    }
  if (!l2->parent_attached || l2->parent_enabled)
    {
      return l2->parent_enabled ? -EBUSY : -EINVAL;
    }
  ret = read_register(l2, BCM2711_HDMI_L2_MASK_STATUS, &mask);
  if (ret < 0)
    {
      return fault(l2, l2->session[0] ? l2->session[0] : l2->session[1], ret);
    }
  if (mask != l2->current_mask)
    {
      return fault(l2, l2->session[0] ? l2->session[0] : l2->session[1], -EUCLEAN);
    }
  for (port = 0; port < BCM2711_HDMI_L2_PORTS; port++)
    {
      if (l2->session[port] != NULL && l2->session[port]->unmasked != 0u)
        {
          if (l2->session[port]->dispatch == NULL)
            {
              return -EINVAL;
            }
          active |= l2->session[port]->unmasked;
        }
    }
  if (active == 0u)
    {
      return -EINVAL;
    }
  ret = l2->gic.enable(l2->gic_context, BCM2711_HDMI_L2_GIC_IRQ);
  if (ret < 0)
    {
      parent_mark_fault(l2);
      return ret;
    }
  l2->parent_enabled = true;
  return 0;
}

int bcm2711_hdmi_l2_parent_disable(struct bcm2711_hdmi_l2_s *l2)
{
  int ret;

  if (!valid(l2))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!l2->parent_attached)
    {
      return l2->parent_enabled ? -EUCLEAN : -EINVAL;
    }
  if (!l2->parent_enabled)
    {
      return 0;
    }
  ret = l2->gic.disable(l2->gic_context, BCM2711_HDMI_L2_GIC_IRQ);
  if (ret < 0)
    {
      parent_mark_fault(l2);
      return ret;
    }
  l2->parent_enabled = false;
  return 0;
}

int bcm2711_hdmi_l2_parent_detach(struct bcm2711_hdmi_l2_s *l2)
{
  unsigned int port;
  int ret;

  if (!valid(l2))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (l2->fault)
    {
      return -EUCLEAN;
    }
  if (!l2->parent_attached || l2->parent_enabled)
    {
      return l2->parent_enabled ? -EBUSY : -EINVAL;
    }
  (void)port;
  ret = l2->gic.detach(l2->gic_context, BCM2711_HDMI_L2_GIC_IRQ, parent_isr, l2);
  if (ret < 0)
    {
      parent_mark_fault(l2);
      return ret;
    }
  l2->parent_attached = false;
  memset(&l2->gic, 0, sizeof(l2->gic));
  l2->gic_context = NULL;
  return 0;
}

int bcm2711_hdmi_l2_parent_recover_close(struct bcm2711_hdmi_l2_s *l2)
{
  unsigned int port;
  int ret;

  if (!valid(l2))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!l2->parent_attached)
    {
      return l2->parent_enabled ? -EUCLEAN : 0;
    }
  if (l2->parent_enabled)
    {
      ret = l2->gic.disable(l2->gic_context, BCM2711_HDMI_L2_GIC_IRQ);
      if (ret < 0)
        {
          parent_mark_fault(l2);
          return ret;
        }
      l2->parent_enabled = false;
    }
  for (port = 0; port < BCM2711_HDMI_L2_PORTS; port++)
    {
      if (l2->session[port] != NULL)
        {
          struct bcm2711_hdmi_l2_session_s *session = l2->session[port];

          ret = set_mask(session, true);
          if (ret == 0)
            {
              ret = clear_masked(session);
            }
          if (ret < 0)
            {
              return ret;
            }
          release_session(session);
        }
    }
  ret = l2->gic.detach(l2->gic_context, BCM2711_HDMI_L2_GIC_IRQ, parent_isr, l2);
  if (ret < 0)
    {
      parent_mark_fault(l2);
      return ret;
    }
  l2->parent_attached = false;
  l2->fault = false;
  l2->fault_port = 0u;
  memset(&l2->gic, 0, sizeof(l2->gic));
  l2->gic_context = NULL;
  return 0;
}

int bcm2711_hdmi_l2_uninitialize(struct bcm2711_hdmi_l2_s *l2)
{
  unsigned int port;
  int ret;

  if (!valid(l2))
    {
      return -ENODEV;
    }
  if (l2->fault || l2->parent_attached || l2->parent_enabled ||
      l2->current_mask != l2->original_mask)
    {
      return l2->fault ? -EUCLEAN : -EBUSY;
    }
  for (port = 0; port < BCM2711_HDMI_L2_PORTS; port++)
    {
      if (l2->session[port] != NULL)
        {
          return -EBUSY;
        }
    }
  ret = verify_mask(l2, l2->original_mask);
  if (ret == 0)
    {
      memset(l2, 0, sizeof(*l2));
    }
  return ret;
}
