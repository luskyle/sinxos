/****************************************************************************
 * drivers/clock/firmware_clock.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Firmware clock property protocol and IDs cross-checked against Linux
 * v6.12 clk-raspberrypi.c and raspberrypi-firmware.h (GPL-2.0+). This is an
 * independent Apache-2.0 implementation.
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "drivers/mailbox/bcm2835_mailbox.h"
#include "firmware_clock.h"

#define RPI_FIRMWARE_GET_CLOCK_STATE    0x00030001u
#define RPI_FIRMWARE_GET_CLOCK_RATE     0x00030002u
#define RPI_FIRMWARE_GET_MAX_CLOCK_RATE 0x00030004u
#define RPI_FIRMWARE_GET_MIN_CLOCK_RATE 0x00030007u
#define RPI_FIRMWARE_GET_CLOCK_MEASURED 0x00030047u
#define RPI_FIRMWARE_SET_CLOCK_STATE    0x00038001u
#define RPI_FIRMWARE_SET_CLOCK_RATE     0x00038002u

static void *
  g_firmware_clock_owners[FIRMWARE_CLOCK_COUNT];

static int firmware_clock_check(const struct firmware_clock_s *clock,
                                unsigned int clock_id)
{
  if (clock == NULL || clock->mailbox_base == 0 ||
      clock->mailbox_bus_address == 0 || clock_id == 0 ||
      clock_id >= FIRMWARE_CLOCK_COUNT)
    {
      return -EINVAL;
    }

  return 0;
}

static int firmware_clock_query(struct firmware_clock_s *clock,
                                uint32_t tag, unsigned int clock_id,
                                uint32_t *result)
{
  uint32_t value[2];
  unsigned int response_words;
  int ret;

  value[0] = clock_id;
  value[1] = 0;
  ret = bcm2835_mailbox_property(clock->mailbox_base,
                                 clock->mailbox_bus_address,
                                 tag, value, 2, &response_words);
  if (ret == 0)
    {
      if (response_words != 2 || value[0] != clock_id)
        {
          return -EIO;
        }

      if (result != NULL)
        {
          *result = value[1];
        }
    }

  return ret;
}

int firmware_clock_initialize(struct firmware_clock_s *clock,
                              uintptr_t mailbox_base,
                              uint32_t mailbox_bus_address)
{
  if (clock == NULL || mailbox_base == 0 || (mailbox_base & 3u) != 0 ||
      mailbox_bus_address == 0 || (mailbox_bus_address & 15u) != 0)
    {
      return -EINVAL;
    }

  clock->mailbox_base = mailbox_base;
  clock->mailbox_bus_address = mailbox_bus_address;
  return 0;
}

int firmware_clock_get_state(struct firmware_clock_s *clock,
                             unsigned int clock_id, bool *enabled)
{
  uint32_t state = 0;
  int ret = firmware_clock_check(clock, clock_id);

  if (ret < 0 || enabled == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = firmware_clock_query(clock, RPI_FIRMWARE_GET_CLOCK_STATE,
                             clock_id, &state);
  if (ret == 0)
    {
      if ((state & 2u) != 0)
        {
          return -ENODEV;
        }
      if ((state & ~3u) != 0)
        {
          return -EIO;
        }
      *enabled = (state & 1u) != 0;
    }

  return ret;
}

int firmware_clock_set_state(struct firmware_clock_s *clock,
                             unsigned int clock_id, bool enabled,
                             bool *actual_enabled)
{
  uint32_t value[2];
  uint32_t reported;
  bool observed = !enabled;
  unsigned int response_words;
  int ret = firmware_clock_check(clock, clock_id);

  if (ret < 0 || actual_enabled == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  value[0] = clock_id;
  value[1] = enabled ? 1u : 0u;
  ret = bcm2835_mailbox_property(clock->mailbox_base,
                                 clock->mailbox_bus_address,
                                 RPI_FIRMWARE_SET_CLOCK_STATE,
                                 value, 2, &response_words);
  if (ret < 0)
    {
      return ret;
    }
  if (response_words != 2 || value[0] != clock_id)
    {
      return -EUCLEAN;
    }
  reported = value[1];
  if ((reported & 2u) != 0)
    {
      return -ENODEV;
    }
  if ((reported & ~3u) != 0)
    {
      return -EIO;
    }
  if (((reported & 1u) != 0) != enabled)
    {
      return -EUCLEAN;
    }

  ret = firmware_clock_get_state(clock, clock_id, &observed);
  if (ret < 0)
    {
      return ret;
    }
  if (observed != enabled)
    {
      return -EAGAIN;
    }
  *actual_enabled = observed;
  return 0;
}

int firmware_clock_get_rate(struct firmware_clock_s *clock,
                            unsigned int clock_id, uint32_t *rate_hz)
{
  uint32_t rate = 0;
  int ret = firmware_clock_check(clock, clock_id);

  if (ret < 0 || rate_hz == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = firmware_clock_query(clock, RPI_FIRMWARE_GET_CLOCK_RATE,
                             clock_id, &rate);
  if (ret == 0)
    {
      if (rate == 0)
        {
          return -ENODEV;
        }

      *rate_hz = rate;
    }

  return ret;
}

int firmware_clock_get_measured_rate(struct firmware_clock_s *clock,
                                     unsigned int clock_id,
                                     uint32_t *rate_hz)
{
  uint32_t rate = 0;
  int ret = firmware_clock_check(clock, clock_id);

  if (ret < 0 || rate_hz == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = firmware_clock_query(clock, RPI_FIRMWARE_GET_CLOCK_MEASURED,
                             clock_id, &rate);
  if (ret == 0)
    {
      if (rate == 0)
        {
          return -ENODEV;
        }

      *rate_hz = rate;
    }

  return ret;
}

int firmware_clock_get_max_rate(struct firmware_clock_s *clock,
                                unsigned int clock_id, uint32_t *rate_hz)
{
  uint32_t rate = 0;
  int ret = firmware_clock_check(clock, clock_id);

  if (ret < 0 || rate_hz == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = firmware_clock_query(clock, RPI_FIRMWARE_GET_MAX_CLOCK_RATE,
                             clock_id, &rate);
  if (ret == 0)
    {
      if (rate == 0)
        {
          return -ENODEV;
        }

      *rate_hz = rate;
    }

  return ret;
}

int firmware_clock_get_min_rate(struct firmware_clock_s *clock,
                                unsigned int clock_id, uint32_t *rate_hz)
{
  uint32_t rate = 0;
  int ret = firmware_clock_check(clock, clock_id);

  if (ret < 0 || rate_hz == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = firmware_clock_query(clock, RPI_FIRMWARE_GET_MIN_CLOCK_RATE,
                             clock_id, &rate);
  if (ret == 0)
    {
      if (rate == 0)
        {
          return -ENODEV;
        }

      *rate_hz = rate;
    }

  return ret;
}

int firmware_clock_get_limits(struct firmware_clock_s *clock,
                               unsigned int clock_id,
                               struct firmware_clock_limits_s *limits)
{
  struct firmware_clock_limits_s result;
  uint32_t minimum;
  uint32_t maximum;
  int ret = firmware_clock_check(clock, clock_id);
  if (ret < 0 || limits == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  ret = firmware_clock_get_max_rate(clock, clock_id, &result.maximum_hz);
  if (ret == 0)
    {
      ret = firmware_clock_get_min_rate(clock, clock_id, &result.minimum_hz);
    }
  if (ret == 0)
    {
      ret = firmware_clock_get_rate(clock, clock_id, &result.configured_hz);
    }
  if (ret == 0)
    {
      ret = firmware_clock_get_min_rate(clock, clock_id, &minimum);
    }
  if (ret == 0)
    {
      ret = firmware_clock_get_max_rate(clock, clock_id, &maximum);
    }
  if (ret == 0 &&
      (minimum != result.minimum_hz || maximum != result.maximum_hz))
    {
      return -EAGAIN;
    }
  if (ret == 0 &&
      (result.minimum_hz > result.maximum_hz ||
       result.configured_hz < result.minimum_hz ||
       result.configured_hz > result.maximum_hz))
    {
      return -ERANGE;
    }
  if (ret == 0)
    {
      *limits = result;
    }
  return ret;
}

int firmware_clock_set_rate(struct firmware_clock_s *clock,
                            unsigned int clock_id, uint32_t requested_hz,
                            uint32_t *actual_hz)
{
  struct firmware_clock_limits_s limits;
  uint32_t value[2];
  uint32_t reported;
  uint32_t observed;
  unsigned int response_words;
  int ret = firmware_clock_check(clock, clock_id);

  if (ret < 0 || requested_hz == 0 || actual_hz == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = firmware_clock_get_limits(clock, clock_id, &limits);
  if (ret < 0)
    {
      return ret;
    }
  if (requested_hz < limits.minimum_hz ||
      requested_hz > limits.maximum_hz)
    {
      return -ERANGE;
    }

  value[0] = clock_id;
  value[1] = requested_hz;
  ret = bcm2835_mailbox_property(clock->mailbox_base,
                                 clock->mailbox_bus_address,
                                 RPI_FIRMWARE_SET_CLOCK_RATE,
                                 value, 2, &response_words);
  if (ret < 0)
    {
      return ret;
    }
  if (response_words != 2 || value[0] != clock_id || value[1] == 0)
    {
      return -EUCLEAN;
    }
  reported = value[1];

  ret = firmware_clock_get_rate(clock, clock_id, &observed);
  if (ret < 0)
    {
      return -EUCLEAN;
    }
  if (observed != reported)
    {
      return -EAGAIN;
    }
  if (observed < limits.minimum_hz || observed > limits.maximum_hz)
    {
      return -ERANGE;
    }

  *actual_hz = observed;
  return 0;
}

static bool session_valid(const struct firmware_clock_session_s *session)
{
  return session != NULL && session->identity == session;
}

int firmware_clock_session_initialize(
  struct firmware_clock_session_s *session,
  const struct firmware_clock_s *clock, unsigned int clock_id,
  uint32_t minimum_hz, uint32_t maximum_hz)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session == NULL || clock == NULL || clock->mailbox_base == 0 ||
      (clock->mailbox_base & 3u) != 0 ||
      clock->mailbox_bus_address == 0 ||
      (clock->mailbox_bus_address & 15u) != 0 ||
      clock_id == 0 || clock_id >= FIRMWARE_CLOCK_COUNT ||
      minimum_hz == 0 || minimum_hz > maximum_hz)
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }
  memset(session, 0, sizeof(*session));
  session->clock = *clock;
  session->clock_id = clock_id;
  session->minimum_hz = minimum_hz;
  session->maximum_hz = maximum_hz;
  session->identity = session;
  return 0;
}

int firmware_clock_session_acquire(struct firmware_clock_session_s *session)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!session_valid(session))
    {
      return -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  if (session->busy || session->acquired ||
      g_firmware_clock_owners[session->clock_id] != NULL)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  session->busy = true;
  g_firmware_clock_owners[session->clock_id] = session;
  struct firmware_clock_s clock = session->clock;
  unsigned int clock_id = session->clock_id;
  uint32_t minimum = session->minimum_hz;
  uint32_t maximum = session->maximum_hz;
  leave_critical_section(flags);

  struct firmware_clock_limits_s limits;
  int ret = firmware_clock_get_limits(&clock, clock_id, &limits);
  if (ret == 0 &&
      (limits.minimum_hz > minimum || limits.maximum_hz < maximum ||
       limits.configured_hz < minimum || limits.configured_hz > maximum))
    {
      ret = -ERANGE;
    }

  flags = enter_critical_section();
  session->busy = false;
  if (ret == 0)
    {
      session->original_hz = limits.configured_hz;
      session->current_hz = limits.configured_hz;
      session->updates = 0;
      session->last_error = 0;
      session->acquired = true;
    }
  else
    {
      session->last_error = ret;
      g_firmware_clock_owners[clock_id] = NULL;
    }
  leave_critical_section(flags);
  return ret;
}

int firmware_clock_session_set_rate(struct firmware_clock_session_s *session,
                                    uint32_t requested_hz,
                                    uint32_t *actual_hz)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!session_valid(session))
    {
      return -ENODEV;
    }
  if (requested_hz == 0 || actual_hz == NULL)
    {
      return -EINVAL;
    }

  irqstate_t flags = enter_critical_section();
  if (session->busy)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  if (!session->acquired)
    {
      leave_critical_section(flags);
      return -EINVAL;
    }
  if (session->fault)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  if (requested_hz < session->minimum_hz ||
      requested_hz > session->maximum_hz)
    {
      session->last_error = -ERANGE;
      leave_critical_section(flags);
      return -ERANGE;
    }
  session->busy = true;
  struct firmware_clock_s clock = session->clock;
  unsigned int clock_id = session->clock_id;
  uint32_t minimum = session->minimum_hz;
  uint32_t maximum = session->maximum_hz;
  leave_critical_section(flags);

  uint32_t actual = 0;
  int ret = firmware_clock_set_rate(&clock, clock_id, requested_hz, &actual);
  if (ret == 0 && (actual < minimum || actual > maximum))
    {
      ret = -EUCLEAN;
    }

  flags = enter_critical_section();
  session->busy = false;
  if (ret == 0)
    {
      session->current_hz = actual;
      session->updates++;
      session->last_error = 0;
      *actual_hz = actual;
    }
  else
    {
      session->fault = true;
      session->last_error = ret;
    }
  leave_critical_section(flags);
  return ret;
}

static int session_restore(struct firmware_clock_session_s *session)
{
  irqstate_t flags = enter_critical_section();
  struct firmware_clock_s clock = session->clock;
  unsigned int clock_id = session->clock_id;
  uint32_t original = session->original_hz;
  leave_critical_section(flags);

  uint32_t actual = 0;
  int ret = firmware_clock_set_rate(&clock, clock_id, original, &actual);
  if (ret == 0 && actual != original)
    {
      ret = -EUCLEAN;
    }

  flags = enter_critical_section();
  session->busy = false;
  if (ret == 0)
    {
      session->current_hz = original;
      session->acquired = false;
      session->fault = false;
      session->last_error = 0;
      g_firmware_clock_owners[clock_id] = NULL;
    }
  else
    {
      session->fault = true;
      session->last_error = ret;
    }
  leave_critical_section(flags);
  return ret;
}

int firmware_clock_session_release(struct firmware_clock_session_s *session)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!session_valid(session))
    {
      return -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  if (session->busy)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  if (session->fault)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  if (!session->acquired)
    {
      leave_critical_section(flags);
      return -EINVAL;
    }
  session->busy = true;
  leave_critical_section(flags);
  return session_restore(session);
}

int firmware_clock_session_recover_close(
  struct firmware_clock_session_s *session)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!session_valid(session))
    {
      return -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  if (session->busy)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  if (!session->fault || !session->acquired)
    {
      leave_critical_section(flags);
      return -EINVAL;
    }
  session->busy = true;
  leave_critical_section(flags);
  return session_restore(session);
}

int firmware_clock_session_status(
  const struct firmware_clock_session_s *session,
  struct firmware_clock_session_status_s *status)
{
  if (!session_valid(session) || status == NULL)
    {
      return session == NULL || status == NULL ? -EINVAL : -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  *status = (struct firmware_clock_session_status_s)
    { session->clock_id, session->minimum_hz, session->maximum_hz,
      session->original_hz, session->current_hz, session->updates,
      session->last_error, session->acquired, session->fault };
  leave_critical_section(flags);
  return 0;
}

int firmware_clock_session_uninitialize(
  struct firmware_clock_session_s *session)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!session_valid(session))
    {
      return -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  if (session->busy)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  if (session->acquired || session->fault ||
      g_firmware_clock_owners[session->clock_id] == session)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  memset(session, 0, sizeof(*session));
  leave_critical_section(flags);
  return 0;
}

static bool state_session_valid(
  const struct firmware_clock_state_session_s *session)
{
  return session != NULL && session->identity == session && session->ready;
}

int firmware_clock_state_session_initialize(
  struct firmware_clock_state_session_s *session,
  const struct firmware_clock_s *clock, unsigned int clock_id)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session == NULL || clock == NULL || clock->mailbox_base == 0 ||
      (clock->mailbox_base & 3u) != 0 ||
      clock->mailbox_bus_address == 0 ||
      (clock->mailbox_bus_address & 15u) != 0 || clock_id == 0 ||
      clock_id >= FIRMWARE_CLOCK_COUNT)
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }

  memset(session, 0, sizeof(*session));
  session->clock = *clock;
  session->clock_id = clock_id;
  session->identity = session;
  session->ready = true;
  return 0;
}

int firmware_clock_state_session_acquire(
  struct firmware_clock_state_session_s *session)
{
  irqstate_t flags;
  struct firmware_clock_s clock;
  unsigned int clock_id;
  bool enabled = false;
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!state_session_valid(session))
    {
      return -ENODEV;
    }
  flags = enter_critical_section();
  if (session->busy || session->acquired ||
      g_firmware_clock_owners[session->clock_id] != NULL)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  session->busy = true;
  g_firmware_clock_owners[session->clock_id] = session;
  clock = session->clock;
  clock_id = session->clock_id;
  leave_critical_section(flags);

  ret = firmware_clock_get_state(&clock, clock_id, &enabled);
  flags = enter_critical_section();
  session->busy = false;
  if (ret == 0)
    {
      session->original_enabled = enabled;
      session->current_enabled = enabled;
      session->acquired = true;
      session->last_error = 0;
    }
  else
    {
      session->last_error = ret;
      g_firmware_clock_owners[clock_id] = NULL;
    }
  leave_critical_section(flags);
  return ret;
}

int firmware_clock_state_session_set(
  struct firmware_clock_state_session_s *session, bool enabled)
{
  irqstate_t flags;
  struct firmware_clock_s clock;
  unsigned int clock_id;
  bool observed = !enabled;
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!state_session_valid(session))
    {
      return -ENODEV;
    }
  flags = enter_critical_section();
  if (session->busy)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  if (!session->acquired)
    {
      leave_critical_section(flags);
      return -EINVAL;
    }
  if (session->fault)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  session->busy = true;
  clock = session->clock;
  clock_id = session->clock_id;
  leave_critical_section(flags);

  ret = firmware_clock_get_state(&clock, clock_id, &observed);
  if (ret == 0 && observed != session->current_enabled)
    {
      ret = -EUCLEAN;
    }
  if (ret == 0 && observed != enabled)
    {
      ret = firmware_clock_set_state(&clock, clock_id, enabled, &observed);
      if (ret == 0 && observed != enabled)
        {
          ret = -EUCLEAN;
        }
    }

  flags = enter_critical_section();
  session->busy = false;
  if (ret == 0)
    {
      session->current_enabled = enabled;
      session->last_error = 0;
    }
  else
    {
      session->fault = true;
      session->last_error = ret;
    }
  leave_critical_section(flags);
  return ret;
}

static int firmware_clock_state_restore(
  struct firmware_clock_state_session_s *session, bool recover)
{
  irqstate_t flags;
  struct firmware_clock_s clock;
  unsigned int clock_id;
  bool observed = !session->original_enabled;
  int ret;

  flags = enter_critical_section();
  session->busy = true;
  clock = session->clock;
  clock_id = session->clock_id;
  leave_critical_section(flags);

  ret = firmware_clock_get_state(&clock, clock_id, &observed);
  if (ret == 0 && !recover && observed != session->current_enabled)
    {
      ret = -EUCLEAN;
    }
  if (ret == 0 && observed != session->original_enabled)
    {
      ret = firmware_clock_set_state(&clock, clock_id,
                                     session->original_enabled, &observed);
      if (ret == 0 && observed != session->original_enabled)
        {
          ret = -EUCLEAN;
        }
    }

  flags = enter_critical_section();
  session->busy = false;
  if (ret == 0)
    {
      session->current_enabled = session->original_enabled;
      session->acquired = false;
      session->fault = false;
      session->last_error = 0;
      g_firmware_clock_owners[clock_id] = NULL;
    }
  else
    {
      session->fault = true;
      session->last_error = ret;
    }
  leave_critical_section(flags);
  return ret;
}

int firmware_clock_state_session_restore(
  struct firmware_clock_state_session_s *session)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!state_session_valid(session))
    {
      return -ENODEV;
    }
  if (session->busy)
    {
      return -EBUSY;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (!session->acquired)
    {
      return -EINVAL;
    }
  return firmware_clock_state_restore(session, false);
}

int firmware_clock_state_session_recover_close(
  struct firmware_clock_state_session_s *session)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!state_session_valid(session))
    {
      return -ENODEV;
    }
  if (session->busy)
    {
      return -EBUSY;
    }
  if (!session->acquired)
    {
      return -EINVAL;
    }
  return firmware_clock_state_restore(session, true);
}
