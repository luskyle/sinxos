/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_l2.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_hdmi_l2.h"

static const uint8_t g_lines[RASPI4B_HDMI_COUNT][RASPI4B_HDMI_LINE_COUNT] =
{
  { 0u, 1u, 2u, 3u, 4u, 5u },
  { 8u, 7u, 6u, 9u, 10u, 11u }
};

/* Client-owned lines within one port. Values are the global AON L2 bits,
 * not indices into g_lines. */
static const uint32_t
g_client_bits[RASPI4B_HDMI_COUNT][RASPI4B_HDMI_L2_CLIENT_COUNT] =
{
  { UINT32_C(0x00000030), UINT32_C(0x00000003) },
  { UINT32_C(0x00000c00), UINT32_C(0x00000180) }
};

static uint32_t client_bit(unsigned int port, unsigned int client)
{
  return g_client_bits[port][client];
}

static bool controller_valid(
  const struct raspi4b_hdmi_l2_controller_s *controller)
{
  return controller != NULL && controller->identity == controller &&
         controller->ready && controller->size == UINT32_C(0x30) &&
         controller->controller.identity == &controller->controller;
}

static bool session_valid(const struct raspi4b_hdmi_l2_s *session)
{
  return session != NULL && session->identity == session && session->ready &&
         controller_valid(session->controller) &&
         session->port < RASPI4B_HDMI_COUNT;
}

static int l2_read(void *context, unsigned int offset, uint32_t *value)
{
  struct raspi4b_hdmi_l2_controller_s *controller = context;

  if (offset > controller->size - sizeof(uint32_t) || value == NULL)
    {
      return -EINVAL;
    }
  *value = getreg32(controller->base + offset);
  return 0;
}

static int l2_write(void *context, unsigned int offset, uint32_t value)
{
  struct raspi4b_hdmi_l2_controller_s *controller = context;

  if (offset > controller->size - sizeof(uint32_t))
    {
      return -EINVAL;
    }
  putreg32(value, controller->base + offset);
  return 0;
}

static void l2_barrier(void *context)
{
  (void)context;
  ARM64_DSB();
}

static int gic_attach(void *context, unsigned int irq,
                      int (*handler)(int, void *, void *), void *argument)
{
  (void)context;
  if (irq != BCM2711_HDMI_L2_GIC_IRQ || handler == NULL ||
      argument == NULL)
    {
      return -EINVAL;
    }
  return irq_attach_exclusive((int)irq, handler, argument);
}

static int gic_detach(void *context, unsigned int irq,
                      int (*handler)(int, void *, void *), void *argument)
{
  (void)context;
  if (irq != BCM2711_HDMI_L2_GIC_IRQ || handler == NULL ||
      argument == NULL)
    {
      return -EINVAL;
    }
  return irq_detach_exclusive((int)irq, handler, argument);
}

static int gic_enable(void *context, unsigned int irq)
{
  (void)context;
  if (irq != BCM2711_HDMI_L2_GIC_IRQ)
    {
      return -EINVAL;
    }
  up_enable_irq((int)irq);
  return 0;
}

static int gic_disable(void *context, unsigned int irq)
{
  (void)context;
  if (irq != BCM2711_HDMI_L2_GIC_IRQ)
    {
      return -EINVAL;
    }
  up_disable_irq((int)irq);
  return 0;
}

static const struct bcm2711_hdmi_l2_gic_ops_s g_gic_ops =
{
  .attach = gic_attach,
  .detach = gic_detach,
  .enable = gic_enable,
  .disable = gic_disable
};

static const struct bcm2711_hdmi_l2_ops_s g_l2_ops =
{
  .read = l2_read,
  .write = l2_write,
  .barrier = l2_barrier,
  .context = NULL
};

static int fault(struct raspi4b_hdmi_l2_s *session, int error)
{
  session->fault = true;
  session->last_error = error;
  session->controller->last_error = error;
  return error;
}

int raspi4b_hdmi_l2_controller_initialize(
  struct raspi4b_hdmi_l2_controller_s *controller,
  const struct raspi4b_hdmi_resources_s *resources)
{
  struct bcm2711_hdmi_l2_ops_s ops = g_l2_ops;
  uintptr_t base = 0u;
  size_t size = 0u;
  unsigned int port;
  int ret;

  if (controller == NULL || resources == NULL ||
      controller->identity != NULL)
    {
      return -EINVAL;
    }
  for (port = 0; port < RASPI4B_HDMI_COUNT; port++)
    {
      const struct raspi4b_hdmi_resource_s *resource = &resources->port[port];
      unsigned int line;

      if (!resource->present)
        {
          continue;
        }
      if (!resource->active)
        {
          if (resource->window[9].base != 0u ||
              resource->window[9].size != 0u)
            {
              return -EINVAL;
            }
          continue;
        }
      if (resource->window[9].base == 0u || resource->window[9].size != 0x30u)
        {
          return -ENODEV;
        }
      for (line = 0; line < RASPI4B_HDMI_LINE_COUNT; line++)
        {
          if (resource->l2_line[line] != g_lines[port][line])
            {
              return -EINVAL;
            }
        }
      if (base == 0u)
        {
          base = resource->window[9].base;
          size = resource->window[9].size;
        }
      else if (base != resource->window[9].base ||
               size != resource->window[9].size)
        {
          return -EINVAL;
        }
    }
  if (base == 0u)
    {
      return -ENODEV;
    }

  memset(controller, 0, sizeof(*controller));
  controller->base = base;
  controller->size = size;
  ops.context = controller;
  ret = bcm2711_hdmi_l2_initialize(&controller->controller, &ops);
  if (ret < 0)
    {
      memset(controller, 0, sizeof(*controller));
      return ret;
    }
  controller->identity = controller;
  controller->ready = true;
  return 0;
}

int raspi4b_hdmi_l2_initialize(
  struct raspi4b_hdmi_l2_s *session,
  struct raspi4b_hdmi_l2_controller_s *controller,
  unsigned int port)
{
  if (session == NULL || !controller_valid(controller) ||
      port >= RASPI4B_HDMI_COUNT || session->identity != NULL)
    {
      return -EINVAL;
    }
  memset(session, 0, sizeof(*session));
  session->controller = controller;
  session->port = port;
  session->identity = session;
  session->ready = true;
  return 0;
}

int raspi4b_hdmi_l2_start(struct raspi4b_hdmi_l2_s *session)
{
  int ret;

  if (!session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller->controller.fault)
    {
      return -EUCLEAN;
    }
  if (session->session.active)
    {
      return -EBUSY;
    }
  ret = bcm2711_hdmi_l2_acquire(&session->controller->controller,
                                &session->session, session->port);
  if (ret < 0)
    {
      session->fault = session->session.active;
      session->last_error = ret;
      session->controller->last_error = ret;
      return ret;
    }
  session->last_error = 0;
  return 0;
}

int raspi4b_hdmi_l2_mask(struct raspi4b_hdmi_l2_s *session)
{
  int ret;

  if (!session_valid(session))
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
  if (session->controller->controller.parent_enabled)
    {
      return -EBUSY;
    }
  ret = bcm2711_hdmi_l2_mask(&session->session);
  return ret < 0 ? fault(session, ret) : 0;
}

int raspi4b_hdmi_l2_clear(struct raspi4b_hdmi_l2_s *session)
{
  int ret;

  if (!session_valid(session))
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
  if (session->controller->controller.parent_enabled)
    {
      return -EBUSY;
    }
  ret = bcm2711_hdmi_l2_clear(&session->session);
  return ret < 0 ? fault(session, ret) : 0;
}

int raspi4b_hdmi_l2_unmask(struct raspi4b_hdmi_l2_s *session)
{
  int ret;

  if (!session_valid(session))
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
  if (session->controller->controller.parent_enabled)
    {
      return -EBUSY;
    }
  ret = bcm2711_hdmi_l2_unmask(&session->session);
  return ret < 0 ? fault(session, ret) : 0;
}

int raspi4b_hdmi_l2_take(struct raspi4b_hdmi_l2_s *session,
                         uint32_t *pending)
{
  int ret;

  if (!session_valid(session) || pending == NULL)
    {
      return !session_valid(session) ? -ENODEV : -EINVAL;
    }
  if (!up_interrupt_context())
    {
      return -EPERM;
    }
  ret = bcm2711_hdmi_l2_take(&session->session, pending);
  session->last_error = ret;
  return ret;
}

int raspi4b_hdmi_l2_stop(struct raspi4b_hdmi_l2_s *session)
{
  int ret;

  if (!session_valid(session))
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
  if (!session->session.active)
    {
      return -EINVAL;
    }
  ret = bcm2711_hdmi_l2_stop(&session->session);
  if (ret < 0)
    {
      return fault(session, ret);
    }
  session->last_error = 0;
  return 0;
}

int raspi4b_hdmi_l2_recover_close(struct raspi4b_hdmi_l2_s *session)
{
  int ret;

  if (!session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!session->fault)
    {
      return session->session.active ? -EBUSY : 0;
    }
  ret = bcm2711_hdmi_l2_recover_close(&session->session);
  if (ret < 0)
    {
      return fault(session, ret);
    }
  session->fault = false;
  session->last_error = 0;
  session->controller->last_error = 0;
  return 0;
}

int raspi4b_hdmi_l2_set_dispatch(struct raspi4b_hdmi_l2_s *session,
                                 bcm2711_hdmi_l2_dispatch_t dispatch,
                                 void *context)
{
  if (!session_valid(session) || up_interrupt_context())
    {
      return !session_valid(session) ? -ENODEV : -EPERM;
    }
  if (session->fault || session->controller->controller.fault)
    {
      return -EUCLEAN;
    }
  return bcm2711_hdmi_l2_set_dispatch(&session->session, dispatch, context);
}

static int l2_client_dispatch(void *context, uint32_t pending)
{
  struct raspi4b_hdmi_l2_s *session = context;
  unsigned int client;
  unsigned int handled = 0u;
  int ret = 0;

  for (client = 0u; client < RASPI4B_HDMI_L2_CLIENT_COUNT; client++)
    {
      struct raspi4b_hdmi_l2_client_s *entry = &session->client[client];
      uint32_t events;

      if (!entry->active)
        {
          continue;
        }
      events = pending & entry->bits;
      if (events == 0u)
        {
          continue;
        }
      handled |= events;
      ret = entry->dispatch(entry->context, events);
      if (ret < 0)
        {
          return ret;
        }
    }
  return handled == 0u ? -ENOENT : 0;
}

int raspi4b_hdmi_l2_client_start(
  struct raspi4b_hdmi_l2_s *session, unsigned int client,
  bcm2711_hdmi_l2_dispatch_t dispatch, void *context)
{
  struct raspi4b_hdmi_l2_client_s *entry;
  uint32_t bit;
  int ret;

  if (!session_valid(session) || client >= RASPI4B_HDMI_L2_CLIENT_COUNT ||
      dispatch == NULL)
    {
      return !session_valid(session) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  entry = &session->client[client];
  if (entry->active || !session->session.active)
    {
      return -EBUSY;
    }
  bit = client_bit(session->port, client);
  entry->dispatch = dispatch;
  entry->context = context;
  entry->bits = bit;
  entry->active = true;
  if (!session->client[client == 0u ? 1u : 0u].active)
    {
      ret = bcm2711_hdmi_l2_set_dispatch(&session->session,
                                         l2_client_dispatch, session);
    }
  else
    {
      ret = 0;
    }
  if (ret == 0)
    {
      ret = bcm2711_hdmi_l2_unmask_bits(&session->session, bit);
    }
  return ret;
}

int raspi4b_hdmi_l2_client_stop(struct raspi4b_hdmi_l2_s *session,
                                unsigned int client)
{
  struct raspi4b_hdmi_l2_client_s *entry;
  int ret;

  if (!session_valid(session) || client >= RASPI4B_HDMI_L2_CLIENT_COUNT)
    {
      return !session_valid(session) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  entry = &session->client[client];
  if (!entry->active)
    {
      return -EINVAL;
    }
  ret = bcm2711_hdmi_l2_mask_bits(&session->session, entry->bits);
  if (ret < 0)
    {
      return ret;
    }
  memset(entry, 0, sizeof(*entry));
  if (session->client[0].active || session->client[1].active)
    {
      (void)bcm2711_hdmi_l2_set_dispatch(&session->session, l2_client_dispatch,
                                         session);
    }
  else
    {
      (void)bcm2711_hdmi_l2_set_dispatch(&session->session, NULL, NULL);
    }
  return 0;
}

int raspi4b_hdmi_l2_controller_parent_attach(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  if (!controller_valid(controller))
    {
      return -ENODEV;
    }
  if (controller->parent_users != 0u || controller->parent_managed)
    {
      return -EBUSY;
    }
  return bcm2711_hdmi_l2_parent_attach(&controller->controller, &g_gic_ops,
                                       controller);
}

int raspi4b_hdmi_l2_controller_parent_enable(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  int ret;

  if (!controller_valid(controller))
    {
      return -ENODEV;
    }
  if (controller->parent_users != 0u || controller->parent_managed)
    {
      return -EBUSY;
    }
  ret = bcm2711_hdmi_l2_parent_enable(&controller->controller);
  if (ret < 0)
    {
      controller->last_error = ret;
    }
  return ret;
}

int raspi4b_hdmi_l2_controller_parent_disable(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  if (!controller_valid(controller))
    {
      return -ENODEV;
    }
  if (controller->parent_users != 0u)
    {
      return -EBUSY;
    }
  return bcm2711_hdmi_l2_parent_disable(&controller->controller);
}

int raspi4b_hdmi_l2_controller_parent_detach(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  if (!controller_valid(controller))
    {
      return -ENODEV;
    }
  if (controller->parent_users != 0u)
    {
      return -EBUSY;
    }
  return bcm2711_hdmi_l2_parent_detach(&controller->controller);
}

int raspi4b_hdmi_l2_controller_parent_acquire(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  int ret;

  if (!controller_valid(controller))
    {
      return -ENODEV;
    }
  if (controller->controller.fault)
    {
      return -EUCLEAN;
    }
  if (controller->parent_users == 0u &&
      controller->controller.parent_enabled)
    {
      return -EBUSY;
    }
  if (controller->parent_users == 0u)
    {
      if (controller->controller.parent_attached)
        {
          return -EBUSY;
        }
      ret = bcm2711_hdmi_l2_parent_attach(&controller->controller, &g_gic_ops,
                                          controller);
      if (ret < 0)
        {
          return ret;
        }
      controller->parent_managed = true;
    }
  controller->parent_users++;
  return 0;
}

int raspi4b_hdmi_l2_controller_parent_arm(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  if (!controller_valid(controller) || controller->parent_users == 0u ||
      !controller->parent_managed)
    {
      return -EINVAL;
    }
  return bcm2711_hdmi_l2_parent_enable(&controller->controller);
}

int raspi4b_hdmi_l2_controller_parent_disarm(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  if (!controller_valid(controller) || controller->parent_users == 0u ||
      !controller->parent_managed)
    {
      return -EINVAL;
    }
  return bcm2711_hdmi_l2_parent_disable(&controller->controller);
}

int raspi4b_hdmi_l2_controller_parent_release(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  int ret;

  if (!controller_valid(controller) || controller->parent_users == 0u ||
      !controller->parent_managed)
    {
      return -EINVAL;
    }
  if (controller->parent_users > 1u)
    {
      bool remasked = false;

      for (unsigned int port = 0u; port < BCM2711_HDMI_L2_PORTS; port++)
        {
          if (controller->controller.session[port] != NULL &&
              controller->controller.session[port]->unmasked != 0u)
            {
              remasked = true;
              break;
            }
        }
      if (!controller->controller.parent_enabled && remasked)
        {
          ret = bcm2711_hdmi_l2_parent_enable(&controller->controller);
          if (ret < 0)
            {
              controller->last_error = ret;
              return ret;
            }
        }
      controller->parent_users--;
      return 0;
    }
  ret = bcm2711_hdmi_l2_parent_disable(&controller->controller);
  if (ret == 0 && controller->controller.parent_attached)
    {
      ret = bcm2711_hdmi_l2_parent_detach(&controller->controller);
      if (ret == 0)
        {
          controller->parent_managed = false;
        }
    }
  if (ret < 0)
    {
      controller->last_error = ret;
      return ret;
    }
  controller->parent_users = 0u;
  controller->last_error = 0;
  return 0;
}

int raspi4b_hdmi_l2_controller_parent_recover_close(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  int ret;

  if (!controller_valid(controller))
    {
      return -ENODEV;
    }
  ret = bcm2711_hdmi_l2_parent_recover_close(&controller->controller);
  if (ret < 0)
    {
      controller->last_error = ret;
      return ret;
    }
  controller->parent_users = 0u;
  controller->parent_managed = false;
  controller->last_error = 0;
  return 0;
}

int raspi4b_hdmi_l2_close(struct raspi4b_hdmi_l2_s *session)
{
  if (!session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->session.active)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int raspi4b_hdmi_l2_controller_close(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  int ret;

  if (!controller_valid(controller))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (controller->parent_users != 0u || controller->parent_managed)
    {
      return -EBUSY;
    }
  ret = bcm2711_hdmi_l2_uninitialize(&controller->controller);
  if (ret < 0)
    {
      return ret;
    }
  memset(controller, 0, sizeof(*controller));
  return 0;
}
