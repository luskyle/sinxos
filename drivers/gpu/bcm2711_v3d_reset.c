/****************************************************************************
 * drivers/gpu/bcm2711_v3d_reset.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * BCM2711 PM/ASB register facts cross-checked against Linux rpi-6.6.y
 * drivers/pmdomain/bcm/bcm2835-power.c (GPL-2.0+). This is an independent
 * Apache-2.0 state machine with bounded polling and explicit recovery.
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_v3d_reset.h"

#define V3D_PM_GRAFX_OFFSET      0x10cu
#define V3D_PM_V3DRSTN           (UINT32_C(1) << 6)
#define V3D_PM_PASSWORD          UINT32_C(0x5a000000)
#define V3D_ASB_BRIDGE_ID_OFFSET 0x20u
#define V3D_ASB_SLAVE_OFFSET     0x08u
#define V3D_ASB_MASTER_OFFSET    0x0cu
#define V3D_ASB_REQ_STOP         (UINT32_C(1) << 0)
#define V3D_ASB_ACK              (UINT32_C(1) << 1)
#define V3D_REGISTER_MASK        UINT32_C(0x00ffffff)
#define V3D_ASB_CONTROL_MASK     (V3D_REGISTER_MASK & ~V3D_ASB_ACK)
#define V3D_POLL_LIMIT           1000u

static bool reset_valid(const struct bcm2711_v3d_reset_s *session)
{
  return session != NULL && session->identity == session &&
         session->ready && session->ops != NULL;
}

static int reset_power_clock(const struct bcm2711_v3d_reset_s *session)
{
  bool on = false;
  bool exists = false;
  bool enabled = false;
  int ret;

  ret = session->ops->power_state(session->context, &on, &exists);
  if (ret > 0)
    {
      return -EIO;
    }
  if (ret < 0)
    {
      return ret;
    }
  if (!exists)
    {
      return -ENODEV;
    }
  if (!on)
    {
      return -EAGAIN;
    }

  ret = session->ops->clock_state(session->context, &enabled);
  if (ret > 0)
    {
      return -EIO;
    }
  if (ret < 0)
    {
      return ret;
    }
  return enabled ? 0 : -EAGAIN;
}

static int reset_read(const struct bcm2711_v3d_reset_s *session,
                      uintptr_t base, uint32_t offset, uint32_t *value)
{
  uint32_t result = 0;
  int ret;

  ret = session->ops->read32(session->context, base + offset, &result);
  if (ret < 0)
    {
      return ret;
    }
  if (result == UINT32_MAX)
    {
      return -EIO;
    }
  *value = result;
  return 0;
}

static int reset_write_checked(struct bcm2711_v3d_reset_s *session,
                               uintptr_t base, uint32_t offset,
                               uint32_t value, uint32_t *actual)
{
  uint32_t desired = value & V3D_REGISTER_MASK;
  uint32_t observed;
  int ret;

  ret = session->ops->write32(session->context, base + offset,
                              V3D_PM_PASSWORD | desired);
  if (ret < 0)
    {
      return ret;
    }
  ret = reset_read(session, base, offset, &observed);
  if (ret < 0)
    {
      return ret;
    }
  if ((observed & V3D_REGISTER_MASK) != desired)
    {
      return -EUCLEAN;
    }
  if (actual != NULL)
    {
      *actual = observed & V3D_REGISTER_MASK;
    }
  return 0;
}

static int reset_asb_write(struct bcm2711_v3d_reset_s *session,
                           uint32_t offset, uint32_t value,
                           uint32_t *actual)
{
  uint32_t desired = value & V3D_ASB_CONTROL_MASK;
  bool want_ack = (desired & V3D_ASB_REQ_STOP) != 0;
  uint32_t observed = 0;
  unsigned int i;
  int ret;

  ret = session->ops->write32(session->context,
                              session->rpivid_base + offset,
                              V3D_PM_PASSWORD | desired);
  if (ret < 0)
    {
      return ret;
    }

  for (i = 0; i < V3D_POLL_LIMIT; i++)
    {
      ret = reset_read(session, session->rpivid_base, offset, &observed);
      if (ret < 0)
        {
          return ret;
        }
      if ((observed & V3D_ASB_CONTROL_MASK) != desired)
        {
          return -EUCLEAN;
        }
      if (((observed & V3D_ASB_ACK) != 0) == want_ack)
        {
          if (actual != NULL)
            {
              *actual = observed & V3D_REGISTER_MASK;
            }
          return 0;
        }
      session->ops->delay_us(session->context, 1u);
    }

  return -ETIMEDOUT;
}

static int reset_asb_set(struct bcm2711_v3d_reset_s *session,
                         uint32_t offset, bool enable, uint32_t *actual)
{
  uint32_t current;
  int ret;

  ret = reset_read(session, session->rpivid_base, offset, &current);
  if (ret < 0)
    {
      return ret;
    }
  current &= V3D_REGISTER_MASK;
  if (enable)
    {
      current &= ~V3D_ASB_REQ_STOP;
    }
  else
    {
      current |= V3D_ASB_REQ_STOP;
    }
  return reset_asb_write(session, offset, current, actual);
}

static int reset_set_released(struct bcm2711_v3d_reset_s *session,
                              bool released, uint32_t *actual)
{
  uint32_t current;
  int ret;

  ret = reset_read(session, session->pm_base, V3D_PM_GRAFX_OFFSET,
                   &current);
  if (ret < 0)
    {
      return ret;
    }
  current &= V3D_REGISTER_MASK;
  if (released)
    {
      current |= V3D_PM_V3DRSTN;
    }
  else
    {
      current &= ~V3D_PM_V3DRSTN;
    }
  return reset_write_checked(session, session->pm_base,
                             V3D_PM_GRAFX_OFFSET, current, actual);
}

static int reset_expected_now(const struct bcm2711_v3d_reset_s *session)
{
  uint32_t pm;
  uint32_t slave;
  uint32_t master;
  int ret;

  ret = reset_read(session, session->pm_base, V3D_PM_GRAFX_OFFSET, &pm);
  if (ret == 0)
    {
      ret = reset_read(session, session->rpivid_base,
                       V3D_ASB_SLAVE_OFFSET, &slave);
    }
  if (ret == 0)
    {
      ret = reset_read(session, session->rpivid_base,
                       V3D_ASB_MASTER_OFFSET, &master);
    }
  if (ret < 0)
    {
      return ret;
    }
  if ((pm & V3D_REGISTER_MASK) != session->pm_current ||
      (slave & V3D_ASB_CONTROL_MASK) !=
        (session->slave_current & V3D_ASB_CONTROL_MASK) ||
      (master & V3D_ASB_CONTROL_MASK) !=
        (session->master_current & V3D_ASB_CONTROL_MASK))
    {
      return -EUCLEAN;
    }
  return 0;
}

static int reset_restore_common(struct bcm2711_v3d_reset_s *session,
                                bool recover)
{
  uint32_t pm;
  uint32_t slave;
  uint32_t master;
  bool target_stopped;
  bool already_original;
  int ret;

  ret = reset_power_clock(session);
  if (ret < 0)
    {
      return ret;
    }
  if (!recover)
    {
      ret = reset_expected_now(session);
      if (ret < 0)
        {
          return ret;
        }
    }

  ret = reset_read(session, session->pm_base, V3D_PM_GRAFX_OFFSET, &pm);
  if (ret == 0)
    {
      ret = reset_read(session, session->rpivid_base,
                       V3D_ASB_SLAVE_OFFSET, &slave);
    }
  if (ret == 0)
    {
      ret = reset_read(session, session->rpivid_base,
                       V3D_ASB_MASTER_OFFSET, &master);
    }
  if (ret < 0)
    {
      return ret;
    }

  already_original =
    (pm & V3D_REGISTER_MASK) == session->pm_original &&
    (slave & V3D_ASB_CONTROL_MASK) ==
      (session->slave_original & V3D_ASB_CONTROL_MASK) &&
    (master & V3D_ASB_CONTROL_MASK) ==
      (session->master_original & V3D_ASB_CONTROL_MASK);
  if (!already_original)
    {
      target_stopped =
        (session->pm_original & V3D_PM_V3DRSTN) == 0 ||
        (session->slave_original & V3D_ASB_REQ_STOP) != 0 ||
        (session->master_original & V3D_ASB_REQ_STOP) != 0;

      if (target_stopped)
        {
          ret = reset_asb_write(session, V3D_ASB_SLAVE_OFFSET,
                                session->slave_original, &slave);
          if (ret == 0)
            {
              ret = reset_asb_write(session, V3D_ASB_MASTER_OFFSET,
                                    session->master_original, &master);
            }
          if (ret == 0)
            {
              ret = reset_write_checked(session, session->pm_base,
                                        V3D_PM_GRAFX_OFFSET,
                                        session->pm_original, &pm);
            }
        }
      else
        {
          ret = reset_write_checked(session, session->pm_base,
                                    V3D_PM_GRAFX_OFFSET,
                                    session->pm_original, &pm);
          if (ret == 0)
            {
              ret = reset_asb_write(session, V3D_ASB_MASTER_OFFSET,
                                    session->master_original, &master);
            }
          if (ret == 0)
            {
              ret = reset_asb_write(session, V3D_ASB_SLAVE_OFFSET,
                                    session->slave_original, &slave);
            }
        }
      if (ret < 0)
        {
          return ret;
        }

      session->pm_current = pm & V3D_REGISTER_MASK;
      session->slave_current = slave & V3D_REGISTER_MASK;
      session->master_current = master & V3D_REGISTER_MASK;
    }

  ret = reset_power_clock(session);
  if (ret == -EAGAIN)
    {
      return -EUCLEAN;
    }
  return ret;
}

int bcm2711_v3d_reset_initialize(
  struct bcm2711_v3d_reset_s *session,
  const struct bcm2711_v3d_reset_ops_s *ops, void *context,
  uintptr_t pm_base, uintptr_t asb_base, uintptr_t rpivid_base)
{
  struct bcm2711_v3d_reset_s local;
  uint32_t bridge;
  int ret;

  if (session == NULL || ops == NULL || ops->read32 == NULL ||
      ops->write32 == NULL || ops->delay_us == NULL ||
      ops->power_state == NULL || ops->clock_state == NULL ||
      pm_base == 0 || asb_base == 0 || rpivid_base == 0 ||
      (pm_base & 3u) != 0 || (asb_base & 3u) != 0 ||
      (rpivid_base & 3u) != 0 || pm_base == asb_base ||
      pm_base == rpivid_base || asb_base == rpivid_base ||
      pm_base > UINTPTR_MAX - V3D_PM_GRAFX_OFFSET ||
      asb_base > UINTPTR_MAX - V3D_ASB_BRIDGE_ID_OFFSET ||
      rpivid_base > UINTPTR_MAX - V3D_ASB_MASTER_OFFSET)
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
  local.pm_base = pm_base;
  local.asb_base = asb_base;
  local.rpivid_base = rpivid_base;

  ret = reset_power_clock(&local);
  if (ret < 0)
    {
      return ret;
    }
  ret = reset_read(&local, asb_base, V3D_ASB_BRIDGE_ID_OFFSET, &bridge);
  if (ret == 0 && bridge != BCM2711_V3D_ASB_BRIDGE_ID)
    {
      ret = -ENODEV;
    }
  if (ret == 0)
    {
      ret = reset_read(&local, pm_base, V3D_PM_GRAFX_OFFSET,
                       &local.pm_original);
    }
  if (ret == 0)
    {
      ret = reset_read(&local, rpivid_base, V3D_ASB_SLAVE_OFFSET,
                       &local.slave_original);
    }
  if (ret == 0)
    {
      ret = reset_read(&local, rpivid_base, V3D_ASB_MASTER_OFFSET,
                       &local.master_original);
    }
  if (ret == 0)
    {
      ret = reset_power_clock(&local);
      if (ret == -EAGAIN)
        {
          ret = -EUCLEAN;
        }
    }
  if (ret < 0)
    {
      return ret;
    }

  local.bridge_id = bridge;
  local.pm_original &= V3D_REGISTER_MASK;
  local.slave_original &= V3D_REGISTER_MASK;
  local.master_original &= V3D_REGISTER_MASK;
  local.pm_current = local.pm_original;
  local.slave_current = local.slave_original;
  local.master_current = local.master_original;
  local.identity = session;
  local.ready = true;
  *session = local;
  return 0;
}

int bcm2711_v3d_reset_execute(struct bcm2711_v3d_reset_s *session)
{
  int ret;

  if (!reset_valid(session))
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

  ret = reset_power_clock(session);
  if (ret < 0)
    {
      session->fault = true;
      return ret;
    }
  ret = reset_asb_set(session, V3D_ASB_SLAVE_OFFSET, false,
                      &session->slave_current);
  if (ret == 0)
    {
      ret = reset_asb_set(session, V3D_ASB_MASTER_OFFSET, false,
                          &session->master_current);
    }
  if (ret == 0)
    {
      ret = reset_set_released(session, false, &session->pm_current);
    }
  if (ret == 0)
    {
      session->ops->delay_us(session->context, 1u);
      ret = reset_set_released(session, true, &session->pm_current);
    }
  if (ret == 0)
    {
      session->ops->delay_us(session->context, 1u);
      ret = reset_asb_set(session, V3D_ASB_MASTER_OFFSET, true,
                          &session->master_current);
    }
  if (ret == 0)
    {
      ret = reset_asb_set(session, V3D_ASB_SLAVE_OFFSET, true,
                          &session->slave_current);
    }
  if (ret == 0)
    {
      ret = reset_power_clock(session);
      if (ret == -EAGAIN)
        {
          ret = -EUCLEAN;
        }
    }
  if (ret < 0)
    {
      session->fault = true;
      return ret;
    }
  return 0;
}

int bcm2711_v3d_reset_restore(struct bcm2711_v3d_reset_s *session)
{
  int ret;

  if (!reset_valid(session))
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

  ret = reset_restore_common(session, false);
  if (ret < 0)
    {
      session->fault = true;
      return ret;
    }
  return 0;
}

int bcm2711_v3d_reset_close(struct bcm2711_v3d_reset_s *session)
{
  int ret;

  if (!reset_valid(session))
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
  ret = reset_restore_common(session, false);
  if (ret < 0)
    {
      session->fault = true;
      return ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_v3d_reset_recover_close(struct bcm2711_v3d_reset_s *session)
{
  int ret;

  if (!reset_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  ret = reset_restore_common(session, true);
  if (ret < 0)
    {
      session->fault = true;
      return ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
