/****************************************************************************
 * drivers/gpu/bcm2711_v3d_device.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_v3d_device.h"

static bool device_valid(const struct bcm2711_v3d_device_s *session)
{
  return session != NULL && session->identity == session &&
         session->ready && session->ops != NULL;
}

static int device_normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static int device_clock_read(const struct bcm2711_v3d_device_s *session,
                             bool *enabled)
{
  bool value = false;
  int ret = device_normal(session->ops->clock_state(session->context,
                                                    &value));

  if (ret < 0)
    {
      return ret;
    }
  *enabled = value;
  return 0;
}

static int device_power_read(const struct bcm2711_v3d_device_s *session,
                             bool *on)
{
  bool exists = false;
  int ret = device_normal(session->ops->power_state(session->context,
                                                    on, &exists));

  if (ret < 0)
    {
      return ret;
    }
  return exists ? 0 : -ENODEV;
}

static int device_settle(const struct bcm2711_v3d_device_s *session,
                         bool require_power)
{
  bool on = false;
  bool enabled = false;
  int ret;

  ret = device_power_read(session, &on);
  if (ret == 0 && require_power && !on)
    {
      ret = -EAGAIN;
    }
  if (ret == 0)
    {
      ret = device_clock_read(session, &enabled);
    }
  if (ret == 0 && !enabled)
    {
      ret = -EAGAIN;
    }
  return ret;
}

static int device_clock_restore(struct bcm2711_v3d_device_s *session,
                                bool recover)
{
  bool enabled = false;
  int ret;

  ret = device_clock_read(session, &enabled);
  if (ret < 0)
    {
      return ret;
    }
  if (!recover && enabled != session->clock_current_enabled)
    {
      return -EUCLEAN;
    }
  if (enabled == session->clock_original_enabled)
    {
      session->clock_current_enabled = enabled;
      return 0;
    }

  session->clock_owned = true;
  ret = device_normal(session->ops->clock_set(session->context,
                                              session->clock_original_enabled));
  if (ret < 0)
    {
      return ret;
    }
  ret = device_clock_read(session, &enabled);
  if (ret < 0)
    {
      return ret;
    }
  if (enabled != session->clock_original_enabled)
    {
      return -EUCLEAN;
    }
  session->clock_current_enabled = enabled;
  return 0;
}

static int device_power_restore(struct bcm2711_v3d_device_s *session,
                                bool recover)
{
  bool on = false;
  int ret;

  ret = device_power_read(session, &on);
  if (ret < 0)
    {
      return ret;
    }
  if (!recover && on != session->power_current_on)
    {
      return -EUCLEAN;
    }
  if (on == session->power_original_on)
    {
      session->power_current_on = on;
      return 0;
    }

  session->power_owned = true;
  ret = device_normal(session->ops->power_set(session->context,
                                              session->power_original_on));
  if (ret < 0)
    {
      return ret;
    }
  ret = device_power_read(session, &on);
  if (ret < 0)
    {
      return ret;
    }
  if (on != session->power_original_on)
    {
      return -EUCLEAN;
    }
  session->power_current_on = on;
  return 0;
}

static int device_restore_common(struct bcm2711_v3d_device_s *session,
                                 bool recover)
{
  bool on = false;
  bool clock_enabled = false;
  int ret;

  if (session->reset_owned)
    {
      ret = device_power_read(session, &on);
      if (ret < 0)
        {
          return ret;
        }
      if (!on)
        {
          if (!recover)
            {
              return -EAGAIN;
            }
          session->power_owned = true;
          ret = device_normal(session->ops->power_set(session->context,
                                                      true));
          if (ret == 0)
            {
              ret = device_power_read(session, &on);
            }
          if (ret < 0)
            {
              return ret;
            }
          if (!on)
            {
              return -EUCLEAN;
            }
          session->power_current_on = true;
        }
      if (!recover && on != session->power_current_on)
        {
          return -EUCLEAN;
        }
      ret = device_clock_read(session, &clock_enabled);
      if (ret < 0)
        {
          return ret;
        }
      if (!clock_enabled)
        {
          if (!recover)
            {
              return -EAGAIN;
            }
          session->clock_owned = true;
          ret = device_normal(session->ops->clock_set(session->context,
                                                      true));
          if (ret == 0)
            {
              ret = device_clock_read(session, &clock_enabled);
            }
          if (ret < 0)
            {
              return ret;
            }
          if (!clock_enabled)
            {
              return -EUCLEAN;
            }
          session->clock_current_enabled = true;
        }
      if (!recover && clock_enabled != session->clock_current_enabled)
        {
          return -EUCLEAN;
        }
      ret = recover ? session->ops->reset_recover_close(session->context) :
                      session->ops->reset_close(session->context);
      if (ret < 0)
        {
          return ret;
        }
      session->reset_owned = false;
    }
  ret = device_clock_restore(session, recover);
  if (ret < 0)
    {
      return ret;
    }
  ret = device_power_restore(session, recover);
  if (ret < 0)
    {
      return ret;
    }
  ret = device_power_read(session, &on);
  if (ret == 0 && on != session->power_original_on)
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = device_clock_read(session, &clock_enabled);
    }
  if (ret == 0 && clock_enabled != session->clock_original_enabled)
    {
      ret = -EUCLEAN;
    }
  return ret;
}

int bcm2711_v3d_device_initialize(
  struct bcm2711_v3d_device_s *session,
  const struct bcm2711_v3d_device_ops_s *ops, void *context)
{
  struct bcm2711_v3d_device_s local;
  bool on = false;
  int ret;

  if (session == NULL || ops == NULL || ops->power_state == NULL ||
      ops->power_set == NULL || ops->clock_state == NULL ||
      ops->clock_set == NULL ||
      ops->reset_open == NULL || ops->reset_execute == NULL ||
      ops->reset_close == NULL || ops->reset_recover_close == NULL ||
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
  ret = device_power_read(&local, &on);
  if (ret == 0)
    {
      bool enabled = false;

      ret = device_clock_read(&local, &enabled);
      if (ret == 0)
        {
          local.clock_original_enabled = enabled;
          local.clock_current_enabled = enabled;
        }
    }
  if (ret < 0)
    {
      return ret;
    }

  local.power_original_on = on;
  local.power_current_on = on;
  local.identity = session;
  local.ready = true;
  *session = local;
  return 0;
}

int bcm2711_v3d_device_start(struct bcm2711_v3d_device_s *session)
{
  bool on = false;
  bool clock_enabled = false;
  int ret;

  if (!device_valid(session))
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
  if (session->started)
    {
      return -EBUSY;
    }

  ret = device_power_read(session, &on);
  if (ret == 0 && on != session->power_current_on)
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = device_clock_read(session, &clock_enabled);
    }
  if (ret == 0 && clock_enabled != session->clock_current_enabled)
    {
      ret = -EUCLEAN;
    }
  if (ret < 0)
    {
      session->fault = true;
      return ret;
    }

  if (!on)
    {
      session->power_owned = true;
      ret = device_normal(session->ops->power_set(session->context, true));
      if (ret == 0)
        {
          ret = device_power_read(session, &on);
        }
      if (ret == 0 && !on)
        {
          ret = -EUCLEAN;
        }
      if (ret == 0)
        {
          ret = device_clock_read(session, &clock_enabled);
        }
      if (ret == 0 && clock_enabled != session->clock_current_enabled)
        {
          ret = -EUCLEAN;
        }
      if (ret < 0)
        {
          session->fault = true;
          return ret;
        }
      session->power_current_on = true;
    }

  if (!clock_enabled)
    {
      session->clock_owned = true;
      ret = device_normal(session->ops->clock_set(session->context, true));
      if (ret == 0)
        {
          ret = device_clock_read(session, &clock_enabled);
        }
      if (ret < 0)
        {
          session->fault = true;
          return ret;
        }
      if (!clock_enabled)
        {
          session->fault = true;
          return -EUCLEAN;
        }
      session->clock_current_enabled = true;
    }

  ret = session->ops->reset_open(session->context);
  if (ret < 0)
    {
      session->fault = true;
      return ret;
    }
  session->reset_owned = true;
  ret = session->ops->reset_execute(session->context);
  if (ret == 0)
    {
      ret = device_settle(session, true);
    }
  if (ret == 0)
    {
      ret = session->ops->read_identity(session->context,
                                        &session->hardware);
    }
  if (ret == 0)
    {
      ret = device_settle(session, true);
    }
  if (ret < 0)
    {
      session->fault = true;
      return ret;
    }

  session->started = true;
  return 0;
}

int bcm2711_v3d_device_restore(struct bcm2711_v3d_device_s *session)
{
  int ret;

  if (!device_valid(session))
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
  if (!session->started)
    {
      return 0;
    }

  ret = device_restore_common(session, false);
  if (ret < 0)
    {
      session->fault = true;
      return ret;
    }
  session->started = false;
  return 0;
}

int bcm2711_v3d_device_close(struct bcm2711_v3d_device_s *session)
{
  int ret;

  if (!device_valid(session))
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
  if (session->started)
    {
      ret = device_restore_common(session, false);
      if (ret < 0)
        {
          session->fault = true;
          return ret;
        }
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_v3d_device_recover_close(struct bcm2711_v3d_device_s *session)
{
  int ret;

  if (!device_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }

  ret = device_restore_common(session, true);
  if (ret < 0)
    {
      session->fault = true;
      return ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
