/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_l2.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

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
  l2->fault_port = session->port;
  return normal(error);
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
  session->masked = true;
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
  return set_mask(session, false);
}

int bcm2711_hdmi_l2_unmask(struct bcm2711_hdmi_l2_session_s *session)
{
  struct bcm2711_hdmi_l2_s *l2;
  uint32_t owned;
  uint32_t value;
  uint32_t target;
  int ret;

  if (!session_valid(session))
    {
      return -ENOENT;
    }
  l2 = session->controller;
  if (l2->fault)
    {
      return -EUCLEAN;
    }
  owned = port_mask(session);
  ret = read_register(l2, BCM2711_HDMI_L2_MASK_STATUS, &value);
  if (ret < 0)
    {
      return fault(l2, session, ret);
    }
  if (value != l2->current_mask || (value & owned) != owned)
    {
      return fault(l2, session, -EUCLEAN);
    }
  ret = write_register(l2, BCM2711_HDMI_L2_MASK_CLEAR, owned);
  if (ret < 0)
    {
      return fault(l2, session, ret);
    }
  target = value & ~owned;
  ret = verify_mask(l2, target);
  if (ret < 0)
    {
      return fault(l2, session, ret);
    }
  l2->current_mask = target;
  session->masked = false;
  return 0;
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
  observed = status & port_mask(session);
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

int bcm2711_hdmi_l2_uninitialize(struct bcm2711_hdmi_l2_s *l2)
{
  unsigned int port;
  int ret;

  if (!valid(l2))
    {
      return -ENODEV;
    }
  if (l2->fault || l2->current_mask != l2->original_mask)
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
