/****************************************************************************
 * drivers/power/raspi_firmware_power_session.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi_firmware_power_session.h"

static bool valid(struct raspi_firmware_power_session_s *session)
{
  return session != NULL && session->identity == session && session->ready;
}

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static int read_domain(struct raspi_firmware_power_session_s *session,
                       bool *on)
{
  bool exists = false;
  int ret = normal(raspi_firmware_power_get_state(&session->power,
                                                  session->domain,
                                                  on, &exists));
  if (ret < 0)
    {
      return ret;
    }
  return exists ? 0 : -ENODEV;
}

static int write_domain(struct raspi_firmware_power_session_s *session,
                        bool on)
{
  bool result = !on;
  bool exists = false;
  int ret = normal(raspi_firmware_power_set_state(&session->power,
                                                  session->domain, on,
                                                  &result, &exists));
  if (ret < 0)
    {
      return ret;
    }
  return exists && result == on ? 0 : -EUCLEAN;
}

int raspi_firmware_power_session_initialize(
  struct raspi_firmware_power_session_s *session,
  const struct raspi_firmware_power_s *power,
  uint32_t allowed_mask, unsigned int domain)
{
  bool current;
  struct raspi_firmware_power_session_s local;
  if (session == NULL || power == NULL ||
      domain > RASPI_FIRMWARE_POWER_MAX ||
      (allowed_mask & (UINT32_C(1) << domain)) == 0)
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }
  memset(&local, 0, sizeof(local));
  local.power = *power;
  local.allowed_mask = allowed_mask;
  local.domain = domain;
  int ret = read_domain(&local, &current);
  if (ret < 0)
    {
      return ret;
    }
  local.original_on = current;
  local.current_on = current;
  local.identity = session;
  local.ready = true;
  *session = local;
  return 0;
}

int raspi_firmware_power_session_set(
  struct raspi_firmware_power_session_s *session, bool on)
{
  if (!valid(session))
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

  bool current;
  int ret = read_domain(session, &current);
  if (ret < 0)
    {
      session->fault = true;
      return ret;
    }
  if (current != session->current_on)
    {
      session->fault = true;
      return -EUCLEAN;
    }
  if (current == on)
    {
      return 0;
    }

  ret = write_domain(session, on);
  if (ret < 0)
    {
      session->fault = true;
      return ret;
    }
  session->current_on = on;
  return 0;
}

static int restore_common(struct raspi_firmware_power_session_s *session,
                          bool recover)
{
  bool current;
  int ret = read_domain(session, &current);
  if (ret < 0)
    {
      session->fault = true;
      return ret;
    }
  if (!recover && current != session->current_on)
    {
      session->fault = true;
      return -EUCLEAN;
    }
  if (current == session->original_on)
    {
      session->current_on = session->original_on;
      return 0;
    }

  ret = write_domain(session, session->original_on);
  if (ret < 0)
    {
      session->fault = true;
      return ret;
    }
  session->current_on = session->original_on;
  return 0;
}

int raspi_firmware_power_session_restore(
  struct raspi_firmware_power_session_s *session)
{
  if (!valid(session))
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
  int ret = restore_common(session, false);
  if (ret == 0)
    {
      session->fault = false;
    }
  return ret;
}

int raspi_firmware_power_session_close(
  struct raspi_firmware_power_session_s *session)
{
  if (!valid(session))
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
  int ret = restore_common(session, false);
  if (ret < 0)
    {
      return ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
int raspi_firmware_power_session_recover_close(
  struct raspi_firmware_power_session_s *session)
{
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  int ret = restore_common(session, true);
  if (ret < 0)
    {
      return ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
