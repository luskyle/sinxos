/****************************************************************************
 * drivers/media/bcm2711_rpivid_device.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid_device.h"

static bool rpivid_device_valid(
  const struct bcm2711_rpivid_device_s *session)
{
  return session != NULL && session->identity == session &&
         session->ops != NULL && session->ready;
}

static int rpivid_device_fault(struct bcm2711_rpivid_device_s *session,
                               int error)
{
  session->fault = true;
  return error;
}

static int rpivid_device_read_clock(
  struct bcm2711_rpivid_device_s *session, bool *enabled)
{
  int ret = session->ops->clock_state(session->context, enabled);

  return ret > 0 ? -EIO : ret;
}

static int rpivid_device_set_clock(
  struct bcm2711_rpivid_device_s *session, bool enabled)
{
  bool observed = !enabled;
  int ret;

  ret = session->ops->clock_set(session->context, enabled);
  if (ret == 0)
    {
      ret = rpivid_device_read_clock(session, &observed);
    }
  if (ret == 0 && observed != enabled)
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    {
      session->clock_current_enabled = enabled;
    }
  return ret;
}

int bcm2711_rpivid_device_initialize(
  struct bcm2711_rpivid_device_s *session,
  const struct bcm2711_rpivid_device_ops_s *ops, void *context)
{
  struct bcm2711_rpivid_device_s local;
  bool enabled = false;
  int ret;

  if (session == NULL || ops == NULL || ops->clock_state == NULL ||
      ops->clock_acquire == NULL || ops->clock_set == NULL ||
      ops->clock_restore == NULL || ops->clock_recover_close == NULL ||
      ops->read_identity == NULL)
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }

  memset(&local, 0, sizeof(local));
  local.ops = ops;
  local.context = context;
  ret = rpivid_device_read_clock(&local, &enabled);
  if (ret < 0)
    {
      return ret;
    }
  local.clock_original_enabled = enabled;
  local.clock_current_enabled = enabled;
  local.identity = session;
  local.ready = true;
  *session = local;
  return 0;
}

int bcm2711_rpivid_device_start(struct bcm2711_rpivid_device_s *session)
{
  bool enabled = false;
  int ret;

  if (!rpivid_device_valid(session))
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
  if (session->started || session->clock_owned)
    {
      return -EBUSY;
    }

  ret = session->ops->clock_acquire(session->context);
  if (ret < 0)
    {
      return rpivid_device_fault(session, ret);
    }
  session->clock_owned = true;

  ret = rpivid_device_read_clock(session, &enabled);
  if (ret == 0 && enabled != session->clock_original_enabled)
    {
      ret = -EUCLEAN;
    }
  if (ret == 0 && !enabled)
    {
      ret = session->ops->clock_set(session->context, true);
      if (ret == 0)
        {
          ret = rpivid_device_read_clock(session, &enabled);
        }
      if (ret == 0 && !enabled)
        {
          ret = -EUCLEAN;
        }
    }
  if (ret == 0)
    {
      session->clock_current_enabled = true;
      ret = session->ops->read_identity(session->context,
                                        &session->hardware);
    }
  if (ret == 0)
    {
      ret = rpivid_device_read_clock(session, &enabled);
      if (ret == 0 && !enabled)
        {
          ret = -EUCLEAN;
        }
    }
  if (ret < 0)
    {
      return rpivid_device_fault(session, ret);
    }

  session->started = true;
  return 0;
}

int bcm2711_rpivid_device_cycle_clock(
  struct bcm2711_rpivid_device_s *session)
{
  bool enabled = true;
  int ret;

  if (!rpivid_device_valid(session))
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
  if (!session->started || !session->clock_owned ||
      !session->clock_current_enabled)
    {
      return -EINVAL;
    }

  ret = rpivid_device_read_clock(session, &enabled);
  if (ret == 0 && !enabled)
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = rpivid_device_set_clock(session, false);
    }
  if (ret == 0)
    {
      ret = rpivid_device_set_clock(session, true);
    }
  if (ret == 0)
    {
      ret = session->ops->read_identity(session->context,
                                        &session->hardware);
    }
  if (ret == 0)
    {
      ret = rpivid_device_read_clock(session, &enabled);
      if (ret == 0 && !enabled)
        {
          ret = -EUCLEAN;
        }
    }
  if (ret < 0)
    {
      return rpivid_device_fault(session, ret);
    }

  return 0;
}

int bcm2711_rpivid_device_restore(struct bcm2711_rpivid_device_s *session)
{
  bool enabled = false;
  int ret;

  if (!rpivid_device_valid(session))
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
  if (!session->clock_owned)
    {
      return 0;
    }

  ret = rpivid_device_read_clock(session, &enabled);
  if (ret == 0 && enabled != session->clock_current_enabled)
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = session->ops->clock_restore(session->context);
    }
  if (ret < 0)
    {
      return rpivid_device_fault(session, ret);
    }

  session->clock_owned = false;
  session->clock_current_enabled = session->clock_original_enabled;
  session->started = false;
  return 0;
}

int bcm2711_rpivid_device_close(struct bcm2711_rpivid_device_s *session)
{
  int ret;

  if (!rpivid_device_valid(session))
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
  ret = bcm2711_rpivid_device_restore(session);
  if (ret < 0)
    {
      return ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_rpivid_device_recover_close(
  struct bcm2711_rpivid_device_s *session)
{
  int ret;

  if (!rpivid_device_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->clock_owned)
    {
      ret = session->ops->clock_recover_close(session->context);
      if (ret < 0)
        {
          return rpivid_device_fault(session, ret);
        }
      session->clock_owned = false;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
