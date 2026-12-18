/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_wifi.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/wireless/bcmf_netdev.h"
#include "raspi4b_sdio.h"

struct raspi4b_wifi_config_s
{
  struct bcmf_station_config_s station;
  /* Explicit deployment country and firmware revision. This initial adapter
   * verifies the existing firmware value and refuses a mismatch. It never
   * infers country from host timezone or changes regulatory configuration.
   */
  char country[2];
  uint32_t country_revision;
};

/* Credentials remain borrowed; configuration and passphrase must outlive
 * registration. Registration does no RF operation. ifup is asynchronous.
 */
int raspi4b_wifi_register(const struct raspi4b_wifi_config_s *config,
                          struct net_driver_s **device);
int raspi4b_wifi_unregister(void);
int raspi4b_wifi_runtime_selftest(struct raspi4b_wifi_runtime_result_s *result);
