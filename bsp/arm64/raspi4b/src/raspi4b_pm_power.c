/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pm_power.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"

#include "raspi4b_pm.h"

int raspi4b_pm_power_session_initialize(
  struct raspi_firmware_power_session_s *session,
  uint32_t allowed_mask, unsigned int domain)
{
  if (session == NULL)
    {
      return -EINVAL;
    }
  const struct raspi_firmware_power_s *power =
    raspi4b_pm_firmware_power();
  if (power == NULL)
    {
      return -ENODEV;
    }
  return raspi_firmware_power_session_initialize(session, power,
                                                  allowed_mask, domain);
}
