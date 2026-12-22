/****************************************************************************
 * drivers/clock/firmware_clock.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Firmware clock property protocol and IDs cross-checked against Linux
 * v6.12 clk-raspberrypi.c and raspberrypi-firmware.h (GPL-2.0+). This is an
 * independent Apache-2.0 implementation limited to read-only queries.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"

#include "drivers/mailbox/bcm2835_mailbox.h"
#include "firmware_clock.h"

#define RPI_FIRMWARE_GET_CLOCK_STATE    0x00030001u
#define RPI_FIRMWARE_GET_CLOCK_RATE     0x00030002u
#define RPI_FIRMWARE_GET_MAX_CLOCK_RATE 0x00030004u
#define RPI_FIRMWARE_GET_MIN_CLOCK_RATE 0x00030007u
#define RPI_FIRMWARE_GET_CLOCK_MEASURED 0x00030047u
#define RPI_FIRMWARE_SET_CLOCK_RATE     0x00038002u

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
      *enabled = (state & 1u) != 0;
    }

  return ret;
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
