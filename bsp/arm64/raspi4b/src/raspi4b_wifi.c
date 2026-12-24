/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_wifi.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "drivers/wireless/bcmf_netdev.h"
#include "raspi4b_sdio_hal.h"
#include "raspi4b_wifi.h"

static struct
{
  struct raspi4b_wifi_config_s config;
  bool acquired;
  bool registered;
} g_wifi;

static int wifi_open(void *context, struct bcmf_sdpcm_s **session,
                       uint8_t mac[6])
{
  uint8_t country[12] = { 0 };
  uint32_t revision;
  size_t length = 0;
  int ret;

  (void)context;
  ret = raspi4b_sdio_wifi_open(session, mac, &g_wifi.acquired);
  if (ret == 0)
    {
      ret = bcmf_cdc_getvar(*session, "country", country,
                            sizeof(country), &length);
    }
  if (ret == 0 && length != sizeof(country))
    {
      ret = -EPROTO;
    }
  if (ret == 0)
    {
      revision = (uint32_t)country[4] | ((uint32_t)country[5] << 8) |
                 ((uint32_t)country[6] << 16) | ((uint32_t)country[7] << 24);
      /* Both abbreviation and regulatory code must match; two terminating
       * NUL bytes reject aliases or malformed firmware responses.
       */
      if (memcmp(country, g_wifi.config.country, 2) != 0 ||
          country[2] != 0 || country[3] != 0 ||
          memcmp(country + 8, g_wifi.config.country, 2) != 0 ||
          country[10] != 0 || country[11] != 0 ||
          revision != g_wifi.config.country_revision)
        {
          ret = -EPERM;
        }
    }
  if (ret == 0)
    {
      ret = raspi4b_sdio_wifi_irq_start();
    }
  return ret;
}

static int wifi_close(void *context)
{
  int ret = 0;
  (void)context;
  if (g_wifi.acquired)
    {
      ret = raspi4b_sdio_wifi_close();
      if (ret == 0)
        {
          g_wifi.acquired = false;
        }
    }
  return ret;
}

static int wifi_irq_pending(void *context, bool *pending)
{
  (void)context;
  return raspi4b_sdio_wifi_irq_pending(pending);
}

static int wifi_irq_ack(void *context)
{
  (void)context;
  return raspi4b_sdio_wifi_irq_ack();
}

static int wifi_irq_rearm(void *context)
{
  (void)context;
  return raspi4b_sdio_wifi_irq_rearm();
}

static int wifi_irq_wake(void)
{
  return bcmf_netdev_notify();
}

int raspi4b_wifi_register(const struct raspi4b_wifi_config_s *config,
                          struct net_driver_s **device)
{
  struct bcmf_netdev_config_s netconfig = { 0 };
  int ret;

  if (g_wifi.registered || g_wifi.acquired)
    {
      return -EBUSY;
    }
  if (config == NULL || device == NULL ||
      config->country[0] < 'A' || config->country[0] > 'Z' ||
      config->country[1] < 'A' || config->country[1] > 'Z')
    {
      return -EINVAL;
    }
  ret = bcmf_station_validate(&config->station);
  if (ret < 0)
    {
      return ret;
    }
  g_wifi.config = *config;
  netconfig.station = g_wifi.config.station;
  netconfig.open = wifi_open;
  netconfig.close = wifi_close;
  netconfig.irq.pending = wifi_irq_pending;
  netconfig.irq.ack = wifi_irq_ack;
  netconfig.irq.rearm = wifi_irq_rearm;
  netconfig.irq.context = &g_wifi;
  ret = raspi4b_sdio_irq_set_wake(wifi_irq_wake);
  if (ret < 0)
    {
      return ret;
    }
  ret = bcmf_netdev_register(&netconfig, device);
  if (ret < 0)
    {
      (void)raspi4b_sdio_irq_set_wake(NULL);
    }
  g_wifi.registered = ret == 0;
  return ret;
}

int raspi4b_wifi_unregister(void)
{
  int ret = bcmf_netdev_unregister();

  if (ret == 0)
    {
      (void)raspi4b_sdio_irq_set_wake(NULL);
      memset(&g_wifi, 0, sizeof(g_wifi));
    }
  return ret;
}

int raspi4b_wifi_runtime_selftest(struct raspi4b_wifi_runtime_result_s *result)
{
  struct bcmf_netdev_stats_s stats;
  int ret;

  if (g_wifi.registered || g_wifi.acquired)
    {
      return -EBUSY;
    }
  /* Link and check the real WLAN adapter, without inventing an AP or asking
   * the network stack to associate. Network behavior needs a specified AP.
   */
  ret = bcmf_netdev_statistics(&stats);
  if (ret != -ENODEV)
    {
      return ret < 0 ? ret : -EBUSY;
    }
  return raspi4b_sdio_wifi_runtime_selftest(result);
}
