/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_wifi.h"
#include "sinxos/libs/net/netdev.h"

static struct bcmf_netdev_config_s netconfig;
static struct bcmf_sdpcm_s session;
static struct net_driver_s device;
static uint8_t country[12] = { 'U', 'S', 0, 0, 0, 0, 0, 0, 'U', 'S' };
static size_t reply_length = 12;
static int open_error;
static int close_error;
static int unregister_error;
static int query_error;
static int closes;
static int queries;
static int runtimes;
static int irq_starts;
static int irq_pending_calls;
static int irq_ack_calls;
static int irq_rearm_calls;
static int irq_stops;
static bool irq_pending;
static bool irq_started;
static int irq_start_error;
static int irq_pending_error;
static int irq_ack_error;
static int irq_stop_error;
static int wake_calls;
static int wake_error;
static int (*wake_callback)(void);
static bool grants = true;
static bool registered;

int bcmf_station_validate(const struct bcmf_station_config_s *config)
{
  return config->ssid_length > 0 && config->ssid_length <= 32 ? 0 : -EINVAL;
}

int bcmf_netdev_register(const struct bcmf_netdev_config_s *config,
                          struct net_driver_s **dev)
{
  assert(!registered);
  netconfig = *config;
  registered = true;
  *dev = &device;
  return 0;
}

int bcmf_netdev_unregister(void)
{
  if (unregister_error != 0)
    {
      return unregister_error;
    }
  assert(registered);
  registered = false;
  return 0;
}

int bcmf_netdev_statistics(struct bcmf_netdev_stats_s *stats)
{
  (void)stats;
  return registered ? 0 : -ENODEV;
}

int bcmf_netdev_notify(void)
{
  wake_calls++;
  return 0;
}

int raspi4b_sdio_irq_set_wake(int (*wake)(void))
{
  if (registered)
    {
      assert(wake == NULL);
    }
  wake_callback = wake;
  return 0;
}

int raspi4b_sdio_wifi_open(struct bcmf_sdpcm_s **out, uint8_t mac[6],
                          bool *acquired)
{
  *acquired = grants;
  *out = open_error == 0 ? &session : NULL;
  memcpy(mac, "\2\3\4\5\6\7", 6);
  return open_error;
}

int raspi4b_sdio_wifi_close(void)
{
  closes++;
  if (irq_started)
    {
      assert(irq_stops == 0);
    }
  return close_error;
}

int raspi4b_sdio_wifi_irq_start(void)
{
  irq_starts++;
  if (irq_start_error != 0)
    {
      return irq_start_error;
    }
  irq_started = true;
  return 0;
}

int raspi4b_sdio_wifi_irq_pending(bool *pending)
{
  irq_pending_calls++;
  if (irq_pending_error != 0)
    {
      return irq_pending_error;
    }
  *pending = irq_pending;
  return 0;
}

int raspi4b_sdio_wifi_irq_ack(void)
{
  irq_ack_calls++;
  if (irq_ack_error != 0)
    {
      return irq_ack_error;
    }
  irq_pending = false;
  return 0;
}

int raspi4b_sdio_wifi_irq_rearm(void)
{
  irq_rearm_calls++;
  return 0;
}

int raspi4b_sdio_wifi_irq_stop(void)
{
  irq_stops++;
  if (irq_stop_error != 0)
    {
      return irq_stop_error;
    }
  irq_started = false;
  return 0;
}

int raspi4b_sdio_wifi_runtime_selftest(
  struct raspi4b_wifi_runtime_result_s *result)
{
  runtimes++;
  result->rounds = 2;
  return 0;
}

int bcmf_cdc_getvar(struct bcmf_sdpcm_s *sdpcm, const char *name,
                     void *output, size_t capacity, size_t *length)
{
  assert(sdpcm == &session && strcmp(name, "country") == 0);
  assert(capacity == sizeof(country));
  queries++;
  memcpy(output, country, sizeof(country));
  *length = reply_length;
  return query_error;
}

int main(void)
{
  struct raspi4b_wifi_config_s config = {
    .station = { .ssid = "explicit", .ssid_length = 8 },
    .country = { 'U', 'S' }, .country_revision = 0 };
  struct raspi4b_wifi_runtime_result_s result = { 0 };
  struct bcmf_sdpcm_s *out;
  struct net_driver_s *dev;
  uint8_t mac[6];
  int before;
  unsigned int byte;

  assert(raspi4b_wifi_register(NULL, &dev) == -EINVAL);
  config.country[0] = 'u';
  assert(raspi4b_wifi_register(&config, &dev) == -EINVAL);
  config.country[0] = 'U';
  config.station.ssid_length = 0;
  assert(raspi4b_wifi_register(&config, &dev) == -EINVAL);
  config.station.ssid_length = 8;
  assert(raspi4b_wifi_register(&config, &dev) == 0 && dev == &device);
  assert(queries == 0 && closes == 0); /* Registration never prepares RF. */
  assert(netconfig.irq.pending != NULL && netconfig.irq.ack != NULL &&
         netconfig.irq.rearm != NULL && netconfig.irq.context != NULL);
  assert(wake_callback != NULL && wake_callback() == 0 && wake_calls == 1);
  wake_error = 0;
  assert(raspi4b_wifi_register(&config, &dev) == -EBUSY);
  assert(raspi4b_wifi_runtime_selftest(&result) == -EBUSY && runtimes == 0);
  assert(netconfig.open(NULL, &out, mac) == 0 && out == &session);
  assert(irq_starts == 1 && irq_started);
  assert(netconfig.irq.pending(netconfig.irq.context, &irq_pending) == 0);
  assert(netconfig.close(NULL) == 0 && closes == 1);
  assert(netconfig.close(NULL) == 0 && closes == 1);

  irq_start_error = -EIO;
  assert(netconfig.open(NULL, &out, mac) == -EIO);
  assert(netconfig.close(NULL) == 0 && irq_starts == 2);
  irq_start_error = 0;
  irq_pending = true;
  assert(netconfig.open(NULL, &out, mac) == 0);
  assert(netconfig.irq.pending(netconfig.irq.context, &irq_pending) == 0 &&
         irq_pending);
  assert(netconfig.irq.ack(netconfig.irq.context) == 0 && irq_ack_calls == 1);
  assert(netconfig.irq.rearm(netconfig.irq.context) == 0 &&
         irq_rearm_calls == 1);
  assert(netconfig.close(NULL) == 0);

  /* Every byte of the two country codes, their terminators and revision is
   * checked before station control can run. No country setter exists here.
   */
  for (byte = 0; byte < sizeof(country); byte++)
    {
      country[byte] ^= 1;
      assert(netconfig.open(NULL, &out, mac) == -EPERM);
      assert(netconfig.close(NULL) == 0);
      country[byte] ^= 1;
    }
  reply_length = 11;
  assert(netconfig.open(NULL, &out, mac) == -EPROTO);
  assert(netconfig.close(NULL) == 0);
  reply_length = 12;
  query_error = -ETIMEDOUT;
  assert(netconfig.open(NULL, &out, mac) == -ETIMEDOUT);
  assert(netconfig.close(NULL) == 0);
  query_error = 0;

  /* Partially acquired failures still close; rejected ownership does not
   * close the diagnostic/other session that actually owns the controller.
   */
  before = queries;
  open_error = -EIO;
  assert(netconfig.open(NULL, &out, mac) == -EIO && queries == before);
  before = closes;
  assert(netconfig.close(NULL) == 0 && closes == before + 1);
  grants = false;
  open_error = -EBUSY;
  assert(netconfig.open(NULL, &out, mac) == -EBUSY);
  before = closes;
  assert(netconfig.close(NULL) == 0 && closes == before);
  grants = true;
  open_error = 0;

  unregister_error = -EBUSY;
  assert(raspi4b_wifi_unregister() == -EBUSY);
  assert(raspi4b_wifi_register(&config, &dev) == -EBUSY);
  unregister_error = 0;
  assert(raspi4b_wifi_unregister() == 0);
  assert(wake_callback == NULL);
  assert(raspi4b_wifi_runtime_selftest(&result) == 0 &&
         result.rounds == 2 && runtimes == 1);

  assert(raspi4b_wifi_register(&config, &dev) == 0);
  assert(netconfig.open(NULL, &out, mac) == 0);
  close_error = -EUCLEAN;
  assert(netconfig.close(NULL) == -EUCLEAN);
  assert(raspi4b_wifi_register(&config, &dev) == -EBUSY);
  assert(raspi4b_wifi_runtime_selftest(&result) == -EBUSY);
  /* A failed closure retains the BSP owner. The netdev quarantine (tested
   * separately with real station control) prevents automatic retries.
   */
  puts("WLAN board country, partial ownership and closure contract tests passed");
  return 0;
}
