/****************************************************************************
 * drivers/power/raspi_firmware_power.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Firmware power-domain property protocol cross-checked against Linux v6.12
 * raspberrypi-firmware.h and raspberrypi-power.c (GPL-2.0+). This is an
 * independent Apache-2.0 implementation with explicit range validation.
 * The device-tree power-domain index is the firmware domain ID minus one.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "drivers/mailbox/bcm2835_mailbox.h"
#include "raspi_firmware_power.h"

#define RPI_FIRMWARE_GET_DOMAIN_STATE 0x00030030u
#define RPI_FIRMWARE_SET_DOMAIN_STATE 0x00038030u

static int power_query(struct raspi_firmware_power_s *power, uint32_t tag,
                       unsigned int domain, uint32_t request,
                       uint32_t *state)
{
  uint32_t value[2];
  unsigned int response_words;
  int ret;

  if (power == NULL || power->mailbox_base == 0 ||
      power->mailbox_bus_address == 0 ||
      domain > RASPI_FIRMWARE_POWER_MAX || state == NULL)
    {
      return -EINVAL;
    }

  value[0] = domain + 1u;
  value[1] = request;
  ret = bcm2835_mailbox_property(power->mailbox_base,
                                 power->mailbox_bus_address,
                                 tag, value, 2, &response_words);
  if (ret == 0)
    {
      if (response_words != 2 || value[0] != domain + 1u)
        {
          return -EIO;
        }

      *state = value[1];
    }

  return ret;
}

int raspi_firmware_power_initialize(struct raspi_firmware_power_s *power,
                                    uintptr_t mailbox_base,
                                    uint32_t mailbox_bus_address)
{
  if (power == NULL || mailbox_base == 0 || (mailbox_base & 3u) != 0 ||
      mailbox_bus_address == 0 || (mailbox_bus_address & 15u) != 0)
    {
      return -EINVAL;
    }

  power->mailbox_base = mailbox_base;
  power->mailbox_bus_address = mailbox_bus_address;
  return 0;
}

int raspi_firmware_power_get_state(struct raspi_firmware_power_s *power,
                                   unsigned int domain, bool *on,
                                   bool *exists)
{
  uint32_t state = 0;
  int ret;

  if (on == NULL || exists == NULL)
    {
      return -EINVAL;
    }

  ret = power_query(power, RPI_FIRMWARE_GET_DOMAIN_STATE, domain,
                    UINT32_MAX, &state);
  if (ret == 0)
    {
      *exists = state != UINT32_MAX;
      *on = *exists && (state & 1u) != 0;
    }

  return ret;
}

int raspi_firmware_power_set_state(struct raspi_firmware_power_s *power,
                                   unsigned int domain, bool on,
                                   bool *result_on, bool *exists)
{
  uint32_t state = 0;
  int ret;

  if (result_on == NULL || exists == NULL)
    {
      return -EINVAL;
    }

  ret = power_query(power, RPI_FIRMWARE_SET_DOMAIN_STATE, domain,
                    on ? 1u : 0u, &state);
  if (ret == 0)
    {
      /* Re-query so callers never rely on write-only state decoding. */

      ret = power_query(power, RPI_FIRMWARE_GET_DOMAIN_STATE, domain,
                        UINT32_MAX, &state);
    }

  if (ret == 0)
    {
      *exists = state != UINT32_MAX;
      *result_on = *exists && (state & 1u) != 0;
    }

  return ret;
}
